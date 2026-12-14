#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace basalt {
class RemoteTerminal {
  public:
    static constexpr int width = 38, height = 12, history = 40;
    struct Cell { char glyph = ' '; std::uint8_t ink = 7; };
    using Row = std::array<Cell, width>;
    using Grid = std::array<Row, height>;

    const Grid &screen() const noexcept { return screen_; }
    int cursor_x() const noexcept { return x_; }
    int cursor_y() const noexcept { return y_; }
    bool cursor_visible() const noexcept { return visible_ && !view_; }
    int view() const noexcept { return view_; }

    void page(bool older) noexcept {
        view_ = older ? std::min(history_size_, view_ + height - 1) : std::max(0, view_ - height + 1);
    }
    void follow() noexcept { view_ = 0; }
    Grid snapshot() const noexcept {
        if (!view_) return screen_;
        Grid result{};
        for (int i = 0; i < height; ++i) {
            const int from = i - view_;
            result[i] = from < 0 ? saved_rows_[(history_end_ + history + from) % history] : screen_[from];
        }
        return result;
    }

    void feed(std::string_view bytes) noexcept {
        for (const unsigned char ch : bytes) consume(ch);
    }

  private:
    enum class State { plain, escape, csi, string, string_escape, charset };
    State state_ = State::plain;
    Grid screen_{}, previous_screen_{};
    std::array<Row, history> saved_rows_{};
    int x_ = 0, y_ = 0, saved_x_ = 0, saved_y_ = 0, alt_x_ = 0, alt_y_ = 0;
    int history_end_ = 0, history_size_ = 0, view_ = 0;
    int top_ = 0, bottom_ = height - 1, param_ = 0, utf8_ = 0;
    std::array<int, 12> args_{};
    std::uint8_t ink_ = 7;
    bool wrap_ = false, private_ = false, overflow_ = false, visible_ = true, alt_ = false;

    void linefeed() noexcept {
        wrap_ = false;
        if (y_ != bottom_) { y_ = std::min(y_ + 1, height - 1); return; }
        if (!alt_ && top_ == 0 && bottom_ == height - 1) {
            saved_rows_[history_end_] = screen_[0];
            history_end_ = (history_end_ + 1) % history;
            history_size_ = std::min(history, history_size_ + 1);
            if (view_) view_ = std::min(history_size_, view_ + 1);
        }
        for (int i = top_; i < bottom_; ++i) screen_[i] = screen_[i + 1];
        screen_[bottom_] = {};
    }

    void glyph(char value) noexcept {
        if (wrap_) { x_ = 0; linefeed(); }
        screen_[y_][x_] = {value, ink_};
        if (x_ == width - 1) wrap_ = true;
        else ++x_;
    }

