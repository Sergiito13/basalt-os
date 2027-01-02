#include <cstdio>
#include "basalt/lock_flow.hpp"
#include "basalt/system_identity.hpp"

namespace basalt {

bool strong_local_key(std::u16string_view value) noexcept {
    if (value.size() < 12 || value.size() > LockInput::capacity) return false;
    bool letter = false, other = false;
    unsigned distinct = 0;
    for (std::size_t i = 0; i < value.size(); ++i) {
        const auto c = value[i];
        if (c < 33 || c > 126) return false;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) letter = true;
        else other = true;
        distinct += value.find(c) == i;
    }
    return letter && other && distinct >= 6;
}

bool LockFlow::in_settings() const noexcept {
    return screen_ == LockScreen::settings || screen_ == LockScreen::quick_settings || screen_ == LockScreen::system_info ||
        screen_ == LockScreen::keyboard_test || screen_ == LockScreen::terminal_settings ||
        screen_ == LockScreen::battery_settings ||
        screen_ == LockScreen::security_settings || screen_ == LockScreen::change_key ||
        (screen_ == LockScreen::monitor && utility_return_ == LockScreen::system_info);
}

AutoLock LockFlow::effective_auto_lock() const noexcept {
    return in_settings() ? settings_at_entry_.auto_lock : auto_lock_;
}

bool LockFlow::poll_auto_lock() noexcept {
    const auto limit = auto_lock_ms(effective_auto_lock());
    if (!system_.monotonic_ms || !limit) {
        input_clock_started_ = false;
        return false;
    }
    const auto now = system_.monotonic_ms();
    if (!input_clock_started_ || now < last_input_ms_) {
        last_input_ms_ = now;
        input_clock_started_ = true;
    }
    if (screen_ == LockScreen::lock || screen_ == LockScreen::powered_off || now - last_input_ms_ < limit)
        return false;
    return lock_and_resume();
}

bool LockFlow::lock_and_resume() noexcept {
    notifications_.reset();
    if (screen_ == LockScreen::notifications) screen_ = LockScreen::menu;
    if (screen_ == LockScreen::global_search) {
        global_search_.clear(); screen_ = LockScreen::menu;
    }
    const bool settings = in_settings();
    monitor_.cancel_hardware();
    monitor_.close_capabilities();
    monitor_.close_report();
    storage_.close();
    storage_.revoke_write();
    editor_.cancel_save_confirmation();
    if (shell_.confirming_create()) shell_.cancel_remove();
    if (settings) {
        apply_settings(settings_at_entry_);
        reset_settings_notice_ = ResetSettingsNotice::none;
        if (screen_ == LockScreen::monitor) monitor_.close();
    }
    if (screen_ == LockScreen::recovery) reset_settings_notice_ = ResetSettingsNotice::none;
    reset_key_change();
    shell_.cancel_ssh();
    if (shell_.searching()) shell_.cancel_search();
    if (shell_.integrity_pending()) shell_.cancel_utility();
    if (screen_ == LockScreen::viewer) {
        viewer_.cancel_input();
        viewer_.cancel_search();
    }
    if (screen_ == LockScreen::wifi_inspector && wifi_) wifi_->cancel_task();
    if (screen_ == LockScreen::ble_inspector && ble_control()) { ble_control()->close(); screen_ = LockScreen::net_diag; }
    if (screen_ == LockScreen::sensor_manager && sensor_control()) { sensor_control()->close(); screen_=LockScreen::monitor; }
    // Only suspend/resume a foreground owner for the lock itself. A parked app
    // must not be resumed behind a different workspace when authentication succeeds.
    resume_app_after_unlock_ = app_lifecycle_.suspend();
    input_.clear();
    last_terminal_dir_ = {'/'};
    invalid_ = false;
    header_notices_.clear();
    resume_after_unlock_ = true;
    unlock_return_ = settings ? LockScreen::menu : screen_;
    screen_ = LockScreen::lock;
    return true;
}

bool LockFlow::note_activity() noexcept {
    if (poll_auto_lock()) return true;
    if (system_.monotonic_ms && auto_lock_ms(effective_auto_lock())) {
        last_input_ms_ = system_.monotonic_ms();
        input_clock_started_ = true;
    }
    return false;
}

