#pragma once

#include "basalt/shell.hpp"
#include "basalt/file_browser.hpp"
#include "basalt/file_viewer.hpp"
#include "basalt/text_editor.hpp"
#include "basalt/resource_monitor.hpp"
#include "basalt/storage_manager.hpp"
#include "basalt/apps.hpp"
#include "basalt/app_lifecycle.hpp"
#include "basalt/session_dock.hpp"
#include "basalt/wifi_inspector.hpp"
#include "basalt/ble_inspector.hpp"
#include "basalt/global_search.hpp"
#include "basalt/notification_center.hpp"
#include "basalt/audio_control.hpp"
#include "basalt/sensor_manager.hpp"

#include <array>
#include <cstddef>
#include <string_view>

#include "basalt/settings_store.hpp"
#include "basalt/header_notice.hpp"

namespace basalt {

class LockInput {
  public:
    static constexpr std::size_t capacity = 19;

    LockInput() = default;
    LockInput(const LockInput &) = delete;
    LockInput &operator=(const LockInput &) = delete;
    ~LockInput() { clear(); }

    bool append(char16_t character) noexcept;
    bool backspace() noexcept;
    void clear() noexcept;
    std::u16string_view value() const noexcept { return {data_.data(), length_}; }

  private:
    std::array<char16_t, capacity> data_{};
    std::size_t length_ = 0;
    char16_t pending_high_surrogate_ = 0;
};

bool strong_local_key(std::u16string_view value) noexcept;

// Borrowed peripheral registry. Owners outlive LockFlow; no session allocation.
struct AuxiliaryControls { BleInspector *ble=nullptr; AudioControl *audio=nullptr; SensorManager *sensors=nullptr; DisplayIdle *standby=nullptr; };
enum class LockScreen { lock, menu, settings, system_info, recovery, battery_settings, keyboard_test, terminal_settings, security_settings, change_key, unavailable, terminal, files, editor, viewer, monitor, net_diag, apps, app_tool, wifi_inspector, powered_off, sessions, global_search, notifications, quick_settings, ble_inspector, sensor_manager };
enum class LockKey { backspace, enter, escape, left, right, up, down, help, commands, clear, tab, output_older, output_newer, output_latest,
                     line_home, line_end, word_left, word_right, erase_word_left, erase_word_right, history_search,
                     select_left, select_right, select_up, select_down, editor_mark, editor_copy,
                     editor_cut, editor_paste, editor_undo, editor_redo, editor_find,
                     editor_replace, editor_next, editor_go, editor_delete, quick_lock, sessions };

class LockFlow {
  public:
    using Verify = bool (*)(const void *, std::u16string_view) noexcept;

    LockFlow(Verify verify, const void *credential, Card card = {}, bool simulated = false,
             NetworkDiagnostics *network = nullptr, SshClient *ssh = nullptr,
             HistoryStore *history_store = nullptr) noexcept
        : verify_(verify), credential_(credential), system_{100, simulated}, shell_(card, &system_, network, ssh, history_store),
          files_(card), editor_(card), viewer_(card), storage_(card) {}

    bool type(char16_t character) noexcept;
    bool press(LockKey key) noexcept;
    bool poll_network() noexcept {
        return screen_ == LockScreen::terminal && (shell_.poll_ssh() || shell_.poll_network() || shell_.poll_text() || shell_.poll_utility());
    }

