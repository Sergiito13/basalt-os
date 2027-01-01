#include "basalt/lock_flow.hpp"

#include <algorithm>
#include <cstdio>

namespace basalt {

bool LockFlow::open_quick_settings() noexcept {
    if (!can_global_search()) return false;
    if (audio_control()) audio_control()->begin_panel();
    settings_selection_ = 0;
    settings_at_entry_ = settings_values();
    settings_saved_ = settings_failed_ = false;
    screen_ = LockScreen::quick_settings;
    return true;
}

bool LockFlow::press_quick_settings(LockKey key) noexcept {
    switch (key) {
    case LockKey::escape:
        apply_settings(settings_at_entry_);
        screen_ = LockScreen::menu;
        return true;
    case LockKey::up: case LockKey::down:
        settings_selection_ = (settings_selection_ + (key == LockKey::up ? 2 : 1)) % 3;
        return true;
    case LockKey::commands: return save_settings();
    case LockKey::left: case LockKey::right:
        if (settings_selection_ == 0) return adjust_setting(SettingsRow::brightness, key == LockKey::right ? 1 : -1);
        if (settings_selection_ == 1) return press_battery_settings(key);
        return audio_control() && audio_control()->adjust(key == LockKey::right ? 1 : -1);
    case LockKey::enter:
        if (settings_selection_ == 2 && audio_control() && audio_control()->test()) {
            system_.hardware.set(HardwareCapability::audio, audio_control()->status() == AudioStatus::failed ?
                CapabilityState::failed : (system_.simulated ? CapabilityState::simulated : CapabilityState::pending));
            return true;
        }
        return settings_selection_ == 1 && press_battery_settings(key);
    default: return false;
    }
}

bool LockFlow::press_settings(LockKey key) noexcept {
    const auto row = static_cast<SettingsRow>(settings_selection_);
    switch (key) {
    case LockKey::escape:
        apply_settings(settings_at_entry_);
        screen_ = LockScreen::menu;
        return true;
    case LockKey::up:
    case LockKey::down:
        settings_selection_ =
            (settings_selection_ + (key == LockKey::down ? 1 : settings_row_count - 1)) %
            settings_row_count;
        return true;
    case LockKey::left:
    case LockKey::right:
        return adjust_setting(row, key == LockKey::right ? 1 : -1);
    case LockKey::commands:
        return save_settings();
    case LockKey::enter:
        return activate_setting(row);
    default:
        return false;
    }
}

bool LockFlow::adjust_setting(SettingsRow row, int direction) noexcept {
    if (row == SettingsRow::brightness) {
        const int next = std::clamp(system_.brightness + direction * 10, 10, 100);
        if (next == system_.brightness)
            return false;
        system_.brightness = next;
    } else if (row == SettingsRow::accent) {
        accent_index_ = (accent_index_ + direction + system_accent_count) % system_accent_count;
    } else if (row == SettingsRow::timeout) {
        const int next = (static_cast<int>(display_timeout_) + direction + display_timeout_count) %
                         display_timeout_count;
        display_timeout_ = static_cast<DisplayTimeout>(next);
    } else if (row == SettingsRow::dim) {
        if (display_timeout_ == DisplayTimeout::never || dim_before_off_ == (direction > 0))
            return false;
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
        app_order_ =
            static_cast<AppOrder>((static_cast<int>(app_order_) + direction + count) % count);
    } else
        return false;
    settings_saved_ = settings_failed_ = false;
    return true;
}

bool LockFlow::activate_setting(SettingsRow row) noexcept {
    if (row == SettingsRow::battery) {
        if (standby_available()) settings_selection_ = 0;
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
        if (values.brightness == defaults.brightness && values.accent == defaults.accent)
            return false;
        values.brightness = defaults.brightness;
        values.accent = defaults.accent;
        apply_settings(values);
        settings_saved_ = settings_failed_ = false;
        return true;
    }
    return false;
}

bool LockFlow::press_battery_settings(LockKey key) noexcept {
    const bool standby_panel = screen_ == LockScreen::battery_settings && standby_available();
    if (standby_panel && (key == LockKey::up || key == LockKey::down)) {
        settings_selection_ = (settings_selection_ + (key == LockKey::up ? 2 : 1)) % 3;
        return true;
    }
    if (key == LockKey::clear || (standby_panel && settings_selection_ == 2 && key == LockKey::enter)) {
        const auto status = settings_status();
        if (screen_ != LockScreen::battery_settings || !standby_available() ||
            status == SettingsStatus::dirty || status == SettingsStatus::failed) return false;
        lock_and_resume();
        auxiliary_->standby->standby(system_.monotonic_ms());
        return true;
    }
    if (key == LockKey::escape) {
        battery_saver_ = settings_at_entry_.battery_saver;
        if (standby_panel) display_timeout_ = settings_at_entry_.display_timeout;
        settings_failed_ = false;
        settings_selection_ = static_cast<int>(SettingsRow::battery);
        screen_ = LockScreen::settings;
        return true;
    }
    if (key == LockKey::commands)
        return save_settings();
    if (key == LockKey::left || key == LockKey::right || key == LockKey::enter) {
        if (standby_panel && settings_selection_ == 2) return false;
        if (standby_panel && settings_selection_ == 1)
            return adjust_setting(SettingsRow::timeout, key == LockKey::left ? -1 : 1);
        constexpr int count = static_cast<int>(BatterySaver::count);
        const int direction = key == LockKey::left ? -1 : 1;
        battery_saver_ = static_cast<BatterySaver>(
            (static_cast<int>(battery_saver_) + direction + count) % count);
        settings_saved_ = settings_failed_ = false;
        return true;
    }
    return false;
}

bool LockFlow::press_terminal_settings(LockKey key) noexcept {
    if (history_notice_ == HistoryNotice::confirm) {
        if (key == LockKey::escape) {
            history_notice_ = HistoryNotice::none;
            return true;
        }
        if (key != LockKey::enter)
            return false;
        history_notice_ =
            shell_.clear_saved_history() ? HistoryNotice::erased : HistoryNotice::error;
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
        terminal_settings_selection_ =
            (terminal_settings_selection_ + (key == LockKey::down ? 1 : 3)) % 4;
        history_notice_ = HistoryNotice::none;
        return true;
    case LockKey::left:
    case LockKey::right:
        if (terminal_settings_selection_ == 0) {
            const int next =
                (static_cast<int>(terminal_start_) + (key == LockKey::right ? 1 : 2)) % 3;
            terminal_start_ = static_cast<TerminalStart>(next);
        } else if (terminal_settings_selection_ == 1 && shell_.has_history_store()) {
            const bool next = key == LockKey::right;
            if (keep_history_ == next)
                return false;
            keep_history_ = next;
        } else if (terminal_settings_selection_ == 2) {
            const auto next = key == LockKey::right ? ReadingFont::large : ReadingFont::compact;
            if (reading_font_ == next)
                return false;
            reading_font_ = next;
        } else
            return false;
        settings_saved_ = settings_failed_ = false;
        history_notice_ = HistoryNotice::none;
        return true;
    case LockKey::enter:
        if (terminal_settings_selection_ != 3 || !shell_.has_history_store())
            return false;
        history_notice_ = HistoryNotice::confirm;
        return true;
    default:
        return false;
    }
}

bool LockFlow::press_keyboard_test(LockKey key) noexcept {
    if (key == LockKey::escape) {
        last_test_key_.fill(0);
        test_key_count_ = 0;
        screen_ = LockScreen::settings;
        return true;
    }
    const char *label = "Atajo";
    switch (key) {
    case LockKey::up:
        label = "Arriba";
        break;
    case LockKey::down:
        label = "Abajo";
        break;
    case LockKey::left:
        label = "Izquierda";
        break;
    case LockKey::right:
        label = "Derecha";
        break;
    case LockKey::enter:
        label = "OK";
        break;
    case LockKey::commands:
        label = "Fn+2 / F2";
        break;
    case LockKey::help:
        label = "Fn+1 / F1";
        break;
    case LockKey::clear:
        label = "Fn+3 / F3";
        break;
    case LockKey::sessions:
        label = "Fn+8 / F8";
        break;
    case LockKey::quick_lock:
        label = "Fn+9 / F9";
        break;
    case LockKey::backspace:
        label = "Retroceso";
        break;
    case LockKey::tab:
        label = "Tab";
        break;
    default:
        break;
    }
    std::snprintf(last_test_key_.data(), last_test_key_.size(), "%s", label);
    if (test_key_count_ < 9999)
        ++test_key_count_;
    return true;
}

bool LockFlow::press_system_info(LockKey key) noexcept {
    if (key == LockKey::help && safe_boot_) {
        open_recovery(RecoveryFault::boot_interrupted, LockScreen::menu);
        return true;
    }
    if (reset_settings_notice_ == ResetSettingsNotice::confirm)
        return handle_reset_confirmation(key);
    if (key == LockKey::commands) {
        reset_settings_notice_ = safe_boot_ ? ResetSettingsNotice::failed : ResetSettingsNotice::confirm;
        return true;
    }
    if (key == LockKey::enter) {
        utility_return_ = LockScreen::system_info;
        monitor_.open(monitor_source_, system_.event_log);
        screen_ = LockScreen::monitor;
        return true;
    }
    if (key != LockKey::escape)
        return false;
    screen_ = LockScreen::settings;
    return true;
}

bool LockFlow::press_security_settings(LockKey key) noexcept {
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
            auto_lock_ = static_cast<AutoLock>(
                (static_cast<int>(auto_lock_) + (key == LockKey::right ? 1 : 3)) %
                static_cast<int>(AutoLock::count));
        } else if (security_selection_ == 2) {
            quick_lock_ = !quick_lock_;
        } else
            return false;
        settings_saved_ = settings_failed_ = false;
        return true;
    case LockKey::commands:
        security_notice_ = SecurityNotice::none;
        return save_settings();
    case LockKey::enter:
        if (security_selection_ != 1 || !change_key_)
            return false;
        reset_key_change();
        security_notice_ = SecurityNotice::none;
        screen_ = LockScreen::change_key;
        return true;
    default:
        return false;
    }
}