LockInput &LockFlow::key_change_input() noexcept {
    return key_change_stage_ == KeyChangeStage::current ? old_key_ :
           key_change_stage_ == KeyChangeStage::replacement ? new_key_ : repeated_key_;
}

int LockFlow::key_change_length() const noexcept {
    return static_cast<int>((key_change_stage_ == KeyChangeStage::current ? old_key_ :
        key_change_stage_ == KeyChangeStage::replacement ? new_key_ : repeated_key_).value().size());
}

void LockFlow::reset_key_change() noexcept {
    old_key_.clear();
    new_key_.clear();
    repeated_key_.clear();
    key_change_stage_ = KeyChangeStage::current;
}

bool LockFlow::open_security_settings() noexcept {
    if (note_activity()) return true;
    if (screen_ != LockScreen::menu) return false;
    settings_at_entry_ = settings_values();
    settings_selection_ = static_cast<int>(SettingsRow::security);
    settings_saved_ = settings_failed_ = false;
    security_selection_ = 0;
    security_notice_ = SecurityNotice::none;
    screen_ = LockScreen::security_settings;
    return true;
}

bool LockInput::append(char16_t character) noexcept {
    const char16_t high = pending_high_surrogate_;
    pending_high_surrogate_ = 0;
    if (character >= 0xd800 && character <= 0xdbff) {
        if (length_ + 2 <= capacity) {
            pending_high_surrogate_ = character;
        }
        return false;
    }
    if (character >= 0xdc00 && character <= 0xdfff) {
        if (!high) {
            return false;
        }
        data_[length_++] = high;
    } else if (character < u' ' || (character >= 0x7f && character <= 0x9f) ||
               length_ == capacity) {
        return false;
    }
    data_[length_++] = character;
    return true;
}

bool LockInput::backspace() noexcept {
    pending_high_surrogate_ = 0;
    if (length_ == 0) {
        return false;
    }
    const char16_t last = data_[--length_];
    data_[length_] = 0;
    if (last >= 0xdc00 && last <= 0xdfff && length_ && data_[length_ - 1] >= 0xd800 &&
        data_[length_ - 1] <= 0xdbff) {
        data_[--length_] = 0;
    }
    return true;
}

void LockInput::clear() noexcept {
    volatile char16_t *data = data_.data();
    for (std::size_t index = 0; index < capacity; ++index) {
        data[index] = 0;
    }
    length_ = 0;
    pending_high_surrogate_ = 0;
}

bool LockFlow::poll_viewer() noexcept {
    if (screen_ != LockScreen::viewer) return false;
    const bool changed = viewer_.poll();
    const auto error = viewer_.error();
    if (error != Card::Error::missing && error != Card::Error::io) return changed;
    shell_.storage_lost();
    viewer_.close();
    screen_ = LockScreen::terminal;
    return true;
}

bool LockFlow::record_degradation(DegradedChange change, EventCode enter, EventCode recover) noexcept {
    if (change == DegradedChange::unchanged) return false;
    if (journal_ && system_.monotonic_ms)
        journal_->record(change == DegradedChange::entered ? enter : recover, system_.monotonic_ms());
    return true;
}

bool LockFlow::observe_media_health(MediaDiagnostic state) noexcept {
    const auto previous = system_.hardware;
    system_.hardware.media(state, system_.simulated);
    const auto change = system_.degraded.media(state);
    if (change == DegradedChange::entered && dock_.workspace != WorkspaceSession::none) {
        shell_.storage_lost();
        last_terminal_dir_ = {'/'};
        invalidate_parked_documents(true);
    }
    const bool degraded = record_degradation(change, EventCode::degraded_sd, EventCode::recovered_sd);
    return degraded || ((monitor_.capabilities_open() || screen_ == LockScreen::menu) &&
                        !(previous == system_.hardware));
}

bool LockFlow::observe_memory_margin(Bytes largest) noexcept {
    const bool admission_changed = system_.memory_admission.observe(largest);
    const auto change = system_.degraded.memory(largest);
    if (change == DegradedChange::entered) invalidate_parked_documents(false);
    return record_degradation(change, EventCode::degraded_ram, EventCode::recovered_ram) ||
           (admission_changed && (screen_ == LockScreen::menu || screen_ == LockScreen::monitor));
}

