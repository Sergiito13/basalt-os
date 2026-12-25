#include "input.hpp"
#include "display.hpp"

using namespace basalt;
using namespace basalt::device;

namespace {
struct Sink {
    LockScreen current = LockScreen::menu;
    LockScreen screen() const { return current; }
    bool accept = true;
    int calls = 0;
    LockKey key{};
    char16_t character{};
    bool press(LockKey value) { ++calls; key = value; return accept; }
    bool type(char16_t value) { ++calls; character = value; return true; }
};

struct Bus {
    unsigned status = 1, count = 0, reads = 0, fail_at = 99, ack = 0;
    unsigned events[10]{};
    unsigned final_status = 0xff, status_reads = 0;
    bool ack_ok = true;
    bool read(unsigned reg, std::uint8_t &out) {
        if (reg == 2 && ++status_reads == 2 && final_status != 0xff) {
            out = static_cast<std::uint8_t>(final_status);
            return true;
        }
        if (reg == 4 && (reads >= 10 || reads == fail_at)) return false;
        out = static_cast<std::uint8_t>(reg == 2 ? status : reg == 3 ? count : events[reads++]);
        return true;
    }
    bool write(unsigned reg, unsigned value) { ack = value; return ack_ok && reg == 2; }
};
} // namespace

#define CHECK(expr) do { if (!(expr)) return __LINE__; } while (false)

