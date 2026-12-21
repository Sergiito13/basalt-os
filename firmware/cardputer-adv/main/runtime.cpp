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

#include "driver/i2c_master.h"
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

struct Controller {
    i2c_master_bus_handle_t bus{};
    i2c_master_dev_handle_t chip{};

    bool read(std::uint8_t reg, std::uint8_t &value) {
        return i2c_master_transmit_receive(chip, &reg, 1, &value, 1, 50) == ESP_OK;
    }

    bool write(std::uint8_t reg, std::uint8_t value) {
        const std::uint8_t data[] = {reg, value};
        return i2c_master_transmit(chip, data, sizeof data, 50) == ESP_OK;
    }

    bool configure(std::uint8_t reg, std::uint8_t value) {
        std::uint8_t actual{};
        return write(reg, value) && read(reg, actual) && actual == value;
    }

    bool start() {
        i2c_master_bus_config_t config{};
        config.i2c_port = I2C_NUM_0;
        config.clk_source = I2C_CLK_SRC_DEFAULT;
        config.sda_io_num = GPIO_NUM_8;
        config.scl_io_num = GPIO_NUM_9;
        config.glitch_ignore_cnt = 7;
        config.flags.enable_internal_pullup = true;
        if (i2c_new_master_bus(&config, &bus) != ESP_OK) return false;
        i2c_device_config_t dev{};
        dev.dev_addr_length = I2C_ADDR_BIT_LEN_7;
        dev.device_address = 0x34;
        dev.scl_speed_hz = 100000;
        if (i2c_master_bus_add_device(bus, &dev, &chip) != ESP_OK) return false;
        // KP_GPIO1..3, then CFG with key and overflow reporting enabled.
        if (!configure(0x1d, 0x7f) || !configure(0x1e, 0xff) ||
            !configure(0x1f, 0) || !configure(1, 9)) return false;
        std::uint8_t n{}, ignored{};
        if (!read(3, n) || n > 10) return false;
        while (n--) if (!read(4, ignored)) return false;
        return write(2, 9);
    }

    ~Controller() {
        if (chip) i2c_master_bus_rm_device(chip);
        if (bus) i2c_del_master_bus(bus);
    }
};

UiState snapshot(const LockFlow &flow, bool cursor, const char *notice) {
    UiState state{};
    state.settings_selection = flow.settings_selection();
    state.battery_percent = flow.battery_percent();
    state.battery_saver_active = flow.battery_saver_active();
    state.battery_saver_pending = flow.battery_saver();
    state.header_notice = flow.header_notice();
    state.display_timeout = flow.display_timeout();
    state.dim_before_off = flow.dim_before_off();
    state.key_repeat = flow.key_repeat_mode();
    state.auto_lock = flow.auto_lock();
    state.quick_lock = flow.quick_lock();
    state.key_change_stage = flow.key_change_stage();
    state.security_notice = flow.security_notice();
    state.security_selection = flow.security_selection();
    state.key_change_length = flow.key_change_length();
    state.can_change_key = flow.can_change_key();
    state.terminal_start = flow.terminal_start();
    state.reading_font = flow.reading_font();
    state.unlock_destination = flow.unlock_destination();
    state.app_order = flow.app_order();
    state.history_notice = flow.history_notice();
    state.terminal_settings_selection = flow.terminal_settings_selection();
    state.keep_history = flow.keep_history();
    state.history_store_available = flow.shell().has_history_store();
    state.last_test_key = flow.last_test_key();
    state.test_key_count = flow.test_key_count();
    state.settings_status = flow.settings_status();
    state.reset_settings_notice = flow.reset_settings_notice();
    state.recovery_fault = flow.recovery_fault();
    state.recovery_can_reset = flow.recovery_can_reset();
    state.accent_index = flow.accent_index();
    switch (flow.screen()) {
    case LockScreen::security_settings: state.screen = Screen::security_settings; break;
    case LockScreen::change_key: state.screen = Screen::change_key; break;
    case LockScreen::terminal_settings: state.screen = Screen::terminal_settings; break;
    case LockScreen::keyboard_test: state.screen = Screen::keyboard_test; break;
    case LockScreen::settings: state.screen = Screen::settings; break;
    case LockScreen::battery_settings: state.screen = Screen::battery_settings; break;
    case LockScreen::system_info: state.screen = Screen::system_info; state.firmware_version = flow.firmware_version(); break;
    case LockScreen::recovery: state.screen = Screen::recovery; break;
    case LockScreen::lock: state.screen = Screen::lock; break;
    case LockScreen::menu: state.screen = Screen::menu; break;
    case LockScreen::wifi_inspector: state.screen = Screen::wifi_inspector; break;
    case LockScreen::apps: state.screen = Screen::apps; break;
    case LockScreen::app_tool: state.screen = Screen::app_tool; break;
    case LockScreen::unavailable: state.screen = Screen::unavailable; break;
    case LockScreen::terminal: state.screen = Screen::terminal; break;
    case LockScreen::files: state.screen = Screen::files; break;
    case LockScreen::editor: state.screen = Screen::editor; break;
    case LockScreen::viewer: state.screen = Screen::viewer; break;
    case LockScreen::net_diag:
        state.screen = Screen::net_diag;
        state.net_diagnostic = &flow.net_diagnostic();
        state.net_help = flow.net_help();
        break;
    case LockScreen::monitor: state.screen = Screen::monitor; break;
    case LockScreen::powered_off: state.screen = Screen::powered_off; break;
    }
    state.selection = flow.selection();
    state.password_length = flow.password_length();
    state.invalid = flow.invalid();
    state.cursor = cursor;
    state.physical_keyboard = true;
    state.clock = nullptr;
    state.date = "";
    state.lock_notice = notice;
    state.terminal = &flow.shell();
    state.files = &flow.files();
    state.editor = &flow.editor();
    state.viewer = &flow.viewer();
    state.appearance = &flow.appearance();
    if (state.screen == Screen::settings) state.settings_brightness = flow.brightness();
    state.monitor = &flow.monitor();
    state.apps = &flow.apps();
    state.wifi = flow.wifi();
    state.wifi_from_red = flow.wifi_from_red();
    state.app_clock = flow.app_clock();
    // Hardware PWM replaces simulator pixel dimming.
    return state;
}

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
    Controller controller;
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