bool LockFlow::observe_wifi_health(bool failed) noexcept {
    const auto previous = system_.hardware;
    system_.hardware.wifi_result(failed, system_.simulated);
    const bool degraded = record_degradation(system_.degraded.wifi(failed), EventCode::degraded_wifi,
                                             EventCode::recovered_wifi);
    return degraded || (screen_ == LockScreen::apps && apps_.selected() == AppId::network &&
                        !(previous == system_.hardware));
}

void LockFlow::storage_changed(bool mounted) noexcept {
    system_.hardware.storage_mounted(mounted);
    // If an attempted report export triggered recovery, retain its historical
    // success/failure indicator until this report is closed. No grant survives.
    storage_.revoke_write(monitor_.report_open());
    storage_.observe({}, false);
    if (screen_ == LockScreen::powered_off) return;
    const bool locked = screen_ == LockScreen::lock;
    if (locked && !resume_after_unlock_ && !dock_.occupied()) return;
    if (!mounted || dock_.workspace == WorkspaceSession::files)
        invalidate_parked_documents(!mounted);
    // Invalidate suspended work without reading media or leaving the lock screen.
    if (!mounted) {
        shell_.storage_lost();
        last_terminal_dir_ = {'/'};
    }
    if (locked && !resume_after_unlock_) return;
    auto &session_screen = locked ? unlock_return_ : screen_;
    if (!mounted) {
        if (session_screen == LockScreen::viewer) {
            viewer_.close();
            session_screen = LockScreen::terminal;
        }
        if (session_screen == LockScreen::editor) editor_.detach_storage();
    }
    if (session_screen == LockScreen::files) {
        if (locked) {
            files_.close();
            refresh_files_after_unlock_ = true;
        } else files_.open();
    }
}

bool LockFlow::type(char16_t character) noexcept {
    if (note_activity()) return true;
    if (screen_ == LockScreen::change_key) {
        auto &field = key_change_input();
        if (field.value().size() == LockInput::capacity) {
            reset_key_change();
            security_notice_ = SecurityNotice::too_long;
            return true;
        }
        security_notice_ = SecurityNotice::none;
        return field.append(character);
    }
    if (screen_ == LockScreen::keyboard_test) {
        if (character >= u'!' && character <= u'~')
            std::snprintf(last_test_key_.data(), last_test_key_.size(), "%c", static_cast<int>(character));
        else if (character == u' ')
            std::snprintf(last_test_key_.data(), last_test_key_.size(), "Espacio");
        else if (character < u' ') return false;
        else std::snprintf(last_test_key_.data(), last_test_key_.size(), "U+%04X", static_cast<unsigned>(character));
        if (test_key_count_ < 9999) ++test_key_count_;
        return true;
    }
    if (screen_ == LockScreen::wifi_inspector && wifi_) return wifi_->type(character);
    if (screen_ == LockScreen::global_search) return global_search_.type(character);
    if (screen_ == LockScreen::terminal) return shell_.type(character);
    if (screen_ == LockScreen::editor) return editor_.insert(character);
    if (screen_ == LockScreen::app_tool) return app_lifecycle_.foreground() && apps_.type(character);
    if (screen_ == LockScreen::viewer) return viewer_.type(character);
    if (screen_ != LockScreen::lock || !input_.append(character)) {
        return false;
    }
    invalid_ = false;
    return true;
}

