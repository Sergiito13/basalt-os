#include "settings_nvs.hpp"
#include "history_nvs.hpp"
#include "input.hpp"
#include "sdkconfig.h"
#ifdef CONFIG_BASALT_MOCK_NETWORK
#include "mock_network.hpp"
#endif
#include "wifi_survey.hpp"
#include "ble_survey.hpp"
#include "audio_driver.hpp"
#include "motion_driver.hpp"
#include "local_store.hpp"
#include <optional>
#include <type_traits>
#include "display.hpp"
#include "standby_policy.hpp"
#include "sd_card.hpp"
#include "media_poll.hpp"
#include "basalt/pixel_ui.hpp"

#include "keyboard_controller.hpp"
#include "peripheral_recovery.hpp"
#include "runtime_snapshot.hpp"
#include "boot_probe.hpp"
#include "basalt/boot_progress.hpp"
#include "watchdog_runtime.hpp"
#ifdef BASALT_DIAGNOSTIC_TELEMETRY
#include "diagnostic_telemetry.hpp"
#endif
#include "esp_attr.h"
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
#ifdef BASALT_DIAGNOSTIC_TELEMETRY
DiagnosticTelemetry serial_telemetry;
bsm1::BatteryCache telemetry_battery;
#endif
// RTC_NOINIT must not acquire a C++ initialization path.
static_assert(std::is_trivial_v<BootProgress>);
RTC_NOINIT_ATTR volatile BootProgress boot_progress;
static_assert(std::is_trivial_v<WatchdogMarker>);
RTC_NOINIT_ATTR volatile WatchdogMarker watchdog_marker;

const char *watchdog_phase(WatchdogPhase phase) noexcept {
    switch (phase) {
    case WatchdogPhase::runtime: return "runtime";
    case WatchdogPhase::nvs_init: return "nvs_init";
    case WatchdogPhase::nvs_read: return "nvs_read";
    case WatchdogPhase::nvs_write: return "nvs_write_uncertain";
    case WatchdogPhase::sd_read: return "sd_read_or_mount";
    case WatchdogPhase::sd_write: return "sd_write_uncertain";
    }
    return "unknown";
}

bool watchdog_checkpoint() noexcept {
    return runtime_watchdog && runtime_watchdog->checkpoint();
}

bool retry_wait(std::uint32_t remaining) noexcept {
    // Deliberate backoff after all cleanup calls return, not an I/O heartbeat.
    while (remaining) {
        const auto slice=watchdog_wait_slice(remaining);
        vTaskDelay(pdMS_TO_TICKS(slice)+1);
        remaining-=slice;
        if (!watchdog_checkpoint()) return false;
    }
    return true;
}

bool unexpected_reset() noexcept {
    switch (esp_reset_reason()) {
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
    case ESP_RST_PANIC: return true;
    default: return false;
    }
}


using Access = Owner<LocalStore>;

std::uint64_t boot_ms() noexcept {
    return static_cast<std::uint64_t>(esp_timer_get_time()) / 1000;
}

void record_reset(EventLog &journal) noexcept {
    const auto now = boot_ms();
    journal.record(EventCode::boot, now);
    switch (esp_reset_reason()) {
    case ESP_RST_SW: journal.record(EventCode::reset_software, now); break;
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: journal.record(EventCode::reset_watchdog, now); break;
    case ESP_RST_PANIC: journal.record(EventCode::reset_panic, now); break;
    case ESP_RST_BROWNOUT: journal.record(EventCode::reset_brownout, now); break;
    default: break; // No inferred reset reason.
    }
}