    LockScreen screen() const noexcept { return screen_; }
    SessionView session_view() const noexcept;
    bool app_clock() const noexcept { return system_.monotonic_ms != nullptr; }
    AppOrder app_order() const noexcept { return app_order_; }
    bool can_global_search() const noexcept { return screen_ == LockScreen::menu && !dock_.occupied() && !safe_boot_ && settings_fault_ == RecoveryFault::none; }
    const GlobalSearch &global_search() const noexcept { return global_search_; }
    bool can_notifications() const noexcept { return can_global_search(); }
    const NotificationCenter &notifications() const noexcept { return notifications_; }
    bool poll_notifications() noexcept { return screen_ == LockScreen::notifications && notifications_.sync(); }
    const Apps &apps() const noexcept { return apps_; }
    RequirementCheck selected_app_requirement() const noexcept {
        const auto &app = apps_.at(apps_.selection());
        return system_.admission(app.requirement, app.memory);
    }
    RequirementCheck document_requirement() const noexcept {
        return system_.document_admission();
    }
    const AppLifecycle &app_lifecycle() const noexcept { return app_lifecycle_; }
    bool poll_app() noexcept;
    void set_wifi_inspector(WifiInspector &inspector, WifiSurvey &survey) noexcept {
        wifi_ = &inspector; inspector.configure(survey);
        system_.hardware.wifi_registered();
    }
    bool wifi_from_red() const noexcept { return app_lifecycle_.foreground(AppId::network) && wifi_ != nullptr; }
    const WifiInspector *wifi() const noexcept { return wifi_; }
    bool poll_wifi() noexcept;
    void set_auxiliary(AuxiliaryControls &controls) noexcept {
        auxiliary_=&controls;
        if (audio_control()) system_.hardware.set(HardwareCapability::audio,CapabilityState::pending);
    }
    bool ble_from_red() const noexcept { return ble_control() && system_.monotonic_ms && !safe_boot_ &&
        settings_fault_ == RecoveryFault::none && app_lifecycle_.foreground(AppId::network); }
    const BleInspector *ble() const noexcept { return ble_control(); }
    bool poll_ble() noexcept;
    int audio_volume() const noexcept { return audio_control() ? audio_control()->volume() : 0; }
    AudioStatus audio_status() const noexcept { return audio_control() ? audio_control()->status() : AudioStatus::unavailable; }
    const SensorManager *sensors() const noexcept { return sensor_control(); }
    bool sensors_available() const noexcept { return sensor_control() && system_.monotonic_ms &&
        !safe_boot_ && settings_fault_ == RecoveryFault::none && recovery_fault_ == RecoveryFault::none &&
        utility_return_!=LockScreen::system_info; }
    bool poll_sensors() noexcept;
    // Explicit lock-and-display-standby is provided by the owning runtime.
    bool standby_available() const noexcept {
        return auxiliary_ && auxiliary_->standby && system_.monotonic_ms &&
            !safe_boot_ && settings_fault_==RecoveryFault::none && recovery_fault_==RecoveryFault::none;
    }
    int selection() const noexcept { return selection_; }
    int password_length() const noexcept { return static_cast<int>(input_.value().size()); }
    bool invalid() const noexcept { return invalid_; }
    const Shell &shell() const noexcept { return shell_; }
    const Appearance& appearance() const noexcept { return system_.appearance; }
    void set_theme_store(ThemeStore *store) noexcept { system_.theme_store = store; }
    const FileBrowser &files() const noexcept { return files_; }
    const TextEditor &editor() const noexcept { return editor_; }
    const FileViewer &viewer() const noexcept { return viewer_; }
    bool poll_viewer() noexcept;
    void storage_changed(bool mounted) noexcept;
    int brightness() const noexcept { return system_.brightness; }
    BatterySaver battery_saver() const noexcept { return battery_saver_; }
    int battery_percent() const noexcept { return battery_percent_; }
    // Accept only a trustworthy, already-filtered percentage; -1 means unavailable.
    bool update_battery_percent(int percent) noexcept;
    void post_header_notice(HeaderNotice notice) noexcept;
    void expire_header_notice() noexcept {
        if (header_notices_.pending() && system_.monotonic_ms) header_notices_.expire(system_.monotonic_ms());
    }
    HeaderNotice header_notice() const noexcept {
        if (screen_ == LockScreen::lock || screen_ == LockScreen::powered_off) return HeaderNotice::none;
        if (safe_boot_) return HeaderNotice::safe_boot;
        const auto &mode = system_.degraded;
        const auto sd = mode.has(DegradedCause::sd);
        const auto ram = mode.has(DegradedCause::ram);
        const auto wifi = mode.has(DegradedCause::wifi);
        if (static_cast<int>(sd) + static_cast<int>(ram) + static_cast<int>(wifi) > 1)
            return HeaderNotice::degraded_multiple;
        if (sd) return HeaderNotice::degraded_sd;
        if (ram) return HeaderNotice::degraded_ram;
        if (wifi) return HeaderNotice::degraded_wifi;
        return header_notices_.pending() && system_.monotonic_ms
            ? header_notices_.active(system_.monotonic_ms()) : HeaderNotice::none;
    }
    bool battery_saver_active() const noexcept {
        return battery_saver_active_;
    }
    static constexpr int battery_saver_brightness = 35;
    int effective_brightness() const noexcept {
        return battery_saver_active() && brightness() > battery_saver_brightness
            ? battery_saver_brightness : brightness();
    }
    DisplayTimeout effective_display_timeout() const noexcept {
        if (!battery_saver_active()) return display_timeout_;
        const auto limit = display_timeout_ms(display_timeout_);
        return !limit || limit > 30000 ? DisplayTimeout::seconds30 : display_timeout_;
    }
    DisplayTimeout display_timeout() const noexcept { return display_timeout_; }
    bool dim_before_off() const noexcept { return dim_before_off_; }
    KeyRepeatMode key_repeat_mode() const noexcept { return key_repeat_mode_; }
    const char *last_test_key() const noexcept { return last_test_key_.data(); }
    unsigned test_key_count() const noexcept { return test_key_count_; }
    int terminal_settings_selection() const noexcept { return terminal_settings_selection_; }
    TerminalStart terminal_start() const noexcept { return terminal_start_; }
    UnlockDestination unlock_destination() const noexcept { return unlock_destination_; }
    ReadingFont reading_font() const noexcept { return reading_font_; }
    bool keep_history() const noexcept { return keep_history_; }
    HistoryNotice history_notice() const noexcept { return history_notice_; }
    AutoLock auto_lock() const noexcept { return auto_lock_; }
    bool quick_lock() const noexcept { return quick_lock_; }
    bool poll_auto_lock() noexcept;
    int security_selection() const noexcept { return security_selection_; }
    bool can_change_key() const noexcept { return change_key_ != nullptr; }
    KeyChangeStage key_change_stage() const noexcept { return key_change_stage_; }
    SecurityNotice security_notice() const noexcept { return security_notice_; }
    int key_change_length() const noexcept;
    using ChangeKey = CredentialChange (*)(void *, std::u16string_view, std::u16string_view) noexcept;
    void set_change_key(ChangeKey change, void *context) noexcept { change_key_ = change; change_context_ = context; }
    bool open_security_settings() noexcept;
    int settings_selection() const noexcept { return settings_selection_; }
    int accent_index() const noexcept { return accent_index_; }
    void load_settings(SettingsStore &store, bool safe_boot = false) noexcept;
    SettingsStatus settings_status() const noexcept;
    ConfigurationIntegrity settings_integrity() const noexcept;
    ResetSettingsNotice reset_settings_notice() const noexcept { return reset_settings_notice_; }
    RecoveryFault recovery_fault() const noexcept { return recovery_fault_; }
    bool recovery_can_reset() const noexcept {
        return settings_store_ != nullptr && !safe_boot_ &&
            (recovery_fault_ != RecoveryFault::settings_recovered || settings_fault_ == RecoveryFault::settings_recovered);
    }
    bool safe_boot() const noexcept { return safe_boot_; }
    const char *firmware_version() const noexcept {
        return system_.firmware_version ? system_.firmware_version() : nullptr;
    }
    void power_off() noexcept;
    void disable_power_control() noexcept { system_.power_control_unavailable = true; }
    void set_battery_reader(int (*read_mv)() noexcept) noexcept { system_.battery_mv = read_mv; }
    void set_clocks(std::uint64_t (*mono)() noexcept, std::int64_t (*utc)() noexcept) noexcept {
        system_.monotonic_ms = mono; system_.utc_seconds = utc; system_.clock_service_registered = false;
    }
    void set_system_clock(SystemClock &clock) noexcept {
        system_.system_clock = &clock; system_.clock_service_registered = true;
    }
    const ClockDisplay *clock_display() const noexcept {
        const auto *clock = system_.clock();
        return clock && system_.monotonic_ms ? clock->display(system_.monotonic_ms()) : nullptr;
    }
    void set_firmware_version(const char *(*read)() noexcept) noexcept { system_.firmware_version = read; }
    void set_rebooter(void (*reboot)() noexcept) noexcept { system_.reboot = reboot; }
    // Configure before opening Monitor; the runtime owner outlives this flow.
    void set_event_log(EventLog *log) noexcept { journal_ = log; system_.event_log = log; notifications_.reset(); }
    const DegradedMode &degraded_mode() const noexcept { return system_.degraded; }
    const HardwareCapabilities &hardware_capabilities() const noexcept { return system_.hardware; }
    bool observe_media_health(MediaDiagnostic state) noexcept;
    bool observe_memory_margin(Bytes largest) noexcept;
    AppMemoryState app_memory_state() const noexcept { return system_.memory_admission.state(); }
    bool observe_wifi_health(bool failed) noexcept;
    void set_monitor_probe(ResourceMonitor::Source source, ResourceMonitor::Probe probe, void *context) noexcept {
        monitor_source_ = source; monitor_probe_ = probe; monitor_context_ = context;
    }
    ResourceMonitor::Mask poll_monitor(std::uint32_t now_ms) noexcept;
    const NetSnapshot &net_diagnostic() const noexcept { return net_diagnostic_; }
    bool net_help() const noexcept { return net_help_; }
    const ResourceMonitor &monitor() const noexcept { return monitor_; }
    const StorageManager &storage() const noexcept { return storage_; }