void LockFlow::load_settings(SettingsStore &store, bool safe_boot) noexcept {
    storage_.revoke_write();
    notifications_.reset();
    settings_store_ = &store;
    SettingsStore::Record record{};
    SettingsValues values{};
    const auto loaded = store.read(record);
    const bool recovered = SettingsStore::recovered(loaded);
    settings_on_disk_known_ = (loaded == SettingsStore::Read::ready || recovered) && SettingsStore::decode(record, values);
    settings_need_upgrade_ = settings_on_disk_known_ && record[4] < SettingsStore::version;
    settings_fault_ = recovered && settings_on_disk_known_ ? RecoveryFault::settings_recovered :
        loaded == SettingsStore::Read::io ? RecoveryFault::settings_io :
        !settings_on_disk_known_ && loaded != SettingsStore::Read::missing ? RecoveryFault::settings_invalid :
        RecoveryFault::none;
    if (settings_on_disk_known_) settings_on_disk_ = values;
    // Incomplete, unknown or invalid records never prevent the lock screen.
    safe_boot_ = safe_boot && (settings_fault_ == RecoveryFault::none || settings_fault_ == RecoveryFault::settings_recovered);
    if (safe_boot_) {
        // Overlay only startup preferences; never weaken an existing lock policy.
        values.brightness = SettingsValues{}.brightness;
        values.accent = SettingsValues{}.accent;
        values.display_timeout = DisplayTimeout::never;
        values.key_repeat = KeyRepeatMode::normal;
        values.unlock_destination = UnlockDestination::menu;
        values.terminal_start = TerminalStart::home;
        values.battery_saver = BatterySaver::auto20;
    }
    apply_settings(settings_on_disk_known_ ? values : SettingsValues{});
    refresh_battery_saver(true);
}

ConfigurationIntegrity LockFlow::settings_integrity() const noexcept {
    if (!settings_store_) return ConfigurationIntegrity::unknown;
    if (settings_fault_ == RecoveryFault::settings_recovered) return ConfigurationIntegrity::recovered;
    if (settings_fault_ == RecoveryFault::settings_io) return ConfigurationIntegrity::unreadable;
    if (settings_fault_ == RecoveryFault::settings_invalid) return ConfigurationIntegrity::invalid;
    if (!settings_on_disk_known_) return ConfigurationIntegrity::defaults;
    return settings_need_upgrade_ ? ConfigurationIntegrity::legacy : ConfigurationIntegrity::crc_valid;
}

SettingsStatus LockFlow::settings_status() const noexcept {
    if (settings_failed_) return SettingsStatus::failed;
    if (!(settings_values() == settings_at_entry_)) return SettingsStatus::dirty;
    return settings_saved_ ? SettingsStatus::saved : SettingsStatus::current;
}

bool LockFlow::persist_settings(SettingsValues pending) noexcept {
    // Safe preferences are temporary; never overwrite the durable record with them.
    const bool recovered = settings_fault_ == RecoveryFault::settings_recovered;
    const bool restoring = screen_ == LockScreen::recovery && reset_settings_notice_ == ResetSettingsNotice::confirm;
    if (safe_boot_ || (recovered && !restoring) || !settings_store_ || !pending.valid() ||
        ((recovered || !settings_on_disk_known_ || settings_need_upgrade_ || !(pending == settings_on_disk_)) &&
         !settings_store_->write(SettingsStore::encode(pending)))) {
        settings_failed_ = true;
        return false;
    }
    settings_on_disk_ = settings_at_entry_ = pending;
    settings_on_disk_known_ = settings_saved_ = true;
    settings_need_upgrade_ = false;
    settings_fault_ = RecoveryFault::none;
    settings_failed_ = false;
    return true;
}

bool LockFlow::handle_reset_confirmation(LockKey key) noexcept {
    if (key == LockKey::escape) {
        reset_settings_notice_ = ResetSettingsNotice::none;
        return true;
    }
    if (key != LockKey::enter) return false;
    const SettingsValues defaults = screen_ == LockScreen::recovery && settings_fault_ == RecoveryFault::settings_recovered ? settings_on_disk_ : SettingsValues{};
    if (!persist_settings(defaults)) {
        reset_settings_notice_ = ResetSettingsNotice::failed;
        return true;
    }
    apply_settings(defaults);
    if (screen_ == LockScreen::recovery) apps_.configure(app_order_, app_favorites_, true);
    refresh_battery_saver(true);
    reset_settings_notice_ = ResetSettingsNotice::restored;
    return true;
}

