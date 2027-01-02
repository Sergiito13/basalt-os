#include "basalt/lock_flow.hpp"

namespace basalt {

SessionView LockFlow::session_view() const noexcept {
    SessionView view{};
    if (screen_ != LockScreen::sessions && screen_ != LockScreen::menu) return view;
    view.enabled = !safe_boot_ && settings_fault_ == RecoveryFault::none;
    if (screen_ != LockScreen::sessions) return view;
    view.workspace = dock_.workspace;
    view.apps = dock_.apps;
    view.app = apps_.selected();
    view.select_apps = dock_.select_apps;
    view.editor_dirty = dock_.workspace == WorkspaceSession::editor && editor_.dirty();
    return view;
}

bool LockFlow::terminal_can_park() const noexcept {
    // Don't retain a live provider, in-flight work, or an actionable confirmation.
    return !shell_.ssh_active() && !shell_.ping_pending() && !shell_.utility_pending() &&
        !shell_.searching() && !shell_.paging() && !shell_.confirming_remove() &&
        !shell_.confirming_poweroff() && !shell_.palette_active() && !shell_.history_search_active();
}

bool LockFlow::open_session_dock() noexcept {
    if (screen_ == LockScreen::lock || screen_ == LockScreen::powered_off ||
        screen_ == LockScreen::change_key || screen_ == LockScreen::recovery)
        return false;
    storage_.revoke_write();
    if (screen_ == LockScreen::sessions) return press_session_dock(LockKey::escape);
    if (!safe_boot_ && settings_fault_ == RecoveryFault::none && park_session()) {
        screen_ = LockScreen::sessions;
        return true;
    }
    // Never dismiss confirmation, active task or an unsaved settings dialog.
    post_header_notice(HeaderNotice::sessions_busy);
    return system_.monotonic_ms != nullptr;
}

bool LockFlow::park_session() noexcept {
    switch (screen_) {
    case LockScreen::menu:
        dock_.origin = SessionOrigin::menu;
        dock_.select_apps = dock_.workspace == WorkspaceSession::none &&
                            dock_.apps != AppsSession::none;
        return true;
    case LockScreen::terminal:
        if (!terminal_can_park()) return false;
        dock_.workspace = WorkspaceSession::terminal;
        break;
    case LockScreen::files:
        if (!system_.documents_allowed()) return false;
        dock_.workspace = WorkspaceSession::files;
        break;
    case LockScreen::editor:
        if (editor_.mode() != TextEditor::Mode::edit) return false;
        dock_.workspace = WorkspaceSession::editor;
        break;
    case LockScreen::viewer:
        if (viewer_.busy() || viewer_.finding() || !system_.documents_allowed()) return false;
        dock_.workspace = WorkspaceSession::viewer;
        break;
    case LockScreen::apps:
        dock_.apps = AppsSession::launcher;
        dock_.origin = SessionOrigin::apps;
        dock_.select_apps = false;
        return true;
    case LockScreen::app_tool:
        // Only existing in-memory app tools; a running stopwatch must be paused.
        if (apps_.running() || !app_lifecycle_.foreground() || !app_lifecycle_.suspend()) return false;
        dock_.apps = AppsSession::tool;
        dock_.origin = SessionOrigin::apps;
        dock_.select_apps = false;
        return true;
    default: return false;
    }
    // A selected workspace owns the original Shell and document object together.
    dock_.origin = SessionOrigin::workspace;
    dock_.select_apps = true;
    return true;
}

bool LockFlow::resume_workspace() noexcept {
    const auto parked = dock_.workspace;
    dock_.workspace = WorkspaceSession::none;
    switch (parked) {
    case WorkspaceSession::terminal: screen_ = LockScreen::terminal; break;
    case WorkspaceSession::files: screen_ = LockScreen::files; break;
    case WorkspaceSession::editor: screen_ = LockScreen::editor; break;
    case WorkspaceSession::viewer: screen_ = LockScreen::viewer; break;
    case WorkspaceSession::none: return false;
    }
    // If read-only views were invalidated, they have already been closed.
    return true;
}

bool LockFlow::resume_apps() noexcept {
    const auto parked = dock_.apps;
    dock_.apps = AppsSession::none;
    if (parked == AppsSession::none) return false;
    if (parked == AppsSession::tool && app_lifecycle_.resume()) {
        screen_ = LockScreen::app_tool;
    } else {
        close_app(AppExit::returned);
        screen_ = LockScreen::apps;
    }
    return true;
}

bool LockFlow::press_session_dock(LockKey key) noexcept {
    switch (key) {
    case LockKey::up:
    case LockKey::down:
    case LockKey::left:
    case LockKey::right:
        dock_.select_apps = !dock_.select_apps;
        return true;
    case LockKey::enter:
        if (dock_.select_apps) open_apps();
        else open_terminal();
        return true;
    case LockKey::escape:
        if (dock_.origin == SessionOrigin::workspace && resume_workspace()) return true;
        if (dock_.origin == SessionOrigin::apps && resume_apps()) return true;
        screen_ = LockScreen::menu;
        return true;
    default: return false;
    }
}

void LockFlow::invalidate_parked_documents(bool media_lost) noexcept {
    switch (dock_.workspace) {
    case WorkspaceSession::files:
        files_.close();
        dock_.workspace = file_return_ == LockScreen::terminal
            ? WorkspaceSession::terminal : WorkspaceSession::none;
        break;
    case WorkspaceSession::viewer:
        viewer_.close();
        dock_.workspace = WorkspaceSession::terminal;
        break;
    case WorkspaceSession::editor:
        // Never discard an existing draft. On media loss it can no longer be saved
        // to the old path, including if a replacement card is subsequently mounted.
        if (media_lost) editor_.detach_storage();
        break;
    default: break;
    }
}

} // namespace basalt
