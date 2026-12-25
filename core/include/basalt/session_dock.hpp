#pragma once

#include "basalt/apps.hpp"

namespace basalt {

// Two in-RAM views over the existing LockFlow models, not copied applications,
// threads, handles, credentials or file contents.
enum class WorkspaceSession : std::uint8_t { none, terminal, files, editor, viewer };
enum class AppsSession : std::uint8_t { none, launcher, tool };
enum class SessionOrigin : std::uint8_t { menu, workspace, apps };

struct SessionDock {
    WorkspaceSession workspace = WorkspaceSession::none;
    AppsSession apps = AppsSession::none;
    SessionOrigin origin = SessionOrigin::menu;
    bool select_apps = false;
    bool occupied() const noexcept {
        return workspace != WorkspaceSession::none || apps != AppsSession::none;
    }
};
static_assert(sizeof(SessionDock) == 4);

// Only semantic titles/flags; the selector never exposes file paths, input,
// history, credentials, application results or other contents.
struct SessionView {
    WorkspaceSession workspace = WorkspaceSession::none;
    AppsSession apps = AppsSession::none;
    AppId app = AppId::calculator;
    bool select_apps = false, editor_dirty = false, enabled = false;
};

} // namespace basalt