bool LockFlow::restore_boot_preferences() noexcept {
    if (!safe_boot_) return false;
    safe_boot_ = false;
    apply_settings(settings_on_disk_known_ ? settings_on_disk_ : SettingsValues{});
    settings_at_entry_ = settings_values();
    settings_failed_ = settings_saved_ = false;
    refresh_battery_saver(true);
    if (journal_) journal_->record(EventCode::safe_boot_restored,
        system_.monotonic_ms ? system_.monotonic_ms() : 0);
    if (settings_fault_ == RecoveryFault::settings_recovered) {
        open_recovery(settings_fault_, LockScreen::menu);
    } else {
        recovery_fault_ = RecoveryFault::none;
        screen_ = LockScreen::menu;
    }
    return true;
}

void LockFlow::open_recovery(RecoveryFault fault, LockScreen return_to) noexcept {
    storage_.revoke_write();
    if (screen_ == LockScreen::wifi_inspector && wifi_) wifi_->close();
    if (screen_ == LockScreen::ble_inspector && ble_control()) ble_control()->close();
    if (sensor_control()) sensor_control()->close();
    notifications_.reset();
    recovery_fault_ = fault;
    recovery_return_ = return_to;
    reset_settings_notice_ = ResetSettingsNotice::none;
    screen_ = LockScreen::recovery;
}

bool LockFlow::poll_ble() noexcept {
    return screen_ == LockScreen::ble_inspector && ble_from_red() && ble_control()->poll(system_.monotonic_ms());
}

bool LockFlow::poll_sensors() noexcept {
    return screen_==LockScreen::sensor_manager && sensors_available() && sensor_control()->poll(system_.monotonic_ms());
}

bool LockFlow::poll_wifi() noexcept {
    if (!wifi_) return false;
    const bool active = screen_ == LockScreen::wifi_inspector && app_lifecycle_.foreground(AppId::network);
    const bool changed = active && wifi_->poll(system_.monotonic_ms ? system_.monotonic_ms() : 0);
    // A background cleanup can finish after the inspector is closed/locked.
    // Observe the sticky provider fault without starting any operation.
    if (wifi_->cleanup_fault()) return observe_wifi_health(true) || changed;
    if (!changed) return false;
    if (wifi_->view() == WifiInspector::View::connection) return true;
    if (wifi_->failed()) observe_wifi_health(true);
    else if (wifi_->measured()) observe_wifi_health(false);
    // No networks is a valid result. Only a provider failure before the first
    // usable result prevents the app from opening. Later transient errors stay in Wi-Fi.
    if (!wifi_->available() || (wifi_->failed() && !wifi_->measured())) {
        if (wifi_->available()) wifi_->close();
        app_lifecycle_.enter_recovery();
        open_recovery(RecoveryFault::wifi, LockScreen::net_diag);
    }
    return true;
}

void LockFlow::refresh_battery_saver(bool mode_changed) noexcept {
    const auto mode = effective_battery_mode();
    const int limit = battery_threshold(mode);
    if (!limit) battery_saver_active_ = mode == BatterySaver::manual;
    else if (battery_percent_ >= 0)
        battery_saver_active_ = battery_percent_ <= limit ||
            (!mode_changed && battery_saver_active_ && battery_percent_ < limit + 5);
    else if (mode_changed) battery_saver_active_ = false;
    // A missing sample does not start or interrupt an ongoing automatic session.
}

void LockFlow::post_header_notice(HeaderNotice notice) noexcept {
    if (screen_ == LockScreen::lock || screen_ == LockScreen::powered_off || !system_.monotonic_ms) return;
    const auto now = system_.monotonic_ms();
    header_notices_.post(notice, now);
    if (!journal_ || safe_boot_ || screen_ == LockScreen::recovery || settings_fault_ != RecoveryFault::none) return;
    switch (notice) {
    case HeaderNotice::saver_enabled: journal_->record(EventCode::saver_enabled, now); break;
    case HeaderNotice::saver_disabled: journal_->record(EventCode::saver_disabled, now); break;
    case HeaderNotice::settings_saved: journal_->record(EventCode::settings_saved, now); break;
    case HeaderNotice::sessions_busy: journal_->record(EventCode::sessions_busy, now); break;
    default: break;
    }
}

bool LockFlow::update_battery_percent(int percent) noexcept {
    percent = percent >= 0 && percent <= 100 ? percent : -1;
    if (battery_percent_ == percent) return false;
    battery_percent_ = percent;
    const bool previous = battery_saver_active_;
    refresh_battery_saver();
    if (previous != battery_saver_active_)
        post_header_notice(battery_saver_active_ ? HeaderNotice::saver_enabled : HeaderNotice::saver_disabled);
    return true;
}

