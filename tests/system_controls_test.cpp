#include "preview_state.hpp"
#include "sim_card.hpp"

#include <algorithm>
#include <array>
#include <iostream>

using namespace basalt;
#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed: " #expr << '\n'; return 1; } } while (false)

static auto pixels(const LockFlow &flow, int y) {
    std::array<std::uint16_t, screen_width> out{};
    render_row(preview::ui_state(flow), y, out.data());
    return out;
}

int main() {
    preview::SimCard card;
    LockFlow flow([](const void *, std::u16string_view pin) noexcept { return pin == u"p"; },
                  nullptr, Card{card}, true);
    const auto run = [&](std::u16string_view cmd) {
        for (auto ch : cmd) if (!flow.type(ch)) return false;
        return flow.press(LockKey::enter);
    };
    const auto line = [&](int row = 0) { return std::string_view(flow.shell().lines()[row].value.data()); };
    CHECK(run(u"p") && flow.screen() == LockScreen::menu);
    CHECK(flow.press(LockKey::down) && flow.press(LockKey::enter));
    CHECK(flow.screen() == LockScreen::files && std::string_view(flow.files().path()) == "/sd");
    CHECK(std::string_view(flow.files().selected_name()) == "docs");
    CHECK(flow.press(LockKey::enter) && std::string_view(flow.files().path()) == "/sd/docs");
    CHECK(flow.press(LockKey::enter) && flow.files().reading());
    CHECK(std::string_view(flow.files().preview()[0].data()) == "Hola desde Basalt.");
    CHECK(flow.press(LockKey::backspace) && !flow.files().reading());
    CHECK(flow.press(LockKey::backspace) && std::string_view(flow.files().path()) == "/sd");
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::menu && flow.selection() == 1);
    CHECK(flow.press(LockKey::up) && flow.press(LockKey::enter));
    CHECK(run(u"status") && line() == "SIMULADOR - datos de ejemplo");
    CHECK(line(1) == "Bateria: 92%" && line(2) == "RAM libre: 128 KiB");
    CHECK(line(3).substr(0, 10) == "SD libre: " && line(4) == "Brillo: 100%");
    const auto bright = pixels(flow, 13);
    CHECK(bright[9] == 0xffff);
    CHECK(run(u"brightness 40") && flow.brightness() == 40 && line() == "Brillo: 40%");
    CHECK(pixels(flow, 13)[9] == 0x632c);
    CHECK(run(u"brightness 0") && flow.brightness() == 40 && flow.shell().output() == ShellOutput::error);
    CHECK(run(u"brightness 101") && flow.brightness() == 40);
    CHECK(run(u"brightness 40x") && flow.brightness() == 40);
    CHECK(run(u"brightness") && line() == "Brillo: 40%");
    CHECK(run(u"open archivos") && flow.screen() == LockScreen::files);
    CHECK(flow.press(LockKey::down) && std::string_view(flow.files().selected_name()) == "readme.txt");
    CHECK(flow.press(LockKey::enter) && std::string_view(flow.files().preview()[0].data()) == "Basalt OS");
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::terminal);
    card.set_present(false);
    CHECK(run(u"open archivos") && flow.files().error() == Card::Error::missing);
    CHECK(flow.press(LockKey::escape) && run(u"status") && line(3) == "SD: no disponible");
    card.set_present(true);
    CHECK(run(u"lock") && flow.screen() == LockScreen::lock && flow.brightness() == 40);
    CHECK(run(u"wrong") && flow.screen() == LockScreen::lock);
    CHECK(run(u"p") && flow.press(LockKey::enter));
    CHECK(!flow.press(LockKey::up) && flow.brightness() == 40);
    CHECK(run(u"poweroff") && flow.shell().confirming_poweroff());
    CHECK(!flow.press(LockKey::enter) && flow.screen() == LockScreen::terminal);
    CHECK(flow.press(LockKey::escape) && !flow.shell().confirming_poweroff());
    CHECK(run(u"poweroff") && run(u"no") && flow.screen() == LockScreen::terminal);
    CHECK(run(u"poweroff") && run(u"si") && flow.screen() == LockScreen::powered_off);
    const auto off = pixels(flow, 13);
    CHECK(std::all_of(off.begin(), off.end(), [](auto color) { return color == 0; }));
    CHECK(!flow.press(LockKey::enter) && !flow.type(u'p'));
    return 0;
}
