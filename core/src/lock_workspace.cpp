#include "basalt/lock_flow.hpp"

#include <cstdio>

namespace basalt {

namespace {
bool press_palette(Shell &shell, LockKey key) noexcept {
    switch (key) {
    case LockKey::escape:
    case LockKey::commands:
        return shell.close_palette();
    case LockKey::backspace:
        return shell.backspace();
    case LockKey::up:
        return shell.move_palette(-1);
    case LockKey::down:
        return shell.move_palette(1);
    case LockKey::output_older:
        return shell.move_palette(-Shell::palette_rows);
    case LockKey::output_newer:
        return shell.move_palette(Shell::palette_rows);
    case LockKey::enter:
        return shell.accept_palette();
    default:
        return false;
    }
}
} // namespace

bool LockFlow::press_terminal(LockKey key) noexcept {
    if (shell_.ssh_active()) {
        if (key != LockKey::escape)
            return false;
        shell_.cancel_ssh();
        return true;
    }
    if (shell_.palette_active()) {
        return press_palette(shell_, key);
    }
    switch (key) {
    case LockKey::output_older:
    case LockKey::output_newer:
    case LockKey::output_latest: {
        // Both overlays must be dismissed before changing the scroll position.
        const bool search = shell_.cancel_history_search();
        const bool dismissed = shell_.dismiss_suggestions() || search;
        if (key == LockKey::output_latest)
            return shell_.follow_output() || dismissed;
        return shell_.scroll_output(key == LockKey::output_older, reading_font_) || dismissed;
    }
    case LockKey::line_home:
        return shell_.move_boundary(false);
    case LockKey::line_end:
        if (shell_.viewing_output()) {
            shell_.cancel_history_search();
            shell_.dismiss_suggestions();
            return shell_.follow_output();
        }
        return shell_.move_boundary(true);
    case LockKey::word_left:
        return shell_.move_word(false);
    case LockKey::word_right:
        return shell_.move_word(true);
    case LockKey::erase_word_left:
        return shell_.erase_word(false);
    case LockKey::erase_word_right:
        return shell_.erase_word(true);
    case LockKey::history_search:
        return shell_.history_search();
    case LockKey::up:
        return shell_.move_suggestion(false) || shell_.recall(true);
    case LockKey::down:
        return shell_.move_suggestion(true) || shell_.recall(false);
    case LockKey::left:
        return shell_.move(false);
    case LockKey::right:
        return shell_.move(true);
    case LockKey::tab:
        return shell_.complete();
    case LockKey::backspace:
        return shell_.backspace();
    case LockKey::help:
        shell_.show(ShellOutput::help);
        return true;
    case LockKey::commands:
        return shell_.open_palette();
    case LockKey::clear:
        shell_.clear();
        return true;
    case LockKey::enter:
        return submit_terminal();
    case LockKey::escape:
        if (cancel_terminal_action())
            return true;
        return leave_terminal();
    default:
        return false;
    }
}

bool LockFlow::submit_terminal() noexcept {
    const auto result = shell_.submit();
    if (result == Shell::Result::power_off) {
        power_off();
        return true;
    }
    if (result == Shell::Result::lock) {
        last_terminal_dir_ = {'/'};
        shell_.reset();
        input_.clear();
        invalid_ = false;
        header_notices_.clear();
        storage_.revoke_write();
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
        monitor_.open(monitor_source_, system_.event_log);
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
    if (result != Shell::Result::exit)
        return result == Shell::Result::redraw;
    return leave_terminal();
}

bool LockFlow::cancel_terminal_action() noexcept {
    if (shell_.searching()) {
        shell_.cancel_history_search();
        shell_.dismiss_suggestions();
        shell_.cancel_search();
        return true;
    }
    if (shell_.cancel_history_search() || shell_.dismiss_suggestions())
        return true;
    if (shell_.follow_output())
        return true;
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
    return false;
}

bool LockFlow::leave_terminal() noexcept {
    if (terminal_start_ == TerminalStart::last)
        std::snprintf(last_terminal_dir_.data(), last_terminal_dir_.size(), "%s", shell_.cwd());
    shell_.reset();
    screen_ = LockScreen::menu;
    return true;
}

bool LockFlow::press_files(LockKey key) noexcept {
    switch (key) {
    case LockKey::up:
        return files_.move(false);
    case LockKey::down:
        return files_.move(true);
    case LockKey::enter:
        return files_.enter();
    case LockKey::backspace:
        return files_.back();
    case LockKey::escape:
        files_.close();
        screen_ = file_return_;
        return true;
    default:
        return false;
    }
}

bool LockFlow::press_editor(LockKey key) noexcept {
    // The second explicit press can grant only this versioned write while
    // authenticated. A detached draft or recovery mode cannot arm a card.
    if ((key == LockKey::commands || key == LockKey::enter) &&
        editor_.mode() == TextEditor::Mode::confirm_save && editor_.may_authorize_copy() &&
        !editor_.writable() && storage_control_allowed())
        storage_.authorize_editor_copy();
    switch (key) {
    case LockKey::left:
        return editor_.horizontal(false);
    case LockKey::right:
        return editor_.horizontal(true);
    case LockKey::up:
        return editor_.vertical(false);
    case LockKey::down:
        return editor_.vertical(true);
    case LockKey::enter:
        return editor_.enter();
    case LockKey::backspace:
        return editor_.erase();
    case LockKey::tab:
        return editor_.insert(u'\t');
    case LockKey::editor_delete:
        return editor_.erase(true);
    case LockKey::commands:
        return editor_.save();
    case LockKey::help:
        return editor_.dialog(TextEditor::Mode::help);
    case LockKey::line_home:
        return editor_.boundary(false);
    case LockKey::line_end:
        return editor_.boundary(true);
    case LockKey::output_older:
        return editor_.vertical(false, false, TextEditor::rows);
    case LockKey::output_newer:
        return editor_.vertical(true, false, TextEditor::rows);
    case LockKey::select_left:
        return editor_.horizontal(false, true);
    case LockKey::select_right:
        return editor_.horizontal(true, true);
    case LockKey::select_up:
        return editor_.vertical(false, true);
    case LockKey::select_down:
        return editor_.vertical(true, true);
    case LockKey::editor_mark:
        return editor_.select();
    case LockKey::editor_copy:
        return editor_.copy();
    case LockKey::editor_cut:
        return editor_.copy(true);
    case LockKey::editor_paste:
        return editor_.paste();
    case LockKey::editor_undo:
        return editor_.undo();
    case LockKey::editor_redo:
        return editor_.undo(true);
    case LockKey::editor_find:
        return editor_.dialog(TextEditor::Mode::find);
    case LockKey::editor_replace:
        return editor_.dialog(TextEditor::Mode::replace_find);
    case LockKey::clear:
    case LockKey::editor_next:
        return editor_.find_next();
    case LockKey::editor_go:
        return editor_.dialog(TextEditor::Mode::go_to);
    case LockKey::escape:
        if (editor_.request_exit()) {
            editor_.close();
            screen_ = LockScreen::terminal;
        }
        return true;
    default:
        return false;
    }
}

bool LockFlow::press_viewer(LockKey key) noexcept {
    switch (key) {
    case LockKey::escape:
        if (!viewer_.cancel_input() && !viewer_.cancel_search()) {
            viewer_.close();
            screen_ = LockScreen::terminal;
        }
        return true;
    case LockKey::up:
        return viewer_.move(false);
    case LockKey::down:
        return viewer_.move(true);
    case LockKey::output_older:
        return viewer_.move(false, true);
    case LockKey::output_newer:
        return viewer_.move(true, true);
    case LockKey::left:
        return viewer_.pan(false);
    case LockKey::right:
        return viewer_.pan(true);
    case LockKey::line_home:
        return viewer_.home();
    case LockKey::editor_find:
        return viewer_.find();
    case LockKey::editor_next:
        return viewer_.next();
    case LockKey::backspace:
        return viewer_.erase();
    case LockKey::enter:
        return viewer_.finding() ? viewer_.next() : viewer_.move(true, true);
    default:
        return false;
    }
}

} // namespace basalt