bool LockFlow::press_change_key(LockKey key) noexcept {
    if (key == LockKey::escape) {
        reset_key_change();
        security_notice_ = SecurityNotice::none;
        screen_ = LockScreen::security_settings;
        return true;
    }
    if (key == LockKey::backspace)
        return key_change_input().backspace();
    if (key != LockKey::enter || key_change_input().value().empty())
        return false;
    security_notice_ = SecurityNotice::none;
    if (key_change_stage_ == KeyChangeStage::current) {
        key_change_stage_ = KeyChangeStage::replacement;
    } else if (key_change_stage_ == KeyChangeStage::replacement) {
        if (strong_local_key(new_key_.value()))
            key_change_stage_ = KeyChangeStage::confirmation;
        else {
            new_key_.clear();
            security_notice_ = SecurityNotice::weak;
        }
    } else if (new_key_.value() != repeated_key_.value()) {
        new_key_.clear();
        repeated_key_.clear();
        key_change_stage_ = KeyChangeStage::replacement;
        security_notice_ = SecurityNotice::mismatch;
    } else {
        const auto outcome = change_key_(change_context_, old_key_.value(), new_key_.value());
        reset_key_change();
        security_notice_ = outcome == CredentialChange::saved    ? SecurityNotice::saved
                           : outcome == CredentialChange::denied ? SecurityNotice::denied
                                                                 : SecurityNotice::io;
        if (outcome == CredentialChange::saved)
            screen_ = LockScreen::security_settings;
    }
    return true;
}

} // namespace basalt