PeripheralOutcome session(Access &gate, KeyboardController &controller, BoardAudio &audio, BoardMotion &motion, bool &show_boot, BootDiagnostics &diagnostics, EventLog &journal, bool &safe_boot, bool &boot_stable) {
    static SdCard sd;
    static std::optional<LockFlow> storage;
    NetworkDiagnostics *network = nullptr;
#ifdef CONFIG_BASALT_MOCK_NETWORK
    static MockNetwork example;
    network = &example;
#endif
    static NvsHistoryStore history;
    auto &flow = storage.emplace(Access::verify, &gate, Card{sd}, false, network, nullptr, &history);
    flow.set_event_log(&journal);
    static NvsSettingsStore settings;
    flow.load_settings(settings, safe_boot);
    flow.set_change_key(Access::change, &gate);
    static WifiInspector inspector;
    flow.set_wifi_inspector(inspector, board_wifi_survey());
    static BleInspector ble(board_ble_survey());
    SensorManager sensors(motion);
    DisplayIdle idle;
    AuxiliaryControls auxiliary{&ble,nullptr,nullptr,&idle};
    flow.set_auxiliary(auxiliary);
#ifdef CONFIG_BASALT_BATTERY_MV
    flow.set_battery_reader([]() noexcept {
        const bool quiet=!board_wifi_busy()&&!board_ble_busy();
        const int mv=quiet ? analog.battery_mv(read_pin_mv) : 0;
#ifdef BASALT_DIAGNOSTIC_TELEMETRY
        telemetry_battery.observe(mv,boot_ms(),quiet);
#endif
        return mv;
    });
#endif
    flow.disable_power_control();
    // Manual calendar clock is RAM-only and distinct from ESP-IDF deadlines.
    flow.set_clocks(boot_ms, nullptr);
    static SystemClock clock;
    if (!safe_boot) flow.set_system_clock(clock);
    flow.set_firmware_version([]() noexcept { return esp_app_get_description()->version; });
    flow.set_rebooter([]() noexcept { esp_restart(); });
    struct Cleanup {
        Access &owner;
        SensorManager &sensors;
        ~Cleanup() {
#ifdef BASALT_DIAGNOSTIC_TELEMETRY
            serial_telemetry.stop(); telemetry_battery.clear();
#endif
            sensors.close();
            inspector.close();
            ble.close();
            storage.reset();
            owner.cancel();
            sd.unmount();
        }
    } cleanup{gate,sensors};
    if (nvs_quarantined() && !gate.blocked()) return {PeripheralFault::storage_timeout};
    if (!watchdog_checkpoint()) return {PeripheralFault::watchdog};
    const bool keyboard_ready = controller.start();
    diagnostics.keyboard_started(keyboard_ready);
    if (keyboard_ready) {
        auxiliary.audio=&audio; auxiliary.sensors=&sensors; flow.set_auxiliary(auxiliary);
    }
    diagnostics.storage = MediaDiagnostic::deferred;
    diagnostics.access = gate.blocked() ? CheckState::failed : CheckState::deferred;
    if (show_boot) {
        diagnostics.record_flash(read_flash());
        const auto memory = read_memory();
        diagnostics.record_memory(memory);
        flow.observe_memory_margin(memory.largest);
        diagnostics.configuration = flow.settings_integrity();
        journal.observe_boot(diagnostics, boot_ms());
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
            if (!watchdog_checkpoint()) return {PeripheralFault::watchdog};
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
    // Do not dispatch remaining queued keys after a returned NVS timeout.
    // Leave the normal session cleanup immediately after the validated batch.
    struct GuardedInput {
        SessionInput<LocalStore> &input;
        LockScreen screen() const { return input.screen(); }
        bool type(char16_t c) { return !nvs_quarantined() && input.type(c); }
        bool press(LockKey key) { return !nvs_quarantined() && input.press(key); }
    } guarded{input};
    bool waiting = gate.waiting();
    Refresh refresh;
    int light = -1;
    bool dirty = true;
    std::optional<std::uint64_t> first_paint, last_ram_check;
    const auto fail = [&](PeripheralFault fault) {
        const auto now_ms = static_cast<std::uint64_t>(esp_timer_get_time()) / 1000;
        return PeripheralOutcome{fault, first_paint ? now_ms - *first_paint : 0};
    };
    MediaPoll media;
    struct ProbeContext {
        const SdCard &sd;
        const MediaPoll &media;
        const BootDiagnostics &diagnostics;
        EventLog &journal;
        CheckState memory;
    } context{sd, media, diagnostics, journal, diagnostics.memory};
    flow.set_monitor_probe(ResourceMonitor::Source::cardputer,
        [](void *data, ResourceSample &out) noexcept {
            auto &c = *static_cast<ProbeContext *>(data);
            sample_memory(out);
            const auto memory = memory_status({out.memory_total, out.memory_free, out.largest_free_block,
                                               out.heap_min_free, out.stack_min_free});
            c.journal.observe_memory(c.memory, memory, boot_ms());
            c.memory = memory;
            out.diagnostics = c.diagnostics.summary();
            using State = ResourceSample::State;
            out.sd_mounted = c.sd.mounted() ? State::yes : State::no;
            Card::Space space{};
            if (out.sd_mounted == State::yes && c.media.snapshot(space)) {
                out.sd_free = space.free;
                out.sd_total = space.total;
            }
            // Entering this session requires the display and keyboard setup to have succeeded.
            out.display = out.keyboard = State::yes;
        }, &context);
    for (;;) {
        const auto now = xTaskGetTickCount();
        sd.begin_batch();
        dirty |= flow.poll_auto_lock();
        const bool unlocked = flow.screen() != LockScreen::lock &&
                              flow.screen() != LockScreen::powered_off;
        const bool media_changed = media.update(sd, unlocked, now * portTICK_PERIOD_MS, sd.io_fault(),
                                               sd.storage_state(), sd.control_revision());
        if (media_changed) flow.storage_changed(sd.mounted());
        dirty |= flow.observe_media_health(media.diagnostic());
        // Storage view invalidates immediately in storage_changed(), before the
        // next timed Monitor sample. Ensure that change reaches the LCD.
        if (flow.screen() != LockScreen::monitor || flow.storage().active()) dirty |= media_changed;
        const auto ms = static_cast<std::uint64_t>(esp_timer_get_time()) / 1000;
        if (unlocked && (!last_ram_check || ms - *last_ram_check >= ResourceMonitor::interval_ms)) {
            last_ram_check = ms;
            constexpr auto caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
            dirty |= flow.observe_memory_margin(heap_caps_get_largest_free_block(caps));
        }
        idle.update(ms, flow.effective_display_timeout(), flow.dim_before_off());
        const auto result = drain(controller, keys, guarded, now * portTICK_PERIOD_MS, &idle, ms, flow.key_repeat_mode());
        if (result == Poll::lost || result == Poll::fault) {
            diagnostics.keyboard_started(false);
            return fail(result == Poll::lost ? PeripheralFault::keyboard_lost : PeripheralFault::keyboard_io);
        }
        if (nvs_quarantined() && (!gate.blocked() || flow.screen()!=LockScreen::lock)) return fail(PeripheralFault::storage_timeout);
        dirty |= result == Poll::changed;
        // Keep a deliberate return to original preferences across peripheral retries.
        if (safe_boot && !flow.safe_boot() && flow.settings_integrity() != ConfigurationIntegrity::invalid &&
            flow.settings_integrity() != ConfigurationIntegrity::unreadable) safe_boot = false;
        dirty |= flow.poll_network();
        dirty |= flow.poll_viewer();
        // The second poll remains free of I/O unless lock, a fault or a manual
        // lifecycle revision changed during the input batch.
        const bool still_unlocked = flow.screen() != LockScreen::lock &&
                                    flow.screen() != LockScreen::powered_off;
        if (media.update(sd, still_unlocked, now * portTICK_PERIOD_MS, sd.io_fault(),
                         sd.storage_state(), sd.control_revision())) {
            flow.storage_changed(sd.mounted());
            dirty = true;
        }
        dirty |= flow.observe_media_health(media.diagnostic());
        journal.observe_media(diagnostics.storage, media.diagnostic(), ms);
        dirty |= flow.poll_notifications();
        diagnostics.storage = media.diagnostic();
        dirty |= flow.poll_wifi();
        dirty |= flow.poll_ble();
        dirty |= flow.poll_sensors();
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
            if (!first_paint) {
                first_paint = ms;
                journal.record(EventCode::session_ready, ms);
            }
            light = effective;
            if (redraw != Redraw::none) dirty = false;
        }
        // Only a sustained, successfully polled session with working access
        // storage clears the boot marker. The first painted frame is not enough.
        if (!boot_stable && first_paint && BootProgress::session_stable(ms - *first_paint, !gate.blocked())) {
            boot_progress.ready();
            boot_stable = true;
        }
        bool storage_quiescent=sd.quiescent();
#ifdef BASALT_DIAGNOSTIC_TELEMETRY
        const bool eligible=gate.ready()&&!safe_boot&&!flow.safe_boot()&&!nvs_quarantined()&&
            flow.screen()!=LockScreen::lock&&flow.screen()!=LockScreen::powered_off&&!idle.off();
        const bool wifi_busy=board_wifi_busy(),ble_busy=board_ble_busy();
        const auto wifi=inspector.cleanup_fault()?bsm1::Radio::fault:!wifi_busy?bsm1::Radio::idle:
            inspector.link()==WifiInspector::Link::connected?bsm1::Radio::connected:
            inspector.scanning()?bsm1::Radio::scanning:bsm1::Radio::busy;
        const auto ble_state=board_ble_fault()?bsm1::Radio::fault:!ble_busy?bsm1::Radio::idle:
            ble.status()==BleInspector::Status::scanning?bsm1::Radio::scanning:bsm1::Radio::busy;
        if(!eligible||wifi_busy||ble_busy) telemetry_battery.clear();
        const auto telemetry_now=boot_ms();
        serial_telemetry.poll(eligible,telemetry_now,wifi,ble_state,telemetry_battery.get(telemetry_now,!wifi_busy&&!ble_busy));
        storage_quiescent &= serial_telemetry.quiescent();
#endif
        const auto delay = standby_delay_ms({
            idle.off() && light==0, flow.screen()==LockScreen::lock,
            boot_stable && gate.ready() && !flow.safe_boot() && flow.password_length()==0,
            keys.quiescent(), !board_wifi_busy() && !board_ble_busy(),
            audio.quiescent() && flow.audio_status()!=AudioStatus::failed,
            motion.quiescent(), storage_quiescent
        });
        if (nvs_quarantined() && (!gate.blocked() || flow.screen()!=LockScreen::lock)) return fail(PeripheralFault::storage_timeout);
        if (!watchdog_checkpoint()) return fail(PeripheralFault::watchdog);
        vTaskDelay(pdMS_TO_TICKS(delay) + 1);
    }
}
} // namespace

