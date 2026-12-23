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
#include "peripheral_recovery.hpp"
#include "runtime_snapshot.hpp"
#include "boot_probe.hpp"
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

PeripheralOutcome session(Access &gate, KeyboardController &controller, bool &show_boot, BootDiagnostics &diagnostics) {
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
    const bool keyboard_ready = controller.start();
    diagnostics.keyboard_started(keyboard_ready);
    diagnostics.storage = MediaDiagnostic::deferred;
    diagnostics.access = gate.blocked() ? CheckState::failed : CheckState::deferred;
    if (show_boot) {
        diagnostics.record_flash(read_flash());
        diagnostics.record_memory(read_memory());
        diagnostics.configuration = flow.settings_integrity();
        // Reveal only states we actually know. No SD mount, radio, or extra write.
        BootTrace boot{1, false, &diagnostics};
        UiState state{};
        state.boot = &boot;
        show_boot = false;
        for (; boot.visible <= BootTrace::lines; ++boot.visible) {
            const bool painted = paint(state, flow.effective_brightness());
            diagnostics.display_transferred(painted);
            if (!painted) return {PeripheralFault::lcd_transfer};
            vTaskDelay(pdMS_TO_TICKS(190) + 1);
            if (keyboard_ready && !controller.discard_pending()) {
                diagnostics.keyboard_started(false);
                return {PeripheralFault::keyboard_io};
            }
        }
    }
    if (!keyboard_ready) {
        if (paint(snapshot(flow, false, "Teclado no disponible")))
            vTaskDelay(pdMS_TO_TICKS(2000));
        return {PeripheralFault::keyboard_init};
    }
    Keyboard keys;
    SessionInput input(gate, flow);
    bool waiting = gate.waiting();
    Refresh refresh;
    DisplayIdle idle;
    int light = -1;
    bool dirty = true;
    std::optional<std::uint64_t> first_paint;
    const auto fail = [&](PeripheralFault fault) {
        const auto now_ms = static_cast<std::uint64_t>(esp_timer_get_time()) / 1000;
        return PeripheralOutcome{fault, first_paint ? now_ms - *first_paint : 0};
    };
    MediaPoll media;
    struct ProbeContext { const SdCard &sd; const MediaPoll &media; const BootDiagnostics &diagnostics; }
        context{sd, media, diagnostics};
    flow.set_monitor_probe(ResourceMonitor::Source::cardputer,
        [](void *data, ResourceSample &out) noexcept {
            const auto &c = *static_cast<const ProbeContext *>(data);
            sample_memory(out);
            out.diagnostics = c.diagnostics.summary();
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
            diagnostics.keyboard_started(false);
            return fail(result == Poll::lost ? PeripheralFault::keyboard_lost : PeripheralFault::keyboard_io);
        }
        dirty |= result == Poll::changed;
        dirty |= flow.poll_network();
        dirty |= flow.poll_viewer();
        if (sd.io_fault() && media.update(sd, unlocked, now * portTICK_PERIOD_MS, true)) {
            flow.storage_changed(sd.mounted());
            dirty = true;
        }
        diagnostics.storage = media.diagnostic();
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
            const bool painted = paint(state, effective, redraw);
            if (redraw != Redraw::none) diagnostics.display_transferred(painted);
            if (!painted) return fail(PeripheralFault::lcd_transfer);
            if (!first_paint) first_paint = ms;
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
    const bool nvs_ready = nvs_flash_init() == ESP_OK;
    if (nvs_ready) gate.start();
    else ESP_LOGW(tag, "Access storage unavailable; locked (no erase)");
    KeyboardController controller;
    PeripheralRetry retry;
    bool show_boot = true;
    BootDiagnostics diagnostics{};
    diagnostics.nvs = nvs_ready ? CheckState::ok : CheckState::failed;
    for (;;) {
        const bool display_ready = open_display();
        diagnostics.display_opened(display_ready);
        const auto outcome = display_ready ? session(gate, controller, show_boot, diagnostics) : PeripheralOutcome{PeripheralFault::lcd_init};
        const bool keyboard_closed = controller.close();
        const bool display_closed = close_display();
        const auto delay = retry.next(outcome.healthy_ms);
        ESP_LOGW(tag, "%s; retry in %u ms%s", peripheral_fault_name(outcome.fault),
                 static_cast<unsigned>(delay), keyboard_closed && display_closed ? "" : " (cleanup pending)");
        vTaskDelay(pdMS_TO_TICKS(delay));
    }
}
} // namespace basalt::device