  private:
    bool press_settings(LockKey key) noexcept;
    bool press_battery_settings(LockKey key) noexcept;
    bool press_terminal_settings(LockKey key) noexcept;
    bool press_keyboard_test(LockKey key) noexcept;
    bool press_system_info(LockKey key) noexcept;
    bool press_security_settings(LockKey key) noexcept;
    bool press_change_key(LockKey key) noexcept;
    bool adjust_setting(SettingsRow row, int direction) noexcept;
    bool activate_setting(SettingsRow row) noexcept;

    bool press_terminal(LockKey key) noexcept;
    bool press_files(LockKey key) noexcept;
    bool press_editor(LockKey key) noexcept;
    bool press_viewer(LockKey key) noexcept;
    bool submit_terminal() noexcept;
    bool cancel_terminal_action() noexcept;
    bool leave_terminal() noexcept;

    bool press_lock(LockKey key) noexcept;
    bool press_menu(LockKey key) noexcept;
    bool press_global_search(LockKey key) noexcept;
    bool open_notifications() noexcept;
    bool press_notifications(LockKey key) noexcept;
    bool open_quick_settings() noexcept;
    bool press_quick_settings(LockKey key) noexcept;
    bool press_apps(LockKey key) noexcept;
    bool press_app_tool(LockKey key) noexcept;
    bool observe_app_step(std::uint64_t before) noexcept;
    void record_app_event(EventCode code) noexcept;
    bool press_monitor(LockKey key) noexcept;
    bool press_storage(LockKey key) noexcept;
    bool storage_control_allowed() const noexcept;
    bool press_net_diag(LockKey key) noexcept;
    bool press_wifi_inspector(LockKey key) noexcept;
    bool press_ble_inspector(LockKey key) noexcept;
    bool press_sensors(LockKey key) noexcept;
    bool press_recovery(LockKey key) noexcept;
    bool open_session_dock() noexcept;
    bool press_session_dock(LockKey key) noexcept;
    bool park_session() noexcept;
    bool terminal_can_park() const noexcept;
    bool resume_workspace() noexcept;
    bool resume_apps() noexcept;
    void invalidate_parked_documents(bool media_lost) noexcept;

