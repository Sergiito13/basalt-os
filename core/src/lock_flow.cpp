#include <algorithm>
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
    return screen_ == LockScreen::settings || screen_ == LockScreen::system_info ||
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
    const bool settings = in_settings();
    if (settings) {
        apply_settings(settings_at_entry_);
        reset_settings_notice_ = ResetSettingsNotice::none;
        if (screen_ == LockScreen::monitor) monitor_.close();
    }
    if (screen_ == LockScreen::recovery) reset_settings_notice_ = ResetSettingsNotice::none;
    reset_key_change();
    shell_.cancel_ssh();
    if (shell_.searching()) shell_.cancel_search();
    if (screen_ == LockScreen::viewer) {
        viewer_.cancel_input();
        viewer_.cancel_search();
    }
    if (screen_ == LockScreen::wifi_inspector && wifi_) wifi_->cancel_task();
    app_lifecycle_.suspend();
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

void LockFlow::storage_changed(bool mounted) noexcept {
    if (screen_ == LockScreen::powered_off) return;
    const bool locked = screen_ == LockScreen::lock;
    if (locked && !resume_after_unlock_) return;
    // Invalidate suspended work without reading media or leaving the lock screen.
    auto &session_screen = locked ? unlock_return_ : screen_;
    if (!mounted) {
        shell_.storage_lost();
        last_terminal_dir_ = {'/'};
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

void LockFlow::load_settings(SettingsStore &store) noexcept {
    settings_store_ = &store;
    SettingsStore::Record record{};
    SettingsValues values{};
    const auto loaded = store.read(record);
    settings_on_disk_known_ = loaded == SettingsStore::Read::ready && SettingsStore::decode(record, values);
    settings_need_upgrade_ = settings_on_disk_known_ && record[4] < SettingsStore::version;
    settings_fault_ = loaded == SettingsStore::Read::io ? RecoveryFault::settings_io :
        !settings_on_disk_known_ && loaded != SettingsStore::Read::missing ? RecoveryFault::settings_invalid :
        RecoveryFault::none;
    if (settings_on_disk_known_) settings_on_disk_ = values;
    // Incomplete, unknown or invalid records never prevent the lock screen.
    apply_settings(settings_on_disk_known_ ? values : SettingsValues{});
    refresh_battery_saver(true);
}

ConfigurationIntegrity LockFlow::settings_integrity() const noexcept {
    if (!settings_store_) return ConfigurationIntegrity::unknown;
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
    if (!settings_store_ || !pending.valid() ||
        ((!settings_on_disk_known_ || settings_need_upgrade_ || !(pending == settings_on_disk_)) &&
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
    const SettingsValues defaults{};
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

void LockFlow::open_recovery(RecoveryFault fault, LockScreen return_to) noexcept {
    recovery_fault_ = fault;
    recovery_return_ = return_to;
    reset_settings_notice_ = ResetSettingsNotice::none;
    screen_ = LockScreen::recovery;
}

bool LockFlow::poll_wifi() noexcept {
    if (screen_ != LockScreen::wifi_inspector || !app_lifecycle_.foreground(AppId::network) || !wifi_ ||
        !wifi_->poll(system_.monotonic_ms ? system_.monotonic_ms() : 0)) return false;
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

void LockFlow::open_apps() noexcept {
    close_app(AppExit::returned);
    apps_.reset();
    apps_.configure(app_order_, app_favorites_);
    screen_ = LockScreen::apps;
}

bool LockFlow::launch_selected_app() noexcept {
    const auto id = apps_.selected();
    if (!app_lifecycle_.begin(id)) return false;
    apps_.open();
    utility_return_ = LockScreen::apps;
    switch (id) {
    case AppId::monitor:
        monitor_.open(monitor_source_);
        screen_ = LockScreen::monitor;
        break;
    case AppId::network:
        net_diagnostic_ = shell_.net_snapshot();
        net_help_ = false;
        screen_ = LockScreen::net_diag;
        break;
    case AppId::stopwatch:
        if (!app_clock()) {
            close_app(AppExit::launch_failed);
            open_recovery(RecoveryFault::stopwatch, LockScreen::apps);
            break;
        }
        screen_ = LockScreen::app_tool;
        break;
    default: screen_ = LockScreen::app_tool; break;
    }
    return true;
}

void LockFlow::close_app(AppExit reason) noexcept {
    const auto owner = app_lifecycle_.finish(reason);
    if (!owner) return;
    if (*owner == AppId::monitor) {
        monitor_.close();
        monitor_ = ResourceMonitor{};
    } else if (*owner == AppId::network) {
        if (wifi_ && wifi_->available()) wifi_->close();
        net_diagnostic_ = {};
        net_help_ = false;
    }
    apps_.clear_session();
}

bool LockFlow::poll_app() noexcept {
    if (screen_ != LockScreen::app_tool || !app_lifecycle_.foreground()) return false;
    if (app_lifecycle_.foreground(AppId::stopwatch) && !app_clock()) {
        close_app(AppExit::provider_failed);
        open_recovery(RecoveryFault::stopwatch, LockScreen::apps);
        return true;
    }
    return system_.monotonic_ms && apps_.poll(system_.monotonic_ms());
}

void LockFlow::power_off() noexcept {
    if (screen_ == LockScreen::settings || screen_ == LockScreen::system_info ||
        screen_ == LockScreen::keyboard_test || screen_ == LockScreen::terminal_settings ||
        screen_ == LockScreen::battery_settings ||
        screen_ == LockScreen::security_settings || screen_ == LockScreen::change_key)
        apply_settings(settings_at_entry_);
    reset_key_change();
    resume_after_unlock_ = refresh_files_after_unlock_ = false;
    last_terminal_dir_ = {'/'};
    last_test_key_.fill(0);
    test_key_count_ = 0;
    input_.clear();
    shell_.reset();
    files_.close();
    editor_.close();
    close_app(AppExit::powered_off);
    monitor_.close();
    apps_.reset();
    if (wifi_) wifi_->close();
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
    return monitor_.update(now_ms, sample);
}

bool LockFlow::press(LockKey key) noexcept {
    if (note_activity()) return true;
    if (screen_ == LockScreen::powered_off) return false;
    if (key == LockKey::quick_lock && screen_ != LockScreen::keyboard_test) {
        const bool enabled = in_settings() ? settings_at_entry_.quick_lock : quick_lock_;
        return screen_ != LockScreen::lock && enabled && lock_and_resume();
    }
    if (screen_ == LockScreen::apps) {
        switch (key) {
        case LockKey::left: return apps_.move(-1, 0);
        case LockKey::right: return apps_.move(1, 0);
        case LockKey::up: return apps_.move(0, -1);
        case LockKey::down: return apps_.move(0, 1);
        case LockKey::escape: screen_ = LockScreen::menu; return true;
        case LockKey::commands: {
            if (!settings_store_) return false;
            auto pending = settings_values();
            pending.app_favorites ^= app_bit(apps_.selected());
            if (!pending.valid() || !settings_store_->write(SettingsStore::encode(pending))) {
                apps_.favorite_save_failed(true);
                return true;
            }
            settings_on_disk_ = pending;
            settings_on_disk_known_ = true;
            settings_need_upgrade_ = false;
            settings_fault_ = RecoveryFault::none;
            app_favorites_ = pending.app_favorites;
            apps_.configure(app_order_, app_favorites_, true);
            return true;
        }
        case LockKey::enter: return launch_selected_app();
        default: return false;
        }
    }
    if (screen_ == LockScreen::app_tool) {
        if (key == LockKey::escape) {
            close_app(AppExit::returned);
            screen_ = LockScreen::apps;
            return true;
        }
        if (!app_lifecycle_.foreground()) return false;
        switch (key) {
        case LockKey::backspace: return apps_.erase();
        case LockKey::commands: return apps_.secondary();
        case LockKey::enter:
            if (app_lifecycle_.foreground(AppId::stopwatch) && !app_clock()) return poll_app();
            return apps_.activate(system_.monotonic_ms ? system_.monotonic_ms() : 0);
        default: return false;
        }
    }
    if (screen_ == LockScreen::viewer) {
        switch (key) {
        case LockKey::escape:
            if (!viewer_.cancel_input() && !viewer_.cancel_search()) {
                viewer_.close();
                screen_ = LockScreen::terminal;
            }
            return true;
        case LockKey::up: return viewer_.move(false);
        case LockKey::down: return viewer_.move(true);
        case LockKey::output_older: return viewer_.move(false, true);
        case LockKey::output_newer: return viewer_.move(true, true);
        case LockKey::left: return viewer_.pan(false);
        case LockKey::right: return viewer_.pan(true);
        case LockKey::line_home: return viewer_.home();
        case LockKey::editor_find: return viewer_.find();
        case LockKey::editor_next: return viewer_.next();
        case LockKey::backspace: return viewer_.erase();
        case LockKey::enter: return viewer_.finding() ? viewer_.next() : viewer_.move(true, true);
        default: return false;
        }
    }
    if (screen_ == LockScreen::wifi_inspector) {
        switch (key) {
        case LockKey::escape:
            if (!wifi_->escape()) screen_ = LockScreen::net_diag;
            return true;
        case LockKey::enter: return wifi_->activate();
        case LockKey::commands: return wifi_->secondary();
        case LockKey::left: return wifi_->move(-1, 0);
        case LockKey::right: return wifi_->move(1, 0);
        case LockKey::up: return wifi_->move(0, -1);
        case LockKey::down: return wifi_->move(0, 1);
        default: return false;
        }
    }
    if (screen_ == LockScreen::net_diag) {
        switch (key) {
        case LockKey::escape:
            if (utility_return_ == LockScreen::apps) close_app(AppExit::returned);
            screen_ = utility_return_;
            return true;
        case LockKey::enter:
            net_diagnostic_ = shell_.net_snapshot();
            net_help_ = false;
            return true;
        case LockKey::help: net_help_ = !net_help_; return true;
        case LockKey::commands:
            if (!wifi_from_red()) return false;
            wifi_->open(wifi_survey_);
            screen_ = LockScreen::wifi_inspector;
            return true;
        default: return false;
        }
    }
    if (screen_ == LockScreen::monitor) {
        switch (key) {
        case LockKey::escape:
            if (utility_return_ == LockScreen::apps) close_app(AppExit::returned);
            else monitor_.close();
            screen_ = utility_return_;
            return true;
        case LockKey::up:
        case LockKey::left: return monitor_.select(false);
        case LockKey::down:
        case LockKey::right:
        case LockKey::enter: return monitor_.select(true);
        default: return false;
        }
    }
    if (screen_ == LockScreen::editor) {
        switch (key) {
        case LockKey::left: return editor_.horizontal(false);
        case LockKey::right: return editor_.horizontal(true);
        case LockKey::up: return editor_.vertical(false);
        case LockKey::down: return editor_.vertical(true);
        case LockKey::enter: return editor_.enter();
        case LockKey::backspace: return editor_.erase();
        case LockKey::tab: return editor_.insert(u'\t');
        case LockKey::editor_delete: return editor_.erase(true);
        case LockKey::commands: return editor_.save();
        case LockKey::help: return editor_.dialog(TextEditor::Mode::help);
        case LockKey::line_home: return editor_.boundary(false);
        case LockKey::line_end: return editor_.boundary(true);
        case LockKey::output_older: return editor_.vertical(false, false, TextEditor::rows);
        case LockKey::output_newer: return editor_.vertical(true, false, TextEditor::rows);
        case LockKey::select_left: return editor_.horizontal(false, true);
        case LockKey::select_right: return editor_.horizontal(true, true);
        case LockKey::select_up: return editor_.vertical(false, true);
        case LockKey::select_down: return editor_.vertical(true, true);
        case LockKey::editor_mark: return editor_.select();
        case LockKey::editor_copy: return editor_.copy();
        case LockKey::editor_cut: return editor_.copy(true);
        case LockKey::editor_paste: return editor_.paste();
        case LockKey::editor_undo: return editor_.undo();
        case LockKey::editor_redo: return editor_.undo(true);
        case LockKey::editor_find: return editor_.dialog(TextEditor::Mode::find);
        case LockKey::editor_replace: return editor_.dialog(TextEditor::Mode::replace_find);
        case LockKey::clear:
        case LockKey::editor_next: return editor_.find_next();
        case LockKey::editor_go: return editor_.dialog(TextEditor::Mode::go_to);
        case LockKey::escape:
            if (editor_.request_exit()) {
                editor_.close();
                screen_ = LockScreen::terminal;
            }
            return true;
        default: return false;
        }
    }
    if (screen_ == LockScreen::files) {
        switch (key) {
        case LockKey::up: return files_.move(false);
        case LockKey::down: return files_.move(true);
        case LockKey::enter: return files_.enter();
        case LockKey::backspace: return files_.back();
        case LockKey::escape:
            files_.close();
            screen_ = file_return_;
            return true;
        default: return false;
        }
    }
    if (screen_ == LockScreen::lock) {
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
                    app_lifecycle_.resume();
                    if (refresh_files_after_unlock_) {
                        refresh_files_after_unlock_ = false;
                        files_.open();
                    }
                } else {
                    selection_ = 0;
                    if (settings_fault_ != RecoveryFault::none) {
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
            }
            return true;
        }
        return false;
    }
    if (screen_ == LockScreen::terminal) {
        if (shell_.ssh_active()) {
            if (key != LockKey::escape) return false;
            shell_.cancel_ssh();
            return true;
        }
        if (shell_.palette_active()) {
            switch (key) {
            case LockKey::escape:
            case LockKey::commands: return shell_.close_palette();
            case LockKey::backspace: return shell_.backspace();
            case LockKey::up: return shell_.move_palette(-1);
            case LockKey::down: return shell_.move_palette(1);
            case LockKey::output_older: return shell_.move_palette(-Shell::palette_rows);
            case LockKey::output_newer: return shell_.move_palette(Shell::palette_rows);
            case LockKey::enter: return shell_.accept_palette();
            default: return false;
            }
        }
        switch (key) {
        case LockKey::output_older: {
            const bool search = shell_.cancel_history_search();
            const bool dismissed = shell_.dismiss_suggestions() || search;
            return shell_.scroll_output(true, reading_font_) || dismissed;
        }
        case LockKey::output_newer: {
            const bool search = shell_.cancel_history_search();
            const bool dismissed = shell_.dismiss_suggestions() || search;
            return shell_.scroll_output(false, reading_font_) || dismissed;
        }
        case LockKey::output_latest: {
            const bool search = shell_.cancel_history_search();
            const bool dismissed = shell_.dismiss_suggestions() || search;
            return shell_.follow_output() || dismissed;
        }
        case LockKey::line_home: return shell_.move_boundary(false);
        case LockKey::line_end:
            if (shell_.viewing_output()) {
                shell_.cancel_history_search();
                shell_.dismiss_suggestions();
                return shell_.follow_output();
            }
            return shell_.move_boundary(true);
        case LockKey::word_left: return shell_.move_word(false);
        case LockKey::word_right: return shell_.move_word(true);
        case LockKey::erase_word_left: return shell_.erase_word(false);
        case LockKey::erase_word_right: return shell_.erase_word(true);
        case LockKey::history_search: return shell_.history_search();
        case LockKey::up: return shell_.move_suggestion(false) || shell_.recall(true);
        case LockKey::down: return shell_.move_suggestion(true) || shell_.recall(false);
        case LockKey::left: return shell_.move(false);
        case LockKey::right: return shell_.move(true);
        case LockKey::tab: return shell_.complete();
        case LockKey::backspace: return shell_.backspace();
        case LockKey::help: shell_.show(ShellOutput::help); return true;
        case LockKey::commands: return shell_.open_palette();
        case LockKey::clear: shell_.clear(); return true;
        case LockKey::enter: {
            const auto result = shell_.submit();
            if (result == Shell::Result::power_off) { power_off(); return true; }
            if (result == Shell::Result::lock) {
                last_terminal_dir_ = {'/'};
                shell_.reset();
                input_.clear();
                invalid_ = false;
                header_notices_.clear();
                screen_ = LockScreen::lock;
                return true;
            }
            if (result == Shell::Result::open_net_diag) {
                utility_return_ = LockScreen::terminal;
                net_diagnostic_ = shell_.net_snapshot();
                net_help_ = false;
                screen_ = LockScreen::net_diag;
                return true;
            }
            if (result == Shell::Result::open_monitor) {
                utility_return_ = LockScreen::terminal;
                monitor_.open(monitor_source_);
                screen_ = LockScreen::monitor;
                return true;
            }
            if (result == Shell::Result::open_viewer) {
                viewer_.open(shell_.view_path(), reading_font_);
                screen_ = LockScreen::viewer;
                return true;
            }
            if (result == Shell::Result::open_editor) {
                editor_.open(shell_.edit_path());
                screen_ = LockScreen::editor;
                return true;
            }
            if (result == Shell::Result::open_files) {
                file_return_ = LockScreen::terminal;
                files_.open();
                screen_ = LockScreen::files;
                return true;
            }
            if (result != Shell::Result::exit) return result == Shell::Result::redraw;
            break;
        }
        case LockKey::escape:
            if (shell_.searching()) {
                shell_.cancel_history_search();
                shell_.dismiss_suggestions();
                shell_.cancel_search();
                return true;
            }
            if (shell_.cancel_history_search() || shell_.dismiss_suggestions()) return true;
            if (shell_.follow_output()) return true;
            if (shell_.ping_pending()) {
                shell_.cancel_ping();
                return true;
            }
            if (shell_.utility_pending()) {
                shell_.cancel_utility();
                return true;
            }
            if (shell_.paging()) {
                shell_.cancel_page();
                return true;
            }
            if (shell_.confirming_poweroff()) {
                shell_.cancel_poweroff();
                return true;
            }
            if (shell_.confirming_remove()) {
                shell_.cancel_remove();
                return true;
            }
            break;
        default: return false;
        }
        if (terminal_start_ == TerminalStart::last)
            std::snprintf(last_terminal_dir_.data(), last_terminal_dir_.size(), "%s", shell_.cwd());
        shell_.reset();
        screen_ = LockScreen::menu;
        return true;
    }
    if (screen_ == LockScreen::change_key) {
        if (key == LockKey::escape) {
            reset_key_change();
            security_notice_ = SecurityNotice::none;
            screen_ = LockScreen::security_settings;
            return true;
        }
        if (key == LockKey::backspace) return key_change_input().backspace();
        if (key != LockKey::enter || key_change_input().value().empty()) return false;
        security_notice_ = SecurityNotice::none;
        if (key_change_stage_ == KeyChangeStage::current) {
            key_change_stage_ = KeyChangeStage::replacement;
        } else if (key_change_stage_ == KeyChangeStage::replacement) {
            if (strong_local_key(new_key_.value())) key_change_stage_ = KeyChangeStage::confirmation;
            else { new_key_.clear(); security_notice_ = SecurityNotice::weak; }
        } else if (new_key_.value() != repeated_key_.value()) {
            new_key_.clear();
            repeated_key_.clear();
            key_change_stage_ = KeyChangeStage::replacement;
            security_notice_ = SecurityNotice::mismatch;
        } else {
            const auto outcome = change_key_(change_context_, old_key_.value(), new_key_.value());
            reset_key_change();
            security_notice_ = outcome == CredentialChange::saved ? SecurityNotice::saved :
                               outcome == CredentialChange::denied ? SecurityNotice::denied : SecurityNotice::io;
            if (outcome == CredentialChange::saved) screen_ = LockScreen::security_settings;
        }
        return true;
    }
    if (screen_ == LockScreen::security_settings) {
        switch (key) {
        case LockKey::escape:
            security_notice_ = SecurityNotice::none;
            screen_ = LockScreen::settings;
            return true;
        case LockKey::up:
        case LockKey::down:
            security_selection_ = (security_selection_ + (key == LockKey::down ? 1 : 2)) % 3;
            return true;
        case LockKey::left:
        case LockKey::right:
            if (security_selection_ == 0) {
                auto_lock_ = static_cast<AutoLock>((static_cast<int>(auto_lock_) +
                            (key == LockKey::right ? 1 : 3)) % static_cast<int>(AutoLock::count));
            } else if (security_selection_ == 2) {
                quick_lock_ = !quick_lock_;
            } else return false;
            settings_saved_ = settings_failed_ = false;
            return true;
        case LockKey::commands: security_notice_ = SecurityNotice::none; return save_settings();
        case LockKey::enter:
            if (security_selection_ != 1 || !change_key_) return false;
            reset_key_change();
            security_notice_ = SecurityNotice::none;
            screen_ = LockScreen::change_key;
            return true;
        default: return false;
        }
    }
    if (screen_ == LockScreen::terminal_settings) {
        if (history_notice_ == HistoryNotice::confirm) {
            if (key == LockKey::escape) {
                history_notice_ = HistoryNotice::none;
                return true;
            }
            if (key != LockKey::enter) return false;
            history_notice_ = shell_.clear_saved_history() ? HistoryNotice::erased : HistoryNotice::error;
            return true;
        }
        switch (key) {
        case LockKey::escape:
            history_notice_ = HistoryNotice::none;
            screen_ = LockScreen::settings;
            return true;
        case LockKey::commands:
            history_notice_ = HistoryNotice::none;
            return save_settings();
        case LockKey::down:
        case LockKey::up:
            terminal_settings_selection_ = (terminal_settings_selection_ + (key == LockKey::down ? 1 : 3)) % 4;
            history_notice_ = HistoryNotice::none;
            return true;
        case LockKey::left:
        case LockKey::right:
            if (terminal_settings_selection_ == 0) {
                const int next = (static_cast<int>(terminal_start_) + (key == LockKey::right ? 1 : 2)) % 3;
                terminal_start_ = static_cast<TerminalStart>(next);
            } else if (terminal_settings_selection_ == 1 && shell_.has_history_store()) {
                const bool next = key == LockKey::right;
                if (keep_history_ == next) return false;
                keep_history_ = next;
            } else if (terminal_settings_selection_ == 2) {
                const auto next = key == LockKey::right ? ReadingFont::large : ReadingFont::compact;
                if (reading_font_ == next) return false;
                reading_font_ = next;
            } else return false;
            settings_saved_ = settings_failed_ = false;
            history_notice_ = HistoryNotice::none;
            return true;
        case LockKey::enter:
            if (terminal_settings_selection_ != 3 || !shell_.has_history_store()) return false;
            history_notice_ = HistoryNotice::confirm;
            return true;
        default: return false;
        }
    }
    if (screen_ == LockScreen::keyboard_test) {
        if (key == LockKey::escape) {
            last_test_key_.fill(0);
            test_key_count_ = 0;
            screen_ = LockScreen::settings;
            return true;
        }
        const char *label = "Atajo";
        switch (key) {
        case LockKey::up: label = "Arriba"; break;
        case LockKey::down: label = "Abajo"; break;
        case LockKey::left: label = "Izquierda"; break;
        case LockKey::right: label = "Derecha"; break;
        case LockKey::enter: label = "OK"; break;
        case LockKey::commands: label = "Fn+2 / F2"; break;
        case LockKey::help: label = "Fn+1 / F1"; break;
        case LockKey::clear: label = "Fn+3 / F3"; break;
        case LockKey::quick_lock: label = "Fn+9 / F9"; break;
        case LockKey::backspace: label = "Retroceso"; break;
        case LockKey::tab: label = "Tab"; break;
        default: break;
        }
        std::snprintf(last_test_key_.data(), last_test_key_.size(), "%s", label);
        if (test_key_count_ < 9999) ++test_key_count_;
        return true;
    }
    if (screen_ == LockScreen::recovery) {
        if (reset_settings_notice_ == ResetSettingsNotice::confirm)
            return handle_reset_confirmation(key);
        if (key == LockKey::commands && recovery_can_reset()) {
            reset_settings_notice_ = ResetSettingsNotice::confirm;
            return true;
        }
        if (key == LockKey::enter) {
            utility_return_ = LockScreen::recovery;
            monitor_.open(monitor_source_);
            screen_ = LockScreen::monitor;
            return true;
        }
        if (key != LockKey::escape) return false;
        screen_ = recovery_return_;
        if (screen_ == LockScreen::net_diag) {
            utility_return_ = LockScreen::apps;
            app_lifecycle_.leave_recovery();
        }
        recovery_fault_ = RecoveryFault::none;
        reset_settings_notice_ = ResetSettingsNotice::none;
        return true;
    }
    if (screen_ == LockScreen::system_info) {
        if (reset_settings_notice_ == ResetSettingsNotice::confirm)
            return handle_reset_confirmation(key);
        if (key == LockKey::commands) {
            reset_settings_notice_ = ResetSettingsNotice::confirm;
            return true;
        }
        if (key == LockKey::enter) {
            utility_return_ = LockScreen::system_info;
            monitor_.open(monitor_source_);
            screen_ = LockScreen::monitor;
            return true;
        }
        if (key != LockKey::escape) return false;
        screen_ = LockScreen::settings;
        return true;
    }
    if (screen_ == LockScreen::battery_settings) {
        if (key == LockKey::escape) {
            battery_saver_ = settings_at_entry_.battery_saver;
            settings_failed_ = false;
            screen_ = LockScreen::settings;
            return true;
        }
        if (key == LockKey::commands) return save_settings();
        if (key == LockKey::left || key == LockKey::right || key == LockKey::enter) {
            constexpr int count = static_cast<int>(BatterySaver::count);
            const int direction = key == LockKey::left ? -1 : 1;
            battery_saver_ = static_cast<BatterySaver>((static_cast<int>(battery_saver_) + direction + count) % count);
            settings_saved_ = settings_failed_ = false;
            return true;
        }
        return false;
    }

    if (screen_ == LockScreen::settings) {
        const auto row = static_cast<SettingsRow>(settings_selection_);
        switch (key) {
        case LockKey::escape:
            apply_settings(settings_at_entry_);
            screen_ = LockScreen::menu;
            return true;
        case LockKey::up:
        case LockKey::down:
            settings_selection_ = (settings_selection_ + (key == LockKey::down ? 1 : settings_row_count - 1)) % settings_row_count;
            return true;
        case LockKey::left:
        case LockKey::right: {
            const int direction = key == LockKey::right ? 1 : -1;
            if (row == SettingsRow::brightness) {
                const int next = std::clamp(system_.brightness + direction * 10, 10, 100);
                if (next == system_.brightness) return false;
                system_.brightness = next;
                settings_saved_ = settings_failed_ = false;
                return true;
            }
            if (row == SettingsRow::accent) {
                accent_index_ = (accent_index_ + direction + system_accent_count) % system_accent_count;
                settings_saved_ = settings_failed_ = false;
                return true;
            }
            if (row == SettingsRow::timeout) {
                const int next = (static_cast<int>(display_timeout_) + direction + display_timeout_count)
                                 % display_timeout_count;
                display_timeout_ = static_cast<DisplayTimeout>(next);
            } else if (row == SettingsRow::dim) {
                if (display_timeout_ == DisplayTimeout::never || dim_before_off_ == (direction > 0)) return false;
                dim_before_off_ = direction > 0;
            } else if (row == SettingsRow::repeat) {
                key_repeat_mode_ = static_cast<KeyRepeatMode>(
                    (static_cast<int>(key_repeat_mode_) + direction + key_repeat_count) % key_repeat_count);
            } else if (row == SettingsRow::unlock_destination) {
                constexpr int count = static_cast<int>(UnlockDestination::count);
                unlock_destination_ = static_cast<UnlockDestination>(
                    (static_cast<int>(unlock_destination_) + direction + count) % count);
            } else if (row == SettingsRow::app_order) {
                constexpr int count = static_cast<int>(AppOrder::count);
                app_order_ = static_cast<AppOrder>((static_cast<int>(app_order_) + direction + count) % count);
            } else return false;
            settings_saved_ = settings_failed_ = false;
            return true;
        }
        case LockKey::commands: return save_settings();
        case LockKey::enter:
            if (row == SettingsRow::battery) {
                screen_ = LockScreen::battery_settings;
                return true;
            }
            if (row == SettingsRow::security) {
                security_selection_ = 0;
                security_notice_ = SecurityNotice::none;
                screen_ = LockScreen::security_settings;
                return true;
            }
            if (row == SettingsRow::terminal) {
                terminal_settings_selection_ = 0;
                screen_ = LockScreen::terminal_settings;
                return true;
            }
            if (row == SettingsRow::keyboard_test) {
                test_key_count_ = 0;
                last_test_key_.fill(0);
                screen_ = LockScreen::keyboard_test;
                return true;
            }
            if (row == SettingsRow::information) {
                reset_settings_notice_ = ResetSettingsNotice::none;
                screen_ = LockScreen::system_info;
                return true;
            }
            if (row == SettingsRow::restore) {
                // The old appearance shortcut is a preview, not a system reset.
                auto values = settings_values();
                const SettingsValues defaults{};
                if (values.brightness == defaults.brightness && values.accent == defaults.accent) return false;
                values.brightness = defaults.brightness;
                values.accent = defaults.accent;
                apply_settings(values);
                settings_saved_ = settings_failed_ = false;
                return true;
            }
            return false;
        default: return false;
        }
    }
    if (screen_ == LockScreen::unavailable) {
        if (key != LockKey::escape) {
            return false;
        }
        screen_ = LockScreen::menu;
        return true;
    }
    const int previous = selection_;
    switch (key) {
    case LockKey::escape:
        last_terminal_dir_ = {'/'};
        header_notices_.clear();
        screen_ = LockScreen::lock;
        return true;
    case LockKey::enter:
        if (selection_ == 1) {
            file_return_ = LockScreen::menu;
            files_.open();
            screen_ = LockScreen::files;
        } else if (selection_ == 2) {
            open_apps();
        } else if (selection_ == 3) {
            settings_selection_ = 0;
            settings_at_entry_ = settings_values();
            settings_saved_ = settings_failed_ = false;
            screen_ = LockScreen::settings;
        } else if (selection_ == 0) {
            open_terminal();
        } else {
            screen_ = LockScreen::unavailable;
        }
        return true;
    case LockKey::left:
    case LockKey::right:
        break;
    case LockKey::up:
        selection_ = (selection_ + 7) % 8;
        break;
    case LockKey::down:
        selection_ = (selection_ + 1) % 8;
        break;
    case LockKey::backspace:
    case LockKey::help:
    case LockKey::commands:
    case LockKey::clear:
    case LockKey::tab:
    case LockKey::output_older:
    case LockKey::output_newer:
    case LockKey::output_latest:
    case LockKey::line_home:
    case LockKey::line_end:
    case LockKey::word_left:
    case LockKey::word_right:
    case LockKey::erase_word_left:
    case LockKey::erase_word_right:
    case LockKey::history_search:
    case LockKey::select_left:
    case LockKey::select_right:
    case LockKey::select_up:
    case LockKey::select_down:
    case LockKey::editor_mark:
    case LockKey::editor_copy:
    case LockKey::editor_cut:
    case LockKey::editor_paste:
    case LockKey::editor_undo:
    case LockKey::editor_redo:
    case LockKey::editor_find:
    case LockKey::editor_replace:
    case LockKey::editor_next:
    case LockKey::editor_go:
    case LockKey::editor_delete:
    case LockKey::quick_lock:
        break;
    }
    return previous != selection_;
}

} // namespace basalt