bool LockFlow::save_settings() noexcept {
    // Even on I/O failure, the key was handled and the notice must be drawn.
    const bool previous_saver = battery_saver_active();
    const auto previous_mode = effective_battery_mode();
    if (persist_settings(settings_values())) {
        refresh_battery_saver(previous_mode != effective_battery_mode());
        post_header_notice(previous_saver == battery_saver_active_ ? HeaderNotice::settings_saved :
            battery_saver_active_ ? HeaderNotice::saver_enabled : HeaderNotice::saver_disabled);
    }
    return true;
}

void LockFlow::open_terminal() noexcept {
    if (resume_workspace()) return;
    if (terminal_start_ == TerminalStart::sd)
        shell_.set_start_directory("/sd");
    else if (terminal_start_ == TerminalStart::last)
        shell_.set_start_directory(last_terminal_dir_.data());
    if (keep_history_) {
        const auto restored = shell_.restore_saved_history();
        history_notice_ = (restored == HistoryStore::Read::io || restored == HistoryStore::Read::invalid)
            ? HistoryNotice::load_error : HistoryNotice::none;
    }
    screen_ = LockScreen::terminal;
}

void LockFlow::power_off() noexcept {
    notifications_.reset();
    global_search_.clear();
    if (screen_ == LockScreen::settings || screen_ == LockScreen::quick_settings || screen_ == LockScreen::system_info ||
        screen_ == LockScreen::keyboard_test || screen_ == LockScreen::terminal_settings ||
        screen_ == LockScreen::battery_settings ||
        screen_ == LockScreen::security_settings || screen_ == LockScreen::change_key)
        apply_settings(settings_at_entry_);
    reset_key_change();
    resume_after_unlock_ = refresh_files_after_unlock_ = resume_app_after_unlock_ = false;
    dock_ = {};
    last_terminal_dir_ = {'/'};
    last_test_key_.fill(0);
    test_key_count_ = 0;
    input_.clear();
    shell_.reset();
    files_.close();
    editor_.close();
    close_app(AppExit::powered_off);
    monitor_.close();
    storage_.close();
    storage_.revoke_write();
    apps_.reset();
    if (wifi_) wifi_->close();
    if (ble_control()) ble_control()->close();
    if (sensor_control()) sensor_control()->close();
    viewer_.close();
    header_notices_.clear();
    screen_ = LockScreen::powered_off;
}

ResourceMonitor::Mask LockFlow::poll_monitor(std::uint32_t now_ms) noexcept {
    if (screen_ != LockScreen::monitor || !monitor_.due(now_ms)) return 0;
    ResourceSample sample{};
    if (monitor_probe_) monitor_probe_(monitor_context_, sample);
    if (system_.monotonic_ms) sample.uptime_ms = system_.monotonic_ms();
    if (system_.battery_mv) {
        const auto mv = system_.battery_mv();
        if (mv > 0) sample.battery_mv = mv;
    }
    if (system_.temperature_tenths) {
        int value{};
        if (system_.temperature_tenths(value)) sample.temperature_tenths = value;
    }
    if (system_.firmware_version) {
        if (const auto *version = system_.firmware_version()) sample.firmware = version;
    } else sample.firmware = system_identity().version;
    const auto previous = system_.hardware;
    if (sample.diagnostics) {
        system_.hardware.check(HardwareCapability::display, sample.diagnostics->display, system_.simulated);
        system_.hardware.check(HardwareCapability::keyboard, sample.diagnostics->keyboard, system_.simulated);
        system_.hardware.media(sample.diagnostics->storage, system_.simulated);
    }
    if (sample.battery_mv && *sample.battery_mv > 0)
        system_.hardware.set(HardwareCapability::battery, HardwareCapabilities::available(system_.simulated));
    else if (system_.battery_mv)
        system_.hardware.set(HardwareCapability::battery, CapabilityState::unavailable);
    auto changed = monitor_.update(now_ms, sample);
    if (monitor_.capabilities_open() && !(previous == system_.hardware)) changed |= 127;
    const bool storage_dirty = storage_.observe({sample.sd_total.value_or(0), sample.sd_free.value_or(0)},
        sample.sd_mounted == ResourceSample::State::yes && sample.sd_total && sample.sd_free);
    return storage_.active() ? (storage_dirty ? 127 : 0) : changed;
}

