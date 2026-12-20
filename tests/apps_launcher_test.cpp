#include "basalt/lock_flow.hpp"
#include "basalt/pixel_ui.hpp"
#include "input.hpp"
#include "display.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>

using namespace basalt;

namespace {
std::uint64_t clock_ms = 0;
std::uint64_t now() noexcept { return clock_ms; }
bool verify(const void *, std::u16string_view pin) noexcept { return pin == u"ok"; }
using Pixels = std::array<std::uint16_t, screen_width>;
Pixels render(UiState state, int y) {
    Pixels pixels{};
    render_row(state, y, pixels.data());
    return pixels;
}

bool write_bitmap(const char *path, const UiState &state) {
    std::ofstream out(path, std::ios::binary);
    auto little = [&](std::uint32_t value, int bytes) {
        while (bytes--) { out.put(static_cast<char>(value & 255)); value >>= 8; }
    };
    constexpr int stride = screen_width * 3;
    out.write("BM", 2);
    little(54 + stride * screen_height, 4); little(0, 4); little(54, 4);
    little(40, 4); little(screen_width, 4); little(screen_height, 4);
    little(1, 2); little(24, 2); little(0, 4); little(stride * screen_height, 4);
    for (int i = 0; i < 4; ++i) little(0, 4);
    for (int y = screen_height - 1; y >= 0; --y) {
        for (auto pixel : render(state, y)) {
            little((pixel & 31) * 255 / 31, 1);
            little(((pixel >> 5) & 63) * 255 / 63, 1);
            little((pixel >> 11) * 255 / 31, 1);
        }
    }
    return out.good();
}

int raw_for(int pos, bool down) {
    for (int raw = 1; raw <= 68; ++raw)
        if (device::position(static_cast<unsigned>(raw)) == pos) return down ? raw | 128 : raw;
    return 0;
}

#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << ": " #expr << '\n'; return false; } } while (false)

bool exercise(const char *image) {
    LockFlow flow(verify, nullptr);
    flow.set_clocks(now, nullptr);
    CHECK(!flow.press(LockKey::commands) && flow.screen() == LockScreen::lock);
    CHECK(flow.type(u'o') && flow.type(u'k') && flow.press(LockKey::enter));
    CHECK(flow.press(LockKey::down) && flow.press(LockKey::down));
    CHECK(flow.press(LockKey::enter) && flow.screen() == LockScreen::apps);
    CHECK(flow.selection() == 2 && flow.apps().selection() == 0);
    UiState state{};
    state.screen = Screen::apps;
    state.apps = &flow.apps();
    state.physical_keyboard = true;
    if (image) CHECK(write_bitmap(image, state));

    const auto first_card = render(state, 35);
    const auto icon = render(state, 45);
    constexpr auto accent = rgb565(255, 133, 0);
    CHECK(first_card[8] == accent && first_card[120] != accent);
    CHECK(render(state, 35)[232] == accent);
    CHECK(flow.press(LockKey::right));
    CHECK(render(state, 35)[8] != accent && render(state, 35)[120] == accent);
    const auto same_icon = render(state, 45);
    CHECK(std::equal(icon.begin() + 14, icon.begin() + 38, same_icon.begin() + 14));

    device::Keyboard keyboard;
    keyboard.apply(raw_for(28, true), flow);
    CHECK(!keyboard.apply(raw_for(2, true), flow) && flow.screen() == LockScreen::apps);
    keyboard.apply(raw_for(2, false), flow);
    keyboard.apply(raw_for(28, false), flow);
    CHECK(flow.apps().selection() == 1);

    CHECK(flow.press(LockKey::enter) && flow.screen() == LockScreen::app_tool);
    clock_ms = 900;
    CHECK(flow.press(LockKey::enter) && flow.apps().running());
    clock_ms = 1899;
    CHECK(!flow.poll_app());
    clock_ms++;
    CHECK(flow.poll_app() && flow.apps().seconds() == 1);
    device::Refresh refresh;
    UiState stopwatch_state{};
    stopwatch_state.screen = Screen::app_tool;
    CHECK(refresh.update(0, false, stopwatch_state) == device::Redraw::full);
    stopwatch_state.app_clock_changed = true;
    const auto clock_redraw = refresh.update(1000, false, stopwatch_state);
    CHECK(clock_redraw == device::Redraw::app_clock);
    int sent_rows = 0;
    CHECK(device::send_frame(clock_redraw, stopwatch_state, [](int, int) {},
        [&](int from, int to) {
            if (from != app_clock_layout::top + sent_rows) return false;
            sent_rows += to - from;
            return true;
        }, [] { return true; }));
    CHECK(sent_rows == app_clock_layout::height);
    CHECK(flow.press(LockKey::enter) && !flow.apps().running());
    clock_ms = 9999;
    CHECK(!flow.poll_app() && flow.apps().seconds() == 1);
    CHECK(flow.press(LockKey::commands) && flow.apps().seconds() == 0);
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::apps);
    CHECK(flow.press(LockKey::left) && flow.press(LockKey::enter));
    for (auto ch : std::u16string_view(u"2*(3+4)")) CHECK(flow.type(ch));
    CHECK(flow.press(LockKey::enter) && std::string_view(flow.apps().result()) == "14");
    CHECK(!flow.type(u'a') && flow.press(LockKey::commands));
    for (auto ch : std::u16string_view(u"1/0")) CHECK(flow.type(ch));
    CHECK(flow.press(LockKey::enter) && flow.apps().result_error());
    CHECK(flow.press(LockKey::escape) && flow.press(LockKey::down));
    CHECK(flow.press(LockKey::enter) && flow.type(u'0') && flow.press(LockKey::enter));
    CHECK(std::string_view(flow.apps().result()) == "32.0 F");
    CHECK(flow.press(LockKey::commands) && flow.press(LockKey::enter));
    CHECK(std::string_view(flow.apps().result()) == "-17.7 C");
    CHECK(flow.press(LockKey::escape) && flow.press(LockKey::right));
    CHECK(flow.press(LockKey::enter) && flow.screen() == LockScreen::monitor);
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::apps);
    CHECK(flow.press(LockKey::down) && flow.apps().selection() == 5 && flow.apps().first_row() == 1);
    CHECK(!flow.press(LockKey::down));
    CHECK(flow.press(LockKey::left) && flow.apps().selection() == 4);
    CHECK(render(state, 35)[232] != accent && render(state, 105)[232] == accent);
    if (image) {
        const std::string path = std::string(image) + ".scroll.bmp";
        CHECK(write_bitmap(path.c_str(), state));
    }
    CHECK(flow.press(LockKey::enter) && flow.screen() == LockScreen::net_diag);
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::apps && flow.apps().selection() == 4);
    CHECK(flow.press(LockKey::right) && flow.apps().selection() == 5 && flow.apps().first_row() == 1);
    CHECK(flow.apps().selected() == AppId::subnet && render(state, 75)[120] == accent);
    if (image) {
        const auto path = std::string(image) + ".subnet-card.bmp";
        CHECK(write_bitmap(path.c_str(), state));
    }
    const auto tap = [&](int position) {
        const bool changed = keyboard.apply(raw_for(position, true), flow);
        keyboard.apply(raw_for(position, false), flow);
        return changed;
    };
    CHECK(tap(41) && flow.screen() == LockScreen::app_tool);
    CHECK(flow.apps().input()[0] == 0 && !flow.apps().subnet() && !flow.apps().result_error());
    auto tool = state;
    tool.screen = Screen::app_tool;
    const auto initial = render(tool, 96);
    CHECK(!tap(41) && !flow.apps().result_error());
    CHECK(render(tool, 67 + 2) != render(tool, 65)); // small example is drawn
    if (image) {
        const auto path = std::string(image) + ".subnet-empty.bmp";
        CHECK(write_bitmap(path.c_str(), tool));
    }
    for (const char digit : std::string_view("192.168.10.37/27")) {
        const int pos = digit == '.' ? 53 : digit == '/' ? 54 : digit == '0' ? 10 : digit - '0';
        CHECK(tap(pos));
    }
    CHECK(std::string_view(flow.apps().input()) == "192.168.10.37/27");
    CHECK(tap(41) && flow.apps().subnet() && flow.apps().subnet()->address_count == 30);
    CHECK(render(tool, 96) != initial);
    if (image) {
        const auto path = std::string(image) + ".subnet-result.bmp";
        CHECK(write_bitmap(path.c_str(), tool));
    }
    CHECK(tap(7) && !flow.apps().subnet()); // typing invalidates the displayed result immediately
    CHECK(tap(41) && flow.apps().result_error() && !flow.apps().subnet());
    keyboard.apply(raw_for(28, true), flow);
    CHECK(tap(2) && flow.apps().input()[0] == 0 && !flow.apps().result_error());
    CHECK(tap(0) && flow.screen() == LockScreen::apps && flow.apps().selection() == 5);
    keyboard.apply(raw_for(28, false), flow);
    CHECK(tap(41) && !flow.apps().subnet() && flow.apps().input()[0] == 0);
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::apps);
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::menu && flow.selection() == 2);
    CHECK(flow.press(LockKey::enter) && flow.apps().selection() == 0 && flow.apps().first_row() == 0);
    flow.power_off();
    CHECK(flow.screen() == LockScreen::powered_off && !flow.press(LockKey::enter));
    return true;
}
} // namespace

int main(int argc, char **argv) {
    return exercise(argc > 1 ? argv[1] : nullptr) ? 0 : 1;
}