    void execute(unsigned char end) noexcept {
        if (overflow_) return;
        const auto n = [&](int i, int fallback = 1) { return args_[i] ? args_[i] : fallback; };
        wrap_ = false;
        if (private_) {
            if (end != 'h' && end != 'l') return;
            const bool enabled = end == 'h';
            for (int i = 0; i <= param_; ++i) {
                if (args_[i] == 25) visible_ = enabled;
                if ((args_[i] == 1047 || args_[i] == 1049) && enabled != alt_) {
                    if (enabled) {
                        previous_screen_ = screen_; alt_x_ = x_; alt_y_ = y_;
                        screen_ = {}; x_ = y_ = 0; follow();
                    } else { screen_ = previous_screen_; x_ = alt_x_; y_ = alt_y_; }
                    alt_ = enabled; top_ = 0; bottom_ = height - 1;
                }
            }
            return;
        }
        auto &row = screen_[y_];
        switch (end) {
        case 'A': y_ = std::max(0, y_ - n(0)); break;
        case 'B': y_ = std::min(height - 1, y_ + n(0)); break;
        case 'C': x_ = std::min(width - 1, x_ + n(0)); break;
        case 'D': x_ = std::max(0, x_ - n(0)); break;
        case 'E': y_ = std::min(height - 1, y_ + n(0)); x_ = 0; break;
        case 'F': y_ = std::max(0, y_ - n(0)); x_ = 0; break;
        case 'G': x_ = std::min(width, n(0)) - 1; break;
        case 'd': y_ = std::min(height, n(0)) - 1; break;
        case 'H': case 'f':
            y_ = std::min(height, n(0)) - 1; x_ = std::min(width, n(1)) - 1; break;
        case 'J':
            if (args_[0] == 2) screen_ = {};
            else if (!args_[0]) {
                std::fill(row.begin() + x_, row.end(), Cell{});
                for (int i = y_ + 1; i < height; ++i) screen_[i] = {};
            } else if (args_[0] == 1) {
                std::fill(row.begin(), row.begin() + x_ + 1, Cell{});
                for (int i = 0; i < y_; ++i) screen_[i] = {};
            }
            break;
        case 'K':
            if (args_[0] == 2) row = {};
            else if (!args_[0]) std::fill(row.begin() + x_, row.end(), Cell{});
            else if (args_[0] == 1) std::fill(row.begin(), row.begin() + x_ + 1, Cell{});
            break;
        case 'X': std::fill_n(row.begin() + x_, std::min(n(0), width - x_), Cell{}); break;
        case 'm':
            for (int i = 0; i <= param_; ++i) {
                const auto p = args_[i];
                if (!p || p == 39) ink_ = 7;
                else if (p >= 30 && p <= 37) ink_ = static_cast<std::uint8_t>(p - 30);
                else if (p >= 90 && p <= 97) ink_ = static_cast<std::uint8_t>(p - 90 + 8);
                else if ((p == 38 || p == 48) && i < param_) {
                    const auto kind = args_[++i];
                    i += kind == 2 ? 3 : kind == 5 ? 1 : 0;
                }
            }
            break;
        case 's': saved_x_ = x_; saved_y_ = y_; break;
        case 'u': x_ = saved_x_; y_ = saved_y_; break;
        case 'r': {
            const auto upper = n(0) - 1, lower = n(1, height) - 1;
            if (upper < lower && lower < height) { top_ = upper; bottom_ = lower; x_ = y_ = 0; }
            break;
        }
        }
    }

    void consume(unsigned char ch) noexcept {
        if (state_ == State::string || state_ == State::string_escape) {
            if (ch == 7 || (state_ == State::string_escape && ch == '\\')) state_ = State::plain;
            else state_ = ch == 27 ? State::string_escape : State::string;
            return;
        }
        if (ch == 27) { utf8_ = 0; state_ = State::escape; return; }
        if (ch == 24 || ch == 26) { utf8_ = 0; state_ = State::plain; return; }
        if (state_ == State::charset) { state_ = State::plain; return; }
        if (state_ == State::escape) {
            state_ = State::plain;
            if (ch == '[') {
                args_ = {}; param_ = 0; private_ = overflow_ = false; state_ = State::csi;
            } else if (ch == ']' || ch == 'P' || ch == '_' || ch == '^' || ch == 'X') state_ = State::string;
            else if (ch == '(' || ch == ')' || ch == '%') state_ = State::charset;
            else if (ch == '7') { saved_x_ = x_; saved_y_ = y_; }
            else if (ch == '8') { x_ = saved_x_; y_ = saved_y_; }
            else if (ch == 'D') linefeed();
            else if (ch == 'E') { x_ = 0; linefeed(); }
            return;
        }
        if (state_ == State::csi) {
            if (ch >= '0' && ch <= '9') args_[param_] = std::min(9999, args_[param_] * 10 + ch - '0');
            else if (ch == ';') {
                if (param_ + 1 == static_cast<int>(args_.size())) overflow_ = true;
                else ++param_;
            } else if (ch == '?' && !param_ && !args_[0]) private_ = true;
            else if (ch >= 0x40 && ch <= 0x7e) { execute(ch); state_ = State::plain; }
            else overflow_ = true;
            return;
        }
        if (utf8_ && (ch & 0xc0) == 0x80) { --utf8_; return; }
        utf8_ = 0;
        if (ch == '\r') { x_ = 0; wrap_ = false; }
        else if (ch == '\n') linefeed();
        else if (ch == '\b') { x_ = std::max(0, x_ - 1); wrap_ = false; }
        else if (ch == '\t') { x_ = std::min(width - 1, (x_ / 8 + 1) * 8); wrap_ = false; }
        else if (ch >= 32 && ch < 127) glyph(static_cast<char>(ch));
        else if (ch >= 128) {
            utf8_ = (ch >= 0xc2 && ch < 0xe0) ? 1 : (ch >= 0xe0 && ch < 0xf0) ? 2 :
                    (ch >= 0xf0 && ch <= 0xf4) ? 3 : 0;
            glyph('?');
        }
    }
};
} // namespace basalt