bool LockFlow::press(LockKey key) noexcept {
    // An expired session consumes the event before any action on the old screen.
    if (note_activity()) return true;
    // Keyboard test reports this shortcut as input. In settings use committed policy.
    if (key == LockKey::quick_lock && screen_ != LockScreen::keyboard_test &&
        screen_ != LockScreen::powered_off) {
        const bool enabled = in_settings() ? settings_at_entry_.quick_lock : quick_lock_;
        return screen_ != LockScreen::lock && enabled && lock_and_resume();
    }

    if (key == LockKey::sessions && screen_ != LockScreen::keyboard_test)
        return open_session_dock();
    switch (screen_) {
    case LockScreen::sessions: return press_session_dock(key);
    case LockScreen::menu: return press_menu(key);
    case LockScreen::global_search: return press_global_search(key);
    case LockScreen::notifications: return press_notifications(key);
    case LockScreen::quick_settings: return press_quick_settings(key);
    case LockScreen::apps: return press_apps(key);
    case LockScreen::app_tool: return press_app_tool(key);
    case LockScreen::viewer: return press_viewer(key);
    case LockScreen::wifi_inspector: return press_wifi_inspector(key);
    case LockScreen::ble_inspector: return press_ble_inspector(key);
    case LockScreen::sensor_manager: return press_sensors(key);
    case LockScreen::net_diag: return press_net_diag(key);
    case LockScreen::monitor: return press_monitor(key);
    case LockScreen::editor: return press_editor(key);
    case LockScreen::files: return press_files(key);
    case LockScreen::lock: return press_lock(key);
    case LockScreen::terminal: return press_terminal(key);
    case LockScreen::change_key: return press_change_key(key);
    case LockScreen::security_settings: return press_security_settings(key);
    case LockScreen::terminal_settings: return press_terminal_settings(key);
    case LockScreen::keyboard_test: return press_keyboard_test(key);
    case LockScreen::recovery: return press_recovery(key);
    case LockScreen::system_info: return press_system_info(key);
    case LockScreen::battery_settings: return press_battery_settings(key);
    case LockScreen::settings: return press_settings(key);
    case LockScreen::unavailable:
        if (key != LockKey::escape) return false;
        screen_ = LockScreen::menu;
        return true;
    case LockScreen::powered_off: return false;
    }
    return false;
}

bool LockFlow::press_lock(LockKey key) noexcept {
    if (key == LockKey::backspace) {
        return input_.backspace();
    }
    if (key == LockKey::enter) {
        const bool accepted =
            verify_ && !input_.value().empty() && verify_(credential_, input_.value());
        input_.clear();
        invalid_ = !accepted;
        if (accepted) {
            if (resume_after_unlock_) {
                // Resume work in progress instead of applying the landing preference.
                screen_ = unlock_return_;
                if (resume_app_after_unlock_) app_lifecycle_.resume();
                resume_app_after_unlock_ = false;
                if (refresh_files_after_unlock_) {
                    refresh_files_after_unlock_ = false;
                    files_.open();
                }
            } else {
                selection_ = 0;
                if (safe_boot_) {
                    open_recovery(RecoveryFault::boot_interrupted, LockScreen::menu);
                } else if (settings_fault_ != RecoveryFault::none) {
                    open_recovery(settings_fault_, LockScreen::menu);
                } else switch (unlock_destination_) {
                case UnlockDestination::terminal: open_terminal(); break;
                case UnlockDestination::apps:
                    selection_ = 2;
                    open_apps();
                    break;
                default: screen_ = LockScreen::menu; break;
                }
            }
            resume_after_unlock_ = false;
            if (screen_ != LockScreen::recovery && !safe_boot_ && settings_fault_ == RecoveryFault::none)
                notifications_.begin(system_.monotonic_ms ? journal_ : nullptr);
        }
        return true;
    }
    return false;
}

} // namespace basalt
