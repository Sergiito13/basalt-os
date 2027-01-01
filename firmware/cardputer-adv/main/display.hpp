#pragma once

#include "basalt/pixel_ui.hpp"

namespace basalt {
namespace device {
enum class Redraw { none, full, cursor, terminal_cursor, monitor_rows, app_clock, status };

// Session-local so a failed transfer always forces a new first paint.
struct Refresh {
    std::uint32_t last = 0;
    Screen previous{};
    HeaderNotice notice = HeaderNotice::none;
    std::array<char,6> shown_clock{};
    std::array<char,24> shown_date{};
    bool first = true, cursor = true, blinking = false;
    Redraw update(std::uint32_t now, bool dirty, const UiState &state) {
        const bool terminal = state.screen == Screen::terminal && state.terminal;
        const bool active = terminal || (state.screen == Screen::lock && !state.lock_notice &&
                                         state.overlay == LockOverlay::none);
        const bool shows_time = state.screen == Screen::lock || terminal;
        bool time_changed = false;
        if (shows_time) {
            const std::string_view time = state.clock ? state.clock : "";
            std::string_view date = state.date ? state.date : "";
            if (date.size() >= shown_date.size()) date = {};
            time_changed = time != shown_clock.data() || date != shown_date.data();
            if (time_changed) {
                shown_clock.fill(0); shown_date.fill(0);
                if (time.size() < shown_clock.size()) time.copy(shown_clock.data(), time.size());
                // Keep the exact bounded date label displayed by the renderer.
                if (date.size() < shown_date.size()) date.copy(shown_date.data(), date.size());
            }
        }
        if (first || dirty || time_changed || state.screen != previous || active != blinking) {
            previous = state.screen;
            notice = state.header_notice;
            blinking = active;
            first = false;
            cursor = true;
            last = now;
            return Redraw::full;
        }
        if (notice != state.header_notice) {
            notice = state.header_notice;
            // Do not lose a simultaneous update in a different band.
            if ((state.screen == Screen::app_tool && state.app_clock_changed) ||
                (state.screen == Screen::monitor && state.monitor_changed)) return Redraw::full;
            return Redraw::status;
        }
        if (state.screen == Screen::app_tool && state.app_clock_changed) return Redraw::app_clock;
        if (state.screen == Screen::monitor && state.monitor_changed) return Redraw::monitor_rows;
        if (!active || now - last < 500) return Redraw::none;
        last = now;
        cursor = !cursor;
        return terminal ? Redraw::terminal_cursor : Redraw::cursor;
    }
};

// Turn off panel output only after lowering the backlight. On wake, paint a
// complete current frame before enabling the panel and restoring backlight.
// An error returns to the ordinary peripheral recovery path, never lights
// an old authenticated frame and never assumes that a failed command succeeded.
class PanelPower {
    bool on_ = true;
public:
    void reset() noexcept { on_ = true; }
    template<class Light, class Switch, class Draw>
    bool present(int brightness, Redraw redraw, Light light, Switch change, Draw draw) {
        if (!brightness) {
            if (!light(0)) return false;
            if (on_) {
                if (!change(false)) return false;
                on_ = false;
            }
            return true;
        }
        if (!on_) {
            if (!draw(Redraw::full) || !change(true)) return false;
            on_ = true;
        } else if (!draw(redraw)) return false;
        return light(brightness);
    }
};

bool open_display();
bool close_display();
bool paint(const UiState &, int brightness = 100, Redraw redraw = Redraw::full);

constexpr unsigned duty(int percent) {
    if (percent == 0) return 0; // Intentional backlight off; saved brightness still starts at 10%.
    const int clamped = percent < 10 ? 10 : percent > 100 ? 100 : percent;
    // 10-bit timer at 5 kHz, below the S3 maximum resolution.
    // 1024 ticks keeps the shared supply continuously high at full brightness.
    return (1024u * clamped + 50) / 100;
}

constexpr unsigned short wire565(unsigned short pixel) {
    return static_cast<unsigned short>((pixel << 8) | (pixel >> 8));
}

constexpr bool expected_id(unsigned first, unsigned second) {
    return (((first << 1) | (second >> 7)) & 0xfb) == 0x81;
}

inline constexpr int strip_rows = 8;

// A submit only borrows the strip until completion. A failed wait requires
// tearing down the IO before another frame can use the buffer.
template<class Render, class Submit, class Wait>
bool send_frame(Redraw redraw, const UiState &state, Render render, Submit submit, Wait wait) {
    if (redraw == Redraw::none) return true;
    int top = 0, bottom = screen_height;
    if (redraw == Redraw::cursor) {
        top = lock_layout::cursor_top;
        bottom = lock_layout::cursor_bottom;
    } else if (redraw == Redraw::status) {
        top = status_layout::notice.top;
        bottom = status_layout::notice.bottom;
    } else if (redraw == Redraw::app_clock) {
        top = app_clock_layout::top;
        bottom = top + app_clock_layout::height;
    } else if (redraw == Redraw::terminal_cursor) {
        if (!state.terminal) return false;
        top = terminal_layout::prompt_top(*state.terminal, state.reading_font);
        bottom = top + terminal_layout::prompt_height(*state.terminal, state.reading_font);
    }
    const auto send = [&](int first, int end) {
        for (int y = first; y < end; y += strip_rows) {
            const int n = end - y < strip_rows ? end - y : strip_rows;
            for (int i = 0; i < n; ++i) render(y + i, i);
            if (!submit(y, y + n) || !wait()) return false;
        }
        return true;
    };
    if (redraw != Redraw::monitor_rows) return send(top, bottom);
    for (int row = 0; row < ResourceMonitor::rows; ++row) {
        if (!(state.monitor_changed & (1u << row))) continue;
        const int y = monitor_layout::row_top(row);
        if (!send(y, y + monitor_layout::height)) return false;
    }
    return true;
}
} // namespace device
} // namespace basalt
