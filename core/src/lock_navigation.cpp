#include "basalt/lock_flow.hpp"

namespace basalt {

bool LockFlow::press_menu(LockKey key) noexcept {
    const int previous = selection_;
    switch (key) {
    case LockKey::help: return open_notifications();
    case LockKey::commands: return open_quick_settings();
    case LockKey::tab:
        if (!can_global_search()) return false;
        global_search_.open(wifi_ != nullptr); screen_ = LockScreen::global_search; return true;
    case LockKey::escape:
        if (dock_.occupied()) return lock_and_resume();
        last_terminal_dir_ = {'/'};
        header_notices_.clear();
        notifications_.reset();
        storage_.revoke_write();
        screen_ = LockScreen::lock;
        return true;
    case LockKey::enter:
        if (selection_ == 1) {
            if (resume_workspace()) return true;
            if (!system_.document_admission().allowed) return true;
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
    case LockKey::up:
        selection_ = (selection_ + 7) % 8;
        break;
    case LockKey::down:
        selection_ = (selection_ + 1) % 8;
        break;
    default:
        return false;
    }
    return previous != selection_;
}

bool LockFlow::open_notifications() noexcept {
    if (!can_notifications()) return false;
    if (!notifications_.active()) notifications_.begin(system_.monotonic_ms ? journal_ : nullptr);
    notifications_.reopen();
    screen_ = LockScreen::notifications;
    return true;
}

bool LockFlow::press_notifications(LockKey key) noexcept {
    const bool updated = notifications_.sync();
    switch (key) {
    case LockKey::up: return notifications_.move(-1) || updated;
    case LockKey::down: return notifications_.move(1) || updated;
    case LockKey::enter: return notifications_.enter() || updated;
    case LockKey::commands: return (notifications_.details() ? notifications_.discard() : notifications_.request_clear()) || updated;
    case LockKey::backspace: return notifications_.discard() || updated;
    case LockKey::escape:
        if (notifications_.back()) return true;
        screen_ = LockScreen::menu; return true;
    default: return updated;
    }
}

bool LockFlow::press_global_search(LockKey key) noexcept {
    auto &search = global_search_;
    switch (key) {
    case LockKey::escape:
        if (search.details()) { search.details(false); return true; }
        search.clear(); screen_ = LockScreen::menu; return true;
    case LockKey::backspace: return search.erase();
    case LockKey::up: return search.move(-1);
    case LockKey::down: return search.move(1);
    case LockKey::enter: {
        if (!search.count() || search.details()) return false;
        const auto hit = search.hit(search.selection());
        if (hit.kind == SearchKind::command) { search.details(true); return true; }
        if (dock_.occupied()) return false; // Never replace a parked session.
        search.clear(); screen_ = LockScreen::menu;
        if (hit.kind == SearchKind::notifications) return open_notifications();
        if (hit.kind == SearchKind::quick_settings) return open_quick_settings();
        if (hit.kind == SearchKind::launcher) {
            selection_ = hit.target; return press_menu(LockKey::enter);
        }
        if (hit.kind == SearchKind::setting) {
            selection_ = 3; press_menu(LockKey::enter);
            settings_selection_ = hit.target;
            return true; // Selecting a setting never changes its value.
        }
        selection_ = 2; open_apps();
        for (int i=0;i<Apps::count;++i) {
            if (apps_.at(i).id != static_cast<AppId>(hit.target)) continue;
            const int dx=i%Apps::columns, dy=i/Apps::columns;
            for(int j=0;j<dy;++j) apps_.move(0,1);
            if(dx) apps_.move(1,0);
            const bool launched = launch_selected_app();
            if (hit.kind == SearchKind::wifi && screen_ == LockScreen::net_diag)
                return press_net_diag(LockKey::commands) || launched;
            return launched;
        }
        return true;
    }
    default: return false;
    }
}

void LockFlow::open_apps() noexcept {
    if (resume_apps()) return;
    close_app(AppExit::returned);
    apps_.reset();
    apps_.configure(app_order_, app_favorites_);
    screen_ = LockScreen::apps;
}

bool LockFlow::launch_selected_app() noexcept {
    const auto id = apps_.selected();
    if (!app_lifecycle_.begin(id))
        return false;
    if (!selected_app_requirement().allowed) {
        close_app(AppExit::launch_failed);
        if (id == AppId::stopwatch) open_recovery(RecoveryFault::stopwatch, LockScreen::apps);
        return true;
    }
    apps_.open();
    utility_return_ = LockScreen::apps;
    switch (id) {
    case AppId::monitor:
        monitor_.open(monitor_source_, system_.event_log);
        screen_ = LockScreen::monitor;
        break;
    case AppId::network:
        net_diagnostic_ = shell_.net_snapshot();
        net_help_ = false;
        screen_ = LockScreen::net_diag;
        break;
    default:
        screen_ = LockScreen::app_tool;
        break;
    }
    return true;
}

void LockFlow::close_app(AppExit reason) noexcept {
    const auto owner = app_lifecycle_.finish(reason);
    if (!owner)
        return;
    if (*owner == AppId::monitor) {
        if (sensor_control()) sensor_control()->close();
        monitor_.close();
        monitor_ = ResourceMonitor{};
    } else if (*owner == AppId::network) {
        if (wifi_ && wifi_->available())
            wifi_->close();
        if (ble_control()) ble_control()->close();
        net_diagnostic_ = {};
        net_help_ = false;
    }
    apps_.clear_session();
    if (*owner != AppId::monitor && *owner != AppId::network)
        record_app_event(reason == AppExit::launch_failed || reason == AppExit::provider_failed
            ? EventCode::app_failed : EventCode::app_finished);
}

void LockFlow::record_app_event(EventCode code) noexcept {
    if (journal_ && system_.monotonic_ms) journal_->record(code, system_.monotonic_ms());
}

bool LockFlow::observe_app_step(std::uint64_t before) noexcept {
    if (!system_.monotonic_ms || !app_lifecycle_.observe_step(before, system_.monotonic_ms())) return false;
    record_app_event(EventCode::app_step_overrun);
    return true;
}

bool LockFlow::poll_app() noexcept {
    if (screen_ != LockScreen::app_tool || !app_lifecycle_.foreground())
        return false;
    if (app_lifecycle_.foreground(AppId::stopwatch) && !app_clock()) {
        close_app(AppExit::provider_failed);
        open_recovery(RecoveryFault::stopwatch, LockScreen::apps);
        return true;
    }
    if (!system_.monotonic_ms || !apps_.running()) return false;
    const auto before = system_.monotonic_ms();
    const bool changed = apps_.poll(before);
    observe_app_step(before);
    return changed;
}

bool LockFlow::press_apps(LockKey key) noexcept {
    switch (key) {
    case LockKey::left:
        return apps_.move(-1, 0);
    case LockKey::right:
        return apps_.move(1, 0);
    case LockKey::up:
        return apps_.move(0, -1);
    case LockKey::down:
        return apps_.move(0, 1);
    case LockKey::escape:
        screen_ = LockScreen::menu;
        return true;
    case LockKey::commands: {
        if (!settings_store_)
            return false;
        if (safe_boot_ || settings_fault_ == RecoveryFault::settings_recovered) {
            apps_.favorite_save_failed(true);
            return true;
        }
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
    case LockKey::enter:
        return launch_selected_app();
    default:
        return false;
    }
}

bool LockFlow::press_app_tool(LockKey key) noexcept {
    if (key == LockKey::escape) {
        if (app_lifecycle_.request_cancel()) record_app_event(EventCode::app_cancel_requested);
        close_app(AppExit::returned);
        screen_ = LockScreen::apps;
        return true;
    }
    if (!app_lifecycle_.foreground())
        return false;
    switch (key) {
    case LockKey::backspace:
        return apps_.erase();
    case LockKey::commands:
        return apps_.secondary();
    case LockKey::enter:
        if (app_lifecycle_.foreground(AppId::stopwatch) && !app_clock())
            return poll_app();
        {
            const auto before = system_.monotonic_ms ? system_.monotonic_ms() : 0;
            const bool changed = apps_.activate(before);
            return observe_app_step(before) || changed;
        }
    default:
        return false;
    }
}

bool LockFlow::storage_control_allowed() const noexcept {
    return !safe_boot_ && settings_fault_ == RecoveryFault::none && recovery_fault_ == RecoveryFault::none &&
        dock_.workspace == WorkspaceSession::none && terminal_can_park();
}

bool LockFlow::press_storage(LockKey key) noexcept {
    if (key == LockKey::escape) {
        storage_.close();
        return true;
    }
    if (!storage_control_allowed()) return false;
    if (key == LockKey::clear) return storage_.toggle_write();
    if (key == LockKey::up || key == LockKey::left || key == LockKey::down || key == LockKey::right)
        return storage_.select_scope(key == LockKey::down || key == LockKey::right);
    if (key != LockKey::enter) return false;
    const bool mounted = files_.available();
    const bool changed = storage_.activate();
    if (mounted != files_.available()) storage_changed(files_.available());
    return changed;
}

bool LockFlow::press_monitor(LockKey key) noexcept {
    if (storage_.active()) return press_storage(key);
    if (monitor_.report_open()) {
        switch (key) {
        case LockKey::escape: storage_.reset_report_export(); return monitor_.close_report();
        case LockKey::commands: {
            if (!storage_control_allowed()) return false;
            if (!storage_.write_armed(Card::WriteScope::report)) { storage_.revoke_write(); return false; }
            std::array<char, ResourceMonitor::report_capacity> report{};
            if (!monitor_.copy_report(report.data(), report.size(), &system_.hardware)) { storage_.revoke_write(); return false; }
            return storage_.export_report(report.data());
        }
        case LockKey::up: case LockKey::left: return monitor_.select_report(false);
        case LockKey::down: case LockKey::right: case LockKey::enter: return monitor_.select_report(true);
        default: return false;
        }
    }
    if (monitor_.capabilities_open()) return key == LockKey::escape && monitor_.close_capabilities();
    if (monitor_.hardware_step() != HardwareStep::off) {
        switch (key) {
        case LockKey::escape: return monitor_.cancel_hardware();
        case LockKey::enter: return monitor_.confirm_hardware(ManualResult::passed);
        case LockKey::help: return monitor_.confirm_hardware(ManualResult::unavailable);
        case LockKey::commands: return monitor_.confirm_hardware(ManualResult::failed);
        case LockKey::up: return monitor_.hardware_key(1);
        case LockKey::down: return monitor_.hardware_key(2);
        case LockKey::left: return monitor_.hardware_key(4);
        case LockKey::right: return monitor_.hardware_key(8);
        default: return false;
        }
    }
    switch (key) {
    case LockKey::clear: case LockKey::tab:
        if (monitor_.page()!=3 || !sensors_available()) return false;
        sensor_control()->open(); screen_=LockScreen::sensor_manager; return true;
    case LockKey::commands:
        if (monitor_.page() == 3) return monitor_.open_capabilities();
        return monitor_.page() == 1 && !safe_boot_ && settings_fault_ == RecoveryFault::none &&
            recovery_fault_ == RecoveryFault::none && storage_.open(system_.simulated, storage_control_allowed());
    case LockKey::help:
        if (monitor_.page() == 0) {
            storage_.reset_report_export();
            return monitor_.open_report(system_.simulated);
        }
        return !safe_boot_ && settings_fault_ == RecoveryFault::none && recovery_fault_ == RecoveryFault::none &&
               monitor_.start_hardware();
    case LockKey::escape:
        if (utility_return_ == LockScreen::apps)
            close_app(AppExit::returned);
        else
            monitor_.close();
        screen_ = utility_return_;
        return true;
    case LockKey::up:
    case LockKey::left:
        return monitor_.select(false);
    case LockKey::down:
    case LockKey::right:
    case LockKey::enter:
        return monitor_.select(true);
    default:
        return false;
    }
}

bool LockFlow::press_sensors(LockKey key) noexcept {
    if (!sensor_control()) return false;
    if (key==LockKey::escape) {
        sensor_control()->close(); screen_=LockScreen::monitor; return true;
    }
    return key==LockKey::enter && sensors_available() && sensor_control()->toggle(system_.monotonic_ms());
}

bool LockFlow::press_net_diag(LockKey key) noexcept {
    switch (key) {
    case LockKey::escape:
        if (utility_return_ == LockScreen::apps)
            close_app(AppExit::returned);
        screen_ = utility_return_;
        return true;
    case LockKey::enter:
        net_diagnostic_ = shell_.net_snapshot();
        net_help_ = false;
        return true;
    case LockKey::help:
        net_help_ = !net_help_;
        return true;
    case LockKey::clear:
        if (!ble_from_red()) return false;
        ble_control()->open();
        screen_ = LockScreen::ble_inspector;
        return true;
    case LockKey::commands:
        if (!wifi_from_red())
            return false;
        wifi_->open_configured();
        screen_ = LockScreen::wifi_inspector;
        return true;
    default:
        return false;
    }
}

bool LockFlow::press_ble_inspector(LockKey key) noexcept {
    if (!ble_from_red()) return false;
    switch (key) {
    case LockKey::escape:
        if (!ble_control()->escape()) screen_ = LockScreen::net_diag;
        return true;
    case LockKey::enter: return ble_control()->start(system_.monotonic_ms());
    case LockKey::help: return ble_control()->detail();
    case LockKey::up:
    case LockKey::left: return ble_control()->move(-1);
    case LockKey::down:
    case LockKey::right: return ble_control()->move(1);
    default: return false;
    }
}

bool LockFlow::press_wifi_inspector(LockKey key) noexcept {
    switch (key) {
    case LockKey::escape:
        if (!wifi_->escape())
            screen_ = LockScreen::net_diag;
        return true;
    case LockKey::enter:
        return wifi_->activate(system_.monotonic_ms ? system_.monotonic_ms() : 0);
    case LockKey::help:
    case LockKey::tab:
        return system_.monotonic_ms && wifi_->open_connection();
    case LockKey::clear:
        return system_.monotonic_ms && wifi_->open_manual_connection();
    case LockKey::backspace:
        return wifi_->erase_password();
    case LockKey::commands:
        return wifi_->secondary();
    case LockKey::left:
        return wifi_->move(-1, 0);
    case LockKey::right:
        return wifi_->move(1, 0);
    case LockKey::up:
        return wifi_->move(0, -1);
    case LockKey::down:
        return wifi_->move(0, 1);
    default:
        return false;
    }
}

bool LockFlow::press_recovery(LockKey key) noexcept {
    if (key == LockKey::help && recovery_fault_ == RecoveryFault::boot_interrupted)
        return restore_boot_preferences();
    if (reset_settings_notice_ == ResetSettingsNotice::confirm)
        return handle_reset_confirmation(key);
    if (key == LockKey::commands && recovery_can_reset()) {
        reset_settings_notice_ = ResetSettingsNotice::confirm;
        return true;
    }
    if (key == LockKey::enter) {
        utility_return_ = LockScreen::recovery;
        monitor_.open(monitor_source_, system_.event_log);
        screen_ = LockScreen::monitor;
        return true;
    }
    if (key != LockKey::escape)
        return false;
    screen_ = recovery_return_;
    if (screen_ == LockScreen::net_diag) {
        utility_return_ = LockScreen::apps;
        app_lifecycle_.leave_recovery();
    }
    recovery_fault_ = RecoveryFault::none;
    reset_settings_notice_ = ResetSettingsNotice::none;
    return true;
}

} // namespace basalt
