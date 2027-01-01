#pragma once

#include "basalt/lock_flow.hpp"
#include <cstdint>

namespace basalt::device {
constexpr int position(unsigned raw) noexcept {
    const unsigned code = raw & 127;
    if (!code || code > 68) return -1;
    const unsigned r = (code - 1) / 10, c = (code - 1) % 10;
    return c < 8 ? int(14 * (c % 4) + 2 * r + c / 4) : -1;
}

class Keyboard {
    std::uint64_t held = 0;
    LockScreen origin{};
    LockKey arrow{};
    KeyRepeat repeat_gate;
    bool waking = false;
    bool idle_fn = false;
    bool down(int index) const { return (held >> index) & 1; }

  public:
    void reset() { held = 0; repeat_gate.stop(); waking = idle_fn = false; }
    bool quiescent() const noexcept { return !held && !waking && !idle_fn; }

    template<class Sink>
    bool repeat(std::uint32_t now, Sink &sink, KeyRepeatMode mode = KeyRepeatMode::normal) {
        if (sink.screen() != origin) repeat_gate.stop();
        if (!repeat_gate.tick(now, mode)) return false;
        const bool changed = sink.press(arrow);
        if (!changed || sink.screen() != origin) repeat_gate.stop();
        return changed;
    }

    template<class Sink>
    bool apply(unsigned raw, Sink &sink, std::uint32_t now = 0,
               DisplayIdle *idle = nullptr, std::uint64_t clock_ms = 0,
               KeyRepeatMode mode = KeyRepeatMode::normal) {
        const int i = position(raw);
        if (i < 0) { reset(); return false; }
        const auto mask = std::uint64_t{1} << i;
        if (!(raw & 128)) {
            if (held & mask) repeat_gate.stop();
            held &= ~mask;
            if (i == 28 && idle_fn) {
                idle_fn = false;
                return idle && idle->activity(clock_ms);
            }
            if (!held) waking = false;
            return false;
        }
        if (held & mask) return false;
        repeat_gate.stop();
        held |= mask;
        constexpr auto fn = std::uint64_t{1} << 28;
        const bool quick_chord = i == 9 && held == (mask | fn);
        if (!waking && idle && idle->off()) {
            // Hold the dark screen while Fn might be the start of a lock chord.
            if (i == 28 && held == fn) {
                idle_fn = true;
                return false;
            }
            idle_fn = false;
            if (quick_chord && sink.screen() != LockScreen::keyboard_test &&
                sink.press(LockKey::quick_lock)) {
                waking = true;
                return true; // Lock without lighting the previous frame.
            }
        }
        const bool consumed = idle && idle->activity(clock_ms);
        waking |= consumed;
        if (waking) return consumed; // Swallow the entire wake chord until all keys are released.
        if (down(42) || down(43) || down(44)) return false;
        if (down(28)) return function_key(i, sink, quick_chord, now, mode);
        if (i == 13) return sink.press(LockKey::backspace);
        if (i == 14) return sink.press(LockKey::tab);
        if (i == 41) return sink.press(LockKey::enter);
        constexpr char plain[] = "`1234567890-= " " qwertyuiop[]\\" "  asdfghjkl;' " "   zxcvbnm,./ ";
        constexpr char shifted[] = "~!@#$%^&*()_+ " " QWERTYUIOP{}|" "  ASDFGHJKL:\" " "   ZXCVBNM<>? ";
        static_assert(sizeof plain == 57 && sizeof shifted == 57);
        if (i == 28 || i == 29) return false;
        return sink.type(down(29) ? shifted[i] : plain[i]);
    }

