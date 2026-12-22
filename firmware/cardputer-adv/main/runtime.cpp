#include "settings_nvs.hpp"
#include "history_nvs.hpp"
#include "input.hpp"
#include "sdkconfig.h"
#ifdef CONFIG_BASALT_MOCK_NETWORK
#include "mock_network.hpp"
#endif
#include "wifi_survey.hpp"
#include "local_store.hpp"
#include <optional>
#include "display.hpp"
#include "sd_card.hpp"
#include "media_poll.hpp"
#include "basalt/pixel_ui.hpp"

#include "keyboard_controller.hpp"
#include "runtime_snapshot.hpp"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace basalt::device {
#ifdef CONFIG_BASALT_BATTERY_MV
int read_pin_mv() noexcept;
#endif
namespace {
constexpr char tag[] = "Basalt ADV";


using Access = Owner<LocalStore>;

void session(Access &gate) {
    static SdCard sd;
    static std::optional<LockFlow> storage;
    NetworkDiagnostics *network = nullptr;
#ifdef CONFIG_BASALT_MOCK_NETWORK
    static MockNetwork example;
    network = &example;
#endif
    static NvsHistoryStore history;
    auto &flow = storage.emplace(Access::verify, &gate, Card{sd}, false, network, nullptr, &history);
    static NvsSettingsStore settings;
    flow.load_settings(settings);
    flow.set_change_key(Access::change, &gate);
    static WifiInspector inspector;
    flow.set_wifi_inspector(inspector, board_wifi_survey());
#ifdef CONFIG_BASALT_BATTERY_MV
    flow.set_battery_reader([]() noexcept { return board_wifi_busy() ? 0 : analog.battery_mv(read_pin_mv); });
#endif
    flow.disable_power_control();
    // ESP-IDF boot timer is monotonic. No trusted/synchronized wall clock yet.
    flow.set_clocks([]() noexcept -> std::uint64_t {
        return static_cast<std::uint64_t>(esp_timer_get_time()) / 1000;
    }, nullptr);
    flow.set_firmware_version([]() noexcept { return esp_app_get_description()->version; });
    flow.set_rebooter([]() noexcept { esp_restart(); });
    struct Cleanup {
        Access &owner;
        ~Cleanup() {
            inspector.close();
            storage.reset();
            owner.cancel();
            sd.unmount();
        }
    } cleanup{gate};
    KeyboardController controller;
    if (!controller.start()) {
        ESP_LOGW(tag, "Keyboard unavailable");
        if (paint(snapshot(flow, false, "Teclado no disponible")))
            vTaskDelay(pdMS_TO_TICKS(2000));
        return;
    }
    Keyboard keys;
    SessionInput input(gate, flow);
    bool waiting = gate.waiting();
    Refresh refresh;
    DisplayIdle idle;
    int light = -1;
    bool dirty = true;
    MediaPoll media;
    struct ProbeContext { const SdCard &sd; const MediaPoll &media; } context{sd, media};
    flow.set_monitor_probe(ResourceMonitor::Source::cardputer,
        [](void *data, ResourceSample &out) noexcept {
            const auto &c = *static_cast<const ProbeContext *>(data);
            constexpr auto caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
            const auto total = heap_caps_get_total_size(caps);
            if (total) {
                multi_heap_info_t info{};
                heap_caps_get_info(&info, caps);
                out.memory_total = total;
                out.memory_free = info.total_free_bytes;
                out.largest_free_block = info.largest_free_block;
                out.heap_min_free = info.minimum_free_bytes;
            }
            // IDF returns historical minimum free stack in bytes for this task.
            #if INCLUDE_uxTaskGetStackHighWaterMark
            out.stack_min_free = uxTaskGetStackHighWaterMark(nullptr);
            #endif
            using State = ResourceSample::State;
            out.sd_mounted = c.sd.mounted() ? State::yes : State::no;
            Card::Space space{};
            if (out.sd_mounted == State::yes && c.media.snapshot(space)) out.sd_free = space.free;
            // Entering this session requires the display and keyboard setup to have succeeded.
            out.display = out.keyboard = State::yes;
        }, &context);
    for (;;) {
        const auto now = xTaskGetTickCount();
        dirty |= flow.poll_auto_lock();
        const bool unlocked = flow.screen() != LockScreen::lock &&
                              flow.screen() != LockScreen::powered_off;
        const bool media_changed = media.update(sd, unlocked, now * portTICK_PERIOD_MS, sd.io_fault());
        if (media_changed) flow.storage_changed(sd.mounted());
        if (flow.screen() != LockScreen::monitor) dirty |= media_changed;
        const auto ms = static_cast<std::uint64_t>(esp_timer_get_time()) / 1000;
        idle.update(ms, flow.effective_display_timeout(), flow.dim_before_off());
        const auto result = drain(controller, keys, input, now * portTICK_PERIOD_MS, &idle, ms, flow.key_repeat_mode());
        if (result == Poll::lost || result == Poll::fault) {
            ESP_LOGW(tag, "Keyboard desynchronized");
            return;
        }
        dirty |= result == Poll::changed;
        dirty |= flow.poll_network();
        dirty |= flow.poll_viewer();
        if (sd.io_fault() && media.update(sd, unlocked, now * portTICK_PERIOD_MS, true)) {
            flow.storage_changed(sd.mounted());
            dirty = true;
        }
        dirty |= flow.poll_wifi();
        const bool app_clock_changed = flow.poll_app();
        dirty |= waiting != gate.waiting();
        waiting = gate.waiting();
        flow.expire_header_notice();
        auto state = snapshot(flow, refresh.cursor, gate.notice());
        state.welcome_sd_mounted = sd.mounted();
        state.settings_sd_available = state.welcome_sd_mounted;
        state.app_clock_changed = app_clock_changed;
        if (state.screen == Screen::monitor)
            state.monitor_changed = flow.poll_monitor(xTaskGetTickCount() * portTICK_PERIOD_MS);
        const int effective = idle.brightness(flow.effective_brightness());
        // Keep session polls alive, but do not transfer LCD pixels with the backlight off.
        const auto redraw = idle.off() ? Redraw::none :
            refresh.update(now * portTICK_PERIOD_MS, dirty || light == 0, state);
        if (redraw != Redraw::none || light != effective) {
            state.cursor = refresh.cursor;
            state.lock_hint = gate.hint();
            if (state.lock_hint) state.password_length = gate.length();
            if (!paint(state, effective, redraw)) {
                ESP_LOGW(tag, "Display transfer failed");
                return;
            }
            light = effective;
            if (redraw != Redraw::none) dirty = false;
        }
        vTaskDelay(pdMS_TO_TICKS(10) + 1);
    }
}
} // namespace

void run() {
    LocalStore store;
    Access gate(store);
    if (nvs_flash_init() == ESP_OK) gate.start();
    for (;;) {
        if (open_display()) session(gate);
        else ESP_LOGW(tag, "LCD unavailable");
        close_display();
        vTaskDelay(pdMS_TO_TICKS(3000));
    }
}
} // namespace basalt::device