int main() {
    bool seen[56]{};
    int valid = 0;
    for (unsigned i = 0; i < 128; ++i) {
        const int index = position(i);
        CHECK(index == position(i | 128));
        if (index < 0) continue;
        CHECK(index < 56 && !seen[index]);
        seen[index] = true;
        ++valid;
    }
    CHECK(valid == 56 && position(0) < 0 && position(9) < 0 && position(69) < 0);
    Sink sink;
    Keyboard keyboard;
    CHECK(!keyboard.apply(135, sink)); // Shift
    CHECK(keyboard.apply(134, sink) && sink.character == 'Q');
    CHECK(!keyboard.apply(134, sink) && sink.calls == 1);
    keyboard.apply(6, sink);
    keyboard.apply(7, sink);
    CHECK(keyboard.apply(134, sink) && sink.character == 'q');
    keyboard.reset();
    keyboard.apply(131, sink); // Fn
    const unsigned codes[] = {1, 5, 11, 15, 57, 54, 58, 64};
    const LockKey actions[] = {LockKey::escape, LockKey::help, LockKey::commands, LockKey::clear,
                               LockKey::up, LockKey::left, LockKey::down, LockKey::right};
    for (unsigned i = 0; i < 8; ++i)
        CHECK(keyboard.apply(128 + codes[i], sink) && sink.key == actions[i]);
    const unsigned scrolling[] = {21, 25, 31};
    const LockKey scrolling_keys[] = {LockKey::output_older, LockKey::output_newer, LockKey::output_latest};
    for (unsigned i = 0; i < 3; ++i) {
        keyboard.reset();
        keyboard.apply(131, sink);
        CHECK(keyboard.apply(128 + scrolling[i], sink) && sink.key == scrolling_keys[i]);
        CHECK(keyboard.repeat(400, sink) == (i < 2));
    }
    sink.current = LockScreen::terminal;
    const unsigned shifted_edit[] = {57, 54, 58, 64, 65};
    const LockKey edit_keys[] = {LockKey::line_home, LockKey::word_left,
                                LockKey::line_end, LockKey::word_right, LockKey::erase_word_right};
    for (unsigned i = 0; i < 5; ++i) {
        keyboard.reset();
        keyboard.apply(131, sink); // Fn
        keyboard.apply(135, sink); // Shift
        CHECK(keyboard.apply(128 + shifted_edit[i], sink) && sink.key == edit_keys[i]);
    }
    keyboard.reset();
    keyboard.apply(131, sink);
    CHECK(keyboard.apply(150, sink) && sink.key == LockKey::history_search); // Fn+R
    keyboard.reset();
    keyboard.apply(131, sink);
    CHECK(keyboard.apply(193, sink) && sink.key == LockKey::erase_word_left); // Fn+Backspace
    // Exact ADV chords for the editor; terminal Fn mappings above are unchanged.
    const auto raw_for = [](int target) {
        for (unsigned raw = 1; raw < 69; ++raw)
            if (position(raw) == target) return raw;
        return 0u;
    };
    sink.current = LockScreen::editor;
    const struct { int key; LockKey action; } editor_chords[] = {
        {1, LockKey::help}, {2, LockKey::commands}, {3, LockKey::clear},
        {4, LockKey::output_older}, {5, LockKey::output_newer}, {6, LockKey::line_end},
        {7, LockKey::line_home}, {9, LockKey::quick_lock}, {13, LockKey::editor_delete}, {20, LockKey::editor_redo},
        {33, LockKey::editor_find}, {34, LockKey::editor_go}, {35, LockKey::editor_replace},
        {45, LockKey::editor_undo}, {46, LockKey::editor_cut}, {47, LockKey::editor_copy},
        {48, LockKey::editor_paste}, {50, LockKey::editor_next}, {55, LockKey::editor_mark}};
    bool chord_used[56]{};
    for (const auto &chord : editor_chords) {
        CHECK(!chord_used[chord.key] && raw_for(chord.key));
        chord_used[chord.key] = true;
        keyboard.reset();
        keyboard.apply(131, sink);
        CHECK(keyboard.apply(128 + raw_for(chord.key), sink) && sink.key == chord.action);
    }
    const auto eight = raw_for(8);
    keyboard.reset();
    CHECK(keyboard.apply(128 + eight, sink) && sink.character == '8');
    keyboard.reset();
    keyboard.apply(131, sink);
    CHECK(keyboard.apply(128 + eight, sink) && sink.key == LockKey::sessions);
    CHECK(!keyboard.apply(128 + eight, sink) && !keyboard.repeat(400, sink));
    keyboard.reset();
    keyboard.apply(131, sink);
    keyboard.apply(135, sink);
    CHECK(!keyboard.apply(128 + eight, sink));
    const auto nine = raw_for(9);
    keyboard.reset();
    CHECK(keyboard.apply(128 + nine, sink) && sink.character == '9');
    keyboard.reset();
    keyboard.apply(131, sink);
    CHECK(keyboard.apply(128 + nine, sink) && sink.key == LockKey::quick_lock);
    CHECK(!keyboard.apply(128 + nine, sink) && !keyboard.repeat(400, sink));
    keyboard.apply(nine, sink); // Release 9 before Fn.
    keyboard.apply(3, sink);
    CHECK(keyboard.apply(128 + nine, sink) && sink.character == '9');
    keyboard.reset();
    keyboard.apply(131, sink);
    keyboard.apply(135, sink); // Extra Shift must not trigger the shortcut.
    CHECK(!keyboard.apply(128 + nine, sink));
    const struct { int key; char16_t lower, upper; } accents[] = {
        {30, 0x00e1, 0x00c1}, {17, 0x00e9, 0x00c9}, {22, 0x00ed, 0x00cd},
        {23, 0x00f3, 0x00d3}, {21, 0x00fa, 0x00da}, {36, 0x00f1, 0x00d1},
        {37, 0x00fc, 0x00dc}};
    for (const auto &chord : accents) {
        CHECK(!chord_used[chord.key] && raw_for(chord.key));
        chord_used[chord.key] = true;
        for (bool shift : {false, true}) {
            keyboard.reset();
            keyboard.apply(131, sink);
            if (shift) keyboard.apply(135, sink);
            CHECK(keyboard.apply(128 + raw_for(chord.key), sink) &&
                  sink.character == (shift ? chord.upper : chord.lower));
        }
    }
    const LockKey select_keys[]{LockKey::select_up, LockKey::select_left, LockKey::select_down, LockKey::select_right};
    for (unsigned i = 0; i < 4; ++i) {
        keyboard.reset();
        keyboard.apply(131, sink);
        keyboard.apply(135, sink);
        CHECK(keyboard.apply(128 + shifted_edit[i], sink) && sink.key == select_keys[i]);
        CHECK(keyboard.repeat(400, sink) && sink.key == select_keys[i]);
    }
    keyboard.reset();
    sink.current = LockScreen::menu;
    keyboard.apply(131, sink);
    CHECK(!keyboard.apply(128 + raw_for(30), sink)); // accents do not change lock/menu input
    keyboard.reset();
    Bus overflow{9, 10};
    for (auto &event : overflow.events) event = 134;
    CHECK(drain(overflow, keyboard, sink) == Poll::lost && overflow.reads == 10 && overflow.ack == 9);
    CHECK(keyboard.apply(129, sink) && sink.character == 96);
    Bus bad{1, 11};
    CHECK(drain(bad, keyboard, sink) == Poll::fault && !bad.reads);
    Bus unexpected{4, 1};
    CHECK(drain(unexpected, keyboard, sink) == Poll::fault);
    const int before = sink.calls;
    Bus partial{1, 2, 0, 1, 0, {130, 195}};
    CHECK(drain(partial, keyboard, sink) == Poll::fault && before == sink.calls);
    Bus invalid{1, 2, 0, 99, 0, {130, 137}};
    CHECK(drain(invalid, keyboard, sink) == Poll::lost && before == sink.calls);
    // The final status and acknowledgement belong to the same atomic batch.
    for (unsigned final_status : {1u, 9u, 4u}) {
        keyboard.reset();
        keyboard.apply(131, sink); // Fn + Up arms a repeat before the failed read.
        CHECK(keyboard.apply(128 + codes[4], sink));
        Bus late{1, 2, 0, 99, 0, {134, 6}};
        late.final_status = final_status;
        late.ack_ok = final_status != 1;
        const auto calls = sink.calls;
        CHECK(drain(late, keyboard, sink, 500) == (final_status == 9 ? Poll::lost : Poll::fault));
        CHECK(late.reads == 2 && late.status_reads == 2 && late.ack == (final_status == 4 ? 0 : final_status));
        CHECK(sink.calls == calls && !keyboard.repeat(1000, sink));
        CHECK(keyboard.apply(134, sink) && sink.character == 'q'); // No stale Fn.
    }
    keyboard.reset();
    const auto after_faults = sink.calls;
    Bus next{1, 3, 0, 99, 0, {130, 193, 195}};
    CHECK(drain(next, keyboard, sink) == Poll::changed && sink.calls == after_faults + 3);
    CHECK(sink.key == LockKey::enter);
    Bus idle{0};
    for (unsigned i = 0; i < 8; ++i) {
        keyboard.reset();
        Bus start{1, 2, 0, 99, 0, {131, 128 + codes[i]}};
        CHECK(drain(start, keyboard, sink, 0xffffff00u) == Poll::changed);
        const int initial = sink.calls;
        CHECK(drain(idle, keyboard, sink, 143) == Poll::idle);
        Bus duplicate{1, 1, 0, 99, 0, {128 + codes[i]}};
        CHECK(drain(duplicate, keyboard, sink, 144) == Poll::idle && sink.calls == initial);
        if (i < 4) {
            CHECK(drain(idle, keyboard, sink, 5000) == Poll::idle && sink.calls == initial);
            continue;
        }
        CHECK(drain(idle, keyboard, sink, 144) == Poll::changed && sink.key == actions[i]);
        CHECK(drain(idle, keyboard, sink, 243) == Poll::idle);
        CHECK(drain(idle, keyboard, sink, 244) == Poll::changed);
        CHECK(drain(idle, keyboard, sink, 5000) == Poll::changed && sink.calls == initial + 3);
        CHECK(drain(idle, keyboard, sink, 5001) == Poll::idle);
        Bus release{1, 1, 0, 99, 0, {i % 2 ? 3u : codes[i]}};
        CHECK(drain(release, keyboard, sink, 5100) == Poll::idle);
        CHECK(drain(idle, keyboard, sink, 6000) == Poll::idle && sink.calls == initial + 3);
    }
    const unsigned single[] = {193, 195, 134, 130}; // Backspace, Enter, q, Tab
    for (unsigned raw : single) {
        keyboard.reset();
        keyboard.apply(raw, sink);
        const int initial = sink.calls;
        CHECK(drain(idle, keyboard, sink, 5000) == Poll::idle && sink.calls == initial);
    }
    auto hold = [&] {
        keyboard.reset();
        keyboard.apply(131, sink);
        keyboard.apply(185, sink);
    };
    hold();
    sink.current = LockScreen::files;
    CHECK(!keyboard.repeat(10, sink));
    sink.current = LockScreen::menu;
    CHECK(!keyboard.repeat(500, sink));
    hold();
    keyboard.apply(135, sink);
    CHECK(!keyboard.repeat(500, sink));
    keyboard.apply(7, sink);
    CHECK(!keyboard.repeat(1000, sink));
    const unsigned modifiers[] = {4, 8, 14, 7}; // positions 42, 43, 44 and Shift
    for (unsigned modifier : modifiers) {
        keyboard.reset();
        keyboard.apply(131, sink);
        keyboard.apply(128 + modifier, sink);
        keyboard.apply(185, sink);
        const int initial = sink.calls;
        CHECK(drain(idle, keyboard, sink, 500) == Poll::idle && sink.calls == initial);
        keyboard.apply(modifier, sink);
        CHECK(drain(idle, keyboard, sink, 1000) == Poll::idle && sink.calls == initial);
    }
    sink.accept = false;
    hold();
    sink.accept = true;
    CHECK(!keyboard.repeat(500, sink));
    hold();
    Bus lost{9};
    CHECK(drain(lost, keyboard, sink, 500) == Poll::lost && !keyboard.repeat(600, sink));
    hold();
    CHECK(drain(bad, keyboard, sink, 500) == Poll::fault && !keyboard.repeat(600, sink));

    KeyRepeat repeat_gate;
    repeat_gate.start(0xffffff00u, KeyRepeatMode::fast);
    CHECK(!repeat_gate.tick(3, KeyRepeatMode::fast));
    CHECK(repeat_gate.tick(4, KeyRepeatMode::fast));
    CHECK(!repeat_gate.tick(58, KeyRepeatMode::fast) && repeat_gate.tick(59, KeyRepeatMode::fast));
    CHECK(!repeat_gate.tick(200, KeyRepeatMode::disabled));
    CHECK(!repeat_gate.tick(300, KeyRepeatMode::fast)); // Changed mode stops an existing hold.
    Keyboard fast;
    Sink fast_sink;
    CHECK(!fast.apply(131, fast_sink));
    CHECK(fast.apply(128 + 57, fast_sink, 0, nullptr, 0, KeyRepeatMode::fast));
    CHECK(!fast.repeat(259, fast_sink, KeyRepeatMode::fast));
    CHECK(fast.repeat(260, fast_sink, KeyRepeatMode::fast) && fast_sink.calls == 2);
    fast.reset();
    CHECK(!fast.apply(131, fast_sink));
    CHECK(fast.apply(128 + 57, fast_sink, 0, nullptr, 0, KeyRepeatMode::disabled));
    CHECK(!fast.repeat(1000, fast_sink, KeyRepeatMode::disabled) && fast_sink.calls == 3);
    fast.reset();
    fast_sink.current = LockScreen::keyboard_test;
    CHECK(!fast.apply(131, fast_sink));
    CHECK(fast.apply(128 + 57, fast_sink, 0, nullptr, 0, KeyRepeatMode::fast));
    CHECK(!fast.repeat(1000, fast_sink, KeyRepeatMode::fast) && fast_sink.calls == 4);

    // Idle time is monotonic. Dimming never raises a low brightness.
    for (const auto timeout : {DisplayTimeout::seconds30, DisplayTimeout::minute1, DisplayTimeout::minutes5}) {
        DisplayIdle policy;
        const auto limit = display_timeout_ms(timeout);
        CHECK(!policy.update(50, timeout, true));
        CHECK(!policy.update(limit - 5000 + 49, timeout, true) && policy.brightness(80) == 80);
        CHECK(policy.update(limit - 5000 + 50, timeout, true) && policy.brightness(80) == 20);
        CHECK(policy.brightness(10) == 10 && !policy.activity(limit - 40));
        CHECK(!policy.update(2 * limit - 41, timeout, false));
        CHECK(policy.update(2 * limit - 40, timeout, false) && policy.brightness(80) == 0);
        CHECK(policy.activity(2 * limit) && policy.brightness(80) == 80);
        CHECK(!policy.update(0, timeout, true) && !policy.off());
    }
    DisplayIdle idle_screen;
    idle_screen.activity(0);
    CHECK(!idle_screen.update(600000, DisplayTimeout::never, true) && !idle_screen.off());
    CHECK(idle_screen.update(600000, DisplayTimeout::seconds30, true) && idle_screen.off());
    Keyboard wake;
    Sink wake_sink;
    // A buffered Fn+2 or held Fn arrow must not send Save or start a repeat.
    Bus chord{1, 2, 0, 99, 0, {131, 139}};
    CHECK(drain(chord, wake, wake_sink, 600000, &idle_screen, 600000) == Poll::changed);
    CHECK(!idle_screen.off() && wake_sink.calls == 0 && !wake.repeat(600600, wake_sink));
    CHECK(!wake.apply(128 + 57, wake_sink, 600600, &idle_screen, 600600) && wake_sink.calls == 0);
    for (unsigned raw : {3, 11, 57}) CHECK(!wake.apply(raw, wake_sink, 600700, &idle_screen, 600700));
    CHECK(wake.apply(134, wake_sink, 601000, &idle_screen, 601000) && wake_sink.character == u'q');
    CHECK(wake_sink.calls == 1);

    // A quick-lock chord can be recognized in darkness without revealing old pixels.
    wake.reset();
    wake_sink = Sink{};
    CHECK(idle_screen.update(631000, DisplayTimeout::seconds30, false) && idle_screen.off());
    CHECK(!wake.apply(131, wake_sink, 631001, &idle_screen, 631001) && idle_screen.off());
    CHECK(wake.apply(128 + nine, wake_sink, 631002, &idle_screen, 631002));
    CHECK(wake_sink.calls == 1 && wake_sink.key == LockKey::quick_lock && idle_screen.off());
    CHECK(!wake.apply(nine, wake_sink, 631010, &idle_screen, 631010));
    CHECK(!wake.apply(3, wake_sink, 631011, &idle_screen, 631011) && idle_screen.off());
    CHECK(!wake.apply(131, wake_sink, 631012, &idle_screen, 631012));
    CHECK(wake.apply(3, wake_sink, 631013, &idle_screen, 631013) && !idle_screen.off());

    UiState state;
    Refresh frame;
    CHECK(frame.update(0xffffff00u, false, state) == Redraw::full);
    CHECK(frame.update(243, false, state) == Redraw::none);
    CHECK(frame.update(244, false, state) == Redraw::cursor && !frame.cursor);
    CHECK(frame.update(744, true, state) == Redraw::full && frame.cursor);
    state.lock_notice = "blocked";
    CHECK(frame.update(745, false, state) == Redraw::full);
    CHECK(frame.update(1800, false, state) == Redraw::none);
    state.lock_notice = nullptr;
    CHECK(frame.update(1900, false, state) == Redraw::full);
    for (auto screen : {Screen::menu, Screen::terminal, Screen::files, Screen::editor,
                        Screen::unavailable, Screen::powered_off}) {
        state.screen = screen;
        CHECK(frame.update(2000, false, state) == Redraw::full);
        CHECK(frame.update(5000, false, state) == Redraw::none);
        CHECK(frame.update(5100, true, state) == Redraw::full);
    }
    state.screen = Screen::battery_settings;
    CHECK(frame.update(6000, false, state) == Redraw::full);
    state.header_notice = HeaderNotice::saver_enabled;
    CHECK(frame.update(6010, false, state) == Redraw::status);
    CHECK(frame.update(6020, false, state) == Redraw::none);
    state.header_notice = HeaderNotice::none;
    CHECK(frame.update(8010, false, state) == Redraw::status);
    state.screen = Screen::app_tool;
    CHECK(frame.update(8020, false, state) == Redraw::full);
    state.app_clock_changed = true;
    state.header_notice = HeaderNotice::settings_saved;
    CHECK(frame.update(8030, false, state) == Redraw::full);
    state.app_clock_changed = false;
    state.header_notice = HeaderNotice::none;
    CHECK(duty(0) == 0 && duty(-1) == 102 && duty(10) == 102 && duty(50) == 512);
    CHECK(duty(100) == 1024 && duty(101) == 1024);
    for (int i = 11; i <= 100; ++i) CHECK(duty(i) > duty(i - 1));
    CHECK(wire565(0xf800) == 0x00f8 && wire565(0x001f) == 0x1f00);
    CHECK(expected_id(0x40, 0x80) && !expected_id(0xff, 0xff));
    bool busy = false, unsafe = false;
    int rows = 0, end = 0, waits = 0;
    auto render = [&](int y, int slot) {
        if (busy || y != rows || slot != y - end || slot >= 8) unsafe = true;
        ++rows;
    };
    auto submit = [&](int first, int next) {
        if (busy || first != end || next != rows) unsafe = true;
        end = next;
        busy = true;
        return true;
    };
    auto wait = [&] {
        if (!busy) unsafe = true;
        busy = false;
        ++waits;
        return true;
    };
    state.screen = Screen::lock;
    CHECK(send_frame(Redraw::none, state, render, submit, wait) && !rows && !waits);
    rows = end = 88;
    CHECK(send_frame(Redraw::cursor, state, render, submit, wait));
    CHECK(!unsafe && !busy && end == 97 && waits == 2);
    rows = end = status_layout::notice.top;
    waits = 0;
    CHECK(send_frame(Redraw::status, state, render, submit, wait));
    CHECK(!unsafe && !busy && end == status_layout::notice.bottom && waits == 2);
    rows = end = waits = 0;
    CHECK(send_frame(Redraw::full, state, render, submit, wait));
    CHECK(!unsafe && !busy && end == 135 && waits == 17);
    rows = end = 88;
    CHECK(!send_frame(Redraw::cursor, state, render, submit, [] { return false; }));
    CHECK(!unsafe && busy && rows == 96);
    CHECK(Refresh{}.update(6000, false, state) == Redraw::full);
    busy = false;
    rows = end = waits = 0;
    CHECK(!send_frame(Redraw::full, state, render, [](int, int) { return false; }, wait));
    CHECK(!unsafe && rows == 8 && waits == 0);
    Shell terminal;
    state.screen = Screen::terminal;
    state.terminal = &terminal;
    Refresh terminal_refresh;
    CHECK(terminal_refresh.update(0, false, state) == Redraw::full);
    CHECK(terminal_refresh.update(499, false, state) == Redraw::none);
    CHECK(terminal_refresh.update(500, false, state) == Redraw::terminal_cursor);
    CHECK(!terminal_refresh.cursor);
    rows = end = terminal_layout::prompt_top(ShellOutput::welcome);
    waits = 0;
    CHECK(send_frame(Redraw::terminal_cursor, state, render, submit, wait));
    CHECK(!unsafe && !busy && end == 116 && waits == 1);
    for (int i = 0; i < 2; ++i) {
        CHECK(terminal.type(u'p') && terminal.type(u'w') && terminal.type(u'd'));
        CHECK(terminal.submit() == Shell::Result::redraw);
    }
    CHECK(terminal.scroll_output(true));
    CHECK(terminal_layout::prompt_top(terminal.output()) != terminal_layout::scrollback_prompt_top);
    rows = end = terminal_layout::scrollback_prompt_top;
    waits = 0;
    CHECK(send_frame(Redraw::terminal_cursor, state, render, submit, wait));
    CHECK(!unsafe && !busy && end == 116 && waits == 1);
    CHECK(terminal.follow_output() && terminal.type(u'l') && terminal.complete());
    CHECK(terminal.suggestion_count() > 1);
    CHECK(terminal_layout::prompt_top(terminal.output()) != terminal_layout::suggestion_prompt_top);
    rows = end = terminal_layout::suggestion_prompt_top;
    waits = 0;
    CHECK(send_frame(Redraw::terminal_cursor, state, render, submit, wait));
    CHECK(!unsafe && !busy && end == 116 && waits == 1);
    CHECK(terminal.history_search() && terminal.history_search_active());
    CHECK(terminal_layout::prompt_top(terminal) == 42);
    rows = end = 42;
    waits = 0;
    CHECK(send_frame(Redraw::terminal_cursor, state, render, submit, wait));
    CHECK(!unsafe && !busy && end == 50 && waits == 1);
    state.reading_font = ReadingFont::large;
    rows = end = 42;
    waits = 0;
    CHECK(send_frame(Redraw::terminal_cursor, state, render, submit, wait));
    CHECK(!unsafe && !busy && end == 53 && waits == 2);

    Shell welcome;
    state.terminal = &welcome;
    rows = end = 107;
    waits = 0;
    CHECK(send_frame(Redraw::terminal_cursor, state, render, submit, wait));
    CHECK(!unsafe && !busy && end == 118 && waits == 2);
    return 0;
}