void run() {
    static EventLog journal;
    record_reset(journal);
    const auto recovery=watchdog_marker.recover(esp_reset_reason()==ESP_RST_TASK_WDT);
    bool safe_boot = boot_progress.begin(unexpected_reset()) || recovery.qualified;
    bool boot_stable = false;
    if (safe_boot) journal.record(EventCode::boot_interrupted, boot_ms());
    if (recovery.qualified) {
        // The last phase was observed, not necessarily the task that triggered TWDT.
        ESP_LOGW(tag, "Task watchdog reset; previous phase=%s; recovery=%s", watchdog_phase(recovery.phase), recovery.halt ? "halt" : "safe");
        if (recovery.nvs_blocked) journal.record(EventCode::nvs_failed,boot_ms());
        if (recovery.sd_blocked) journal.record(EventCode::sd_unavailable,boot_ms());
    }
    if (recovery.halt) {
        // Do not repeatedly initialize suspect peripherals after another TWDT
        // in a recovery boot. Wait for deliberate power cycle/reset; no app task
        // subscription, file/flash access or automatic restart.
        ESP_LOGE(tag,"Repeated task watchdog in recovery; runtime stopped, manual restart required");
        watchdog_marker.clear();
        return;
    }
    TaskWatchdogBackend backend;
    RuntimeWatchdog watchdog(backend,watchdog_marker,recovery);
    if (!watchdog.start()) {
        ESP_LOGE(tag,"Application watchdog unavailable; runtime stopped before storage access");
        return;
    }
    runtime_watchdog=&watchdog;
    LocalStore store;
    Access gate(store);
    const bool nvs_ready = [&] {
        NvsOperation operation(WatchdogPhase::nvs_init);
        if (!operation.allowed()) return false;
        const auto result=nvs_flash_init();
        return operation.completed() && result==ESP_OK;
    }();
    if (nvs_ready) gate.start();
    else {
        ESP_LOGW(tag, "Access storage unavailable; locked (no erase)");
        journal.record(EventCode::nvs_failed, boot_ms());
    }
    KeyboardController controller;
    BoardAudio audio(controller.bus);
    BoardMotion motion(controller.bus);
    PeripheralRetry retry;
    bool show_boot = true;
    BootDiagnostics diagnostics{};
    diagnostics.nvs = nvs_ready && !nvs_quarantined() ? CheckState::ok : CheckState::failed;
    for (;;) {
        if (!watchdog_checkpoint()) break;
        const bool display_ready = open_display();
        diagnostics.display_opened(display_ready);
        // A retained sensor child must be released before keyboard startup can
        // attempt to close/reopen the shared I2C bus.
        if (!motion.detached()) (void)motion.stop();
        const auto outcome = !display_ready ? PeripheralOutcome{PeripheralFault::lcd_init} :
            !motion.detached() ? PeripheralOutcome{PeripheralFault::keyboard_io} :
            session(gate, controller, audio, motion, show_boot, diagnostics, journal, safe_boot, boot_stable);
        // Audio and sensor borrow the keyboard bus. Release children first.
        const bool audio_closed = audio.finish();
        const bool motion_closed = motion.stop();
        const bool keyboard_closed = audio_closed && motion.detached() && controller.close();
        const bool display_closed = close_display();
        const auto now = boot_ms();
        journal.record(peripheral_event(outcome.fault), now);
        if (!keyboard_closed || !display_closed || !motion_closed) journal.record(EventCode::cleanup_pending, now);
        if (outcome.fault==PeripheralFault::watchdog) break;
        if (outcome.fault==PeripheralFault::storage_timeout) {
            // LocalStore returns fault from quarantine without reopening NVS.
            gate.start();
            safe_boot=true;
            diagnostics.nvs=CheckState::failed;
        }
        const auto delay = retry.next(outcome.healthy_ms);
        ESP_LOGW(tag, "%s; retry in %u ms%s", peripheral_fault_name(outcome.fault),
                 static_cast<unsigned>(delay), keyboard_closed && display_closed && motion_closed ? "" : " (cleanup pending)");
        if (!retry_wait(delay)) break;
    }
    ESP_LOGE(tag,"Application watchdog checkpoint failed; runtime stopped");
    runtime_watchdog=nullptr;
    if (!watchdog.finish()) ESP_LOGE(tag,"Application watchdog release uncertain");
}
} // namespace basalt::device