    void open_terminal() noexcept;
    void open_apps() noexcept;
    bool launch_selected_app() noexcept;
    void close_app(AppExit reason) noexcept;
    SettingsValues settings_values() const noexcept { return {system_.brightness, accent_index_, display_timeout_, dim_before_off_, key_repeat_mode_, terminal_start_, keep_history_, auto_lock_, reading_font_, unlock_destination_, quick_lock_, app_order_, app_favorites_, battery_saver_}; }
    void apply_settings(SettingsValues values) noexcept {
        system_.brightness = values.brightness;
        accent_index_ = values.accent;
        display_timeout_ = values.display_timeout;
        dim_before_off_ = values.dim_before_off;
        key_repeat_mode_ = values.key_repeat;
        terminal_start_ = values.terminal_start;
        keep_history_ = values.keep_history;
        reading_font_ = values.reading_font;
        unlock_destination_ = values.unlock_destination;
        app_order_ = values.app_order;
        app_favorites_ = values.app_favorites;
        auto_lock_ = values.auto_lock;
        quick_lock_ = values.quick_lock;
        battery_saver_ = values.battery_saver;
    }
    DisplayTimeout display_timeout_ = DisplayTimeout::never;
    BatterySaver battery_saver_ = BatterySaver::auto20;
    BatterySaver effective_battery_mode() const noexcept {
        return in_settings() ? settings_at_entry_.battery_saver : battery_saver_;
    }
    void refresh_battery_saver(bool mode_changed = false) noexcept;
    int battery_percent_ = -1;
    bool battery_saver_active_ = false;
    // Pack the existing monitor source into alignment padding.
    ResourceMonitor::Source monitor_source_ = ResourceMonitor::Source::unknown;
    HeaderNotices header_notices_{};
    bool dim_before_off_ = true;
    KeyRepeatMode key_repeat_mode_ = KeyRepeatMode::normal;
    std::array<char, 24> last_test_key_{};
    unsigned test_key_count_ = 0;
    TerminalStart terminal_start_ = TerminalStart::home;
    ReadingFont reading_font_ = ReadingFont::compact;
    UnlockDestination unlock_destination_ = UnlockDestination::menu;
    bool keep_history_ = false;
    Card::Path last_terminal_dir_{'/'};
    int terminal_settings_selection_ = 0;
    HistoryNotice history_notice_ = HistoryNotice::none;
    bool note_activity() noexcept;
    bool in_settings() const noexcept;
    bool lock_and_resume() noexcept;
    AutoLock effective_auto_lock() const noexcept;
    LockInput &key_change_input() noexcept;
    void reset_key_change() noexcept;
    bool quick_lock_ = false;
    AutoLock auto_lock_ = AutoLock::never;
    std::uint64_t last_input_ms_ = 0;
    bool input_clock_started_ = false, resume_after_unlock_ = false, refresh_files_after_unlock_ = false;
    bool resume_app_after_unlock_ = false;
    LockScreen unlock_return_ = LockScreen::menu;
    int security_selection_ = 0;
    SecurityNotice security_notice_ = SecurityNotice::none;
    KeyChangeStage key_change_stage_ = KeyChangeStage::current;
    LockInput old_key_, new_key_, repeated_key_;
    ChangeKey change_key_ = nullptr;
    void *change_context_ = nullptr;
    bool save_settings() noexcept;
    bool persist_settings(SettingsValues values) noexcept;
    bool handle_reset_confirmation(LockKey key) noexcept;
    void open_recovery(RecoveryFault fault, LockScreen return_to) noexcept;
    bool restore_boot_preferences() noexcept;
    RecoveryFault settings_fault_ = RecoveryFault::none, recovery_fault_ = RecoveryFault::none;
    LockScreen recovery_return_ = LockScreen::menu;
    ResetSettingsNotice reset_settings_notice_ = ResetSettingsNotice::none;
    SettingsStore *settings_store_ = nullptr;
    bool safe_boot_ = false;
    SettingsValues settings_at_entry_{}, settings_on_disk_{};
    bool settings_on_disk_known_ = false, settings_need_upgrade_ = false, settings_saved_ = false, settings_failed_ = false;
    Verify verify_;
    const void *credential_;
    LockInput input_;
    SystemControls system_;
    EventLog *journal_ = nullptr;
    NotificationCenter notifications_{};
    bool record_degradation(DegradedChange change, EventCode enter, EventCode recover) noexcept;
    Shell shell_;
    FileBrowser files_;
    TextEditor editor_;
    FileViewer viewer_;
    NetSnapshot net_diagnostic_{};
    bool net_help_ = false;
    ResourceMonitor monitor_{};
    StorageManager storage_;
    ResourceMonitor::Probe monitor_probe_ = nullptr;
    void *monitor_context_ = nullptr;
    Apps apps_{};
    GlobalSearch global_search_{};
    AppLifecycle app_lifecycle_{};
    SessionDock dock_{};
    AppOrder app_order_ = AppOrder::original;
    AppFavorites app_favorites_ = 0;
    WifiInspector *wifi_ = nullptr;
    AuxiliaryControls *auxiliary_ = nullptr;
    BleInspector *ble_control() const noexcept { return auxiliary_ ? auxiliary_->ble : nullptr; }
    AudioControl *audio_control() const noexcept { return auxiliary_ ? auxiliary_->audio : nullptr; }
    SensorManager *sensor_control() const noexcept { return auxiliary_ ? auxiliary_->sensors : nullptr; }
    LockScreen utility_return_ = LockScreen::terminal;
    LockScreen file_return_ = LockScreen::menu;
    LockScreen screen_ = LockScreen::lock;
    int selection_ = 0, settings_selection_ = 0, accent_index_ = 0;
    bool invalid_ = false;
};

} // namespace basalt
