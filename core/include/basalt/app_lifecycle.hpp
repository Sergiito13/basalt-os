#pragma once

#include "basalt/apps.hpp"

#include <optional>

namespace basalt {

// One built-in foreground session. No tasks, executable loading or heap ownership.
enum class AppState : std::uint8_t { idle, foreground, suspended, recovering };
enum class AppExit : std::uint8_t { none, returned, powered_off, launch_failed, provider_failed };

class AppLifecycle {
public:
    AppState state() const noexcept { return state_; }
    std::optional<AppId> app() const noexcept { return app_; }
    AppExit last_exit() const noexcept { return last_exit_; }
    bool foreground() const noexcept { return state_ == AppState::foreground; }
    bool foreground(AppId id) const noexcept { return foreground() && app_ == id; }

    bool begin(AppId id) noexcept {
        if (state_ != AppState::idle) return false;
        bool installed = false;
        for (const auto &entry : installed_apps) if (entry.id == id) { installed = true; break; }
        if (!installed) return false;
        app_ = id;
        state_ = AppState::foreground;
        last_exit_ = AppExit::none;
        return true;
    }

    bool suspend() noexcept {
        if (state_ != AppState::foreground && state_ != AppState::recovering) return false;
        resume_state_ = state_;
        state_ = AppState::suspended;
        return true;
    }

    bool resume() noexcept {
        if (state_ != AppState::suspended) return false;
        state_ = resume_state_;
        resume_state_ = AppState::idle;
        return true;
    }

    bool enter_recovery() noexcept {
        if (state_ != AppState::foreground) return false;
        state_ = AppState::recovering;
        return true;
    }

    bool leave_recovery() noexcept {
        if (state_ != AppState::recovering) return false;
        state_ = AppState::foreground;
        return true;
    }

    // Return the previous owner once; callers can clean its resources idempotently.
    std::optional<AppId> finish(AppExit reason) noexcept {
        if (state_ == AppState::idle || reason == AppExit::none) return std::nullopt;
        const auto previous = app_;
        app_.reset();
        state_ = resume_state_ = AppState::idle;
        last_exit_ = reason;
        return previous;
    }

private:
    std::optional<AppId> app_{};
    AppState state_ = AppState::idle, resume_state_ = AppState::idle;
    AppExit last_exit_ = AppExit::none;
};

} // namespace basalt