  private:
    template<class Sink>
#if __has_cpp_attribute(gnu::always_inline)
    [[gnu::always_inline]]
#endif
    bool function_key(int i, Sink &sink, bool quick_chord, std::uint32_t now, KeyRepeatMode mode) {
        const auto screen = sink.screen();
        const bool editing = screen == LockScreen::terminal;
        const bool editor = screen == LockScreen::editor;
        const bool shift_edit = (editing || editor) && down(29);
        if (editor) {
            switch (i) {
            case 7: return sink.press(LockKey::line_home);
            case 13: return sink.press(LockKey::editor_delete);
            case 17: return sink.type(shift_edit ? char16_t{0x00c9} : char16_t{0x00e9}); // E
            case 20: return sink.press(LockKey::editor_redo); // Y
            case 21: return sink.type(shift_edit ? char16_t{0x00da} : char16_t{0x00fa}); // U
            case 22: return sink.type(shift_edit ? char16_t{0x00cd} : char16_t{0x00ed}); // I
            case 23: return sink.type(shift_edit ? char16_t{0x00d3} : char16_t{0x00f3}); // O
            case 30: return sink.type(shift_edit ? char16_t{0x00c1} : char16_t{0x00e1}); // A
            case 33: return sink.press(LockKey::editor_find); // F
            case 34: return sink.press(LockKey::editor_go); // G
            case 35: return sink.press(LockKey::editor_replace); // H
            case 36: return sink.type(shift_edit ? char16_t{0x00d1} : char16_t{0x00f1}); // J
            case 37: return sink.type(shift_edit ? char16_t{0x00dc} : char16_t{0x00fc}); // K
            case 45: return sink.press(LockKey::editor_undo); // Z
            case 46: return sink.press(LockKey::editor_cut); // X
            case 47: return sink.press(LockKey::editor_copy); // C
            case 48: return sink.press(LockKey::editor_paste); // V
            case 50: return sink.press(LockKey::editor_next); // N
            case 55: return sink.press(LockKey::editor_mark); // space
            default: break;
            }
        }
        switch (i) {
        case 0: return sink.press(LockKey::escape);
        case 1: return sink.press(LockKey::help);
        case 2: return sink.press(LockKey::commands);
        case 3: return sink.press(LockKey::clear);
        case 4: arrow = LockKey::output_older; break;
        case 5: arrow = LockKey::output_newer; break;
        case 6: return sink.press(editor ? LockKey::line_end : LockKey::output_latest);
        case 8: return held == ((std::uint64_t{1} << 8) | (std::uint64_t{1} << 28)) &&
                       sink.press(LockKey::sessions);
        case 9: {
            const bool changed = quick_chord && sink.press(LockKey::quick_lock);
            if (changed && sink.screen() == LockScreen::lock) waking = true;
            return changed;
        }
        case 13: return editing && sink.press(shift_edit ? LockKey::erase_word_right : LockKey::erase_word_left);
        case 18: return editing && sink.press(LockKey::history_search);
        case 39: arrow = shift_edit ? (editor ? LockKey::select_up : LockKey::line_home) : LockKey::up; break;
        case 52: arrow = shift_edit ? (editor ? LockKey::select_left : LockKey::word_left) : LockKey::left; break;
        case 53: arrow = shift_edit ? (editor ? LockKey::select_down : LockKey::line_end) : LockKey::down; break;
        case 54: arrow = shift_edit ? (editor ? LockKey::select_right : LockKey::word_right) : LockKey::right; break;
        default: return false;
        }
        origin = sink.screen();
        const bool changed = sink.press(arrow);
        // Only the accepted key and its exact modifiers can arm a hold.
        const auto modifiers = (std::uint64_t{1} << 28) | (shift_edit ? (std::uint64_t{1} << 29) : 0);
        if (changed && sink.screen() == origin && held == ((std::uint64_t{1} << i) | modifiers)) {
            if (origin != LockScreen::keyboard_test) repeat_gate.start(now, mode);
        }
        return changed;
    }
};

enum class Poll { idle, changed, lost, fault };

namespace detail {
// Hold a single FIFO snapshot until the final status and acknowledgement succeed.
struct KeyboardBatch {
    std::uint8_t raw[10]{};
    std::uint8_t count{};
    bool lost = false;

    KeyboardBatch() = default;
    KeyboardBatch(const KeyboardBatch &) = delete;
    KeyboardBatch &operator=(const KeyboardBatch &) = delete;
    ~KeyboardBatch() {
        volatile std::uint8_t *p = raw;
        for (unsigned i = 0; i < sizeof raw; ++i) p[i] = 0;
    }

    template<class Bus>
#if __has_cpp_attribute(gnu::always_inline)
    [[gnu::always_inline]]
#endif
    bool read(Bus &bus) {
        std::uint8_t status{};
        if (!bus.read(2, status) || !bus.read(3, count)) return false;
        if ((status & ~0x09) || (count & 0xf0) || count > sizeof raw) return false;
        lost = status & 0x08;
        for (unsigned i = 0; i < count; ++i) {
            if (!bus.read(4, raw[i])) return false;
            if (position(raw[i]) < 0) lost = true;
        }
        if (!bus.read(2, status) || (status & ~0x09)) return false;
        if (status && !bus.write(2, status)) return false;
        lost = lost || (status & 0x08);
        return true;
    }
};
} // namespace detail

template<class Bus, class Sink>
Poll drain(Bus &bus, Keyboard &keyboard, Sink &sink, std::uint32_t now = 0,
           DisplayIdle *idle = nullptr, std::uint64_t clock_ms = 0,
           KeyRepeatMode mode = KeyRepeatMode::normal) {
    detail::KeyboardBatch batch;
    const bool ok = batch.read(bus);
    if (!ok || batch.lost) {
        keyboard.reset();
        return ok ? Poll::lost : Poll::fault;
    }
    bool changed = !batch.count && (!idle || !idle->off()) && keyboard.repeat(now, sink, mode);
    if (changed && idle) idle->activity(clock_ms);
    for (unsigned i = 0; i < batch.count; ++i)
        changed |= keyboard.apply(batch.raw[i], sink, now, idle, clock_ms, mode);
    return changed ? Poll::changed : Poll::idle;
}

} // namespace basalt::device
