#include "basalt/lock_flow.hpp"
#include "basalt/session_ui.hpp"
#include <array>
#include <cstdio>
#include <fstream>
using namespace basalt;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            std::fprintf(stderr, "%d: %s\n", __LINE__, #x);                                        \
            return 1;                                                                              \
        }                                                                                          \
    } while (false)
bool verify(const void *, std::u16string_view k) noexcept { return k == u"x"; }
struct Survey final : WifiSurvey {
    unsigned calls = 0;
    bool start(int, const WifiAccessPoint::Address *) noexcept override {
        ++calls;
        return true;
    }
    Result poll(WifiScan &) noexcept override { return Result::pending; }
    void cancel() noexcept override {}
};
struct Store final : SettingsStore {
    Record record{};
    unsigned writes = 0;
    Store() {
        SettingsValues values{};
        values.quick_lock = true;
        record = encode(values);
    }
    Read read(Record &out) noexcept override {
        out = record;
        return Read::ready;
    }
    bool write(const Record &) noexcept override {
        ++writes;
        return true;
    }
};
void type(LockFlow &f, std::u16string_view s) {
    for (auto c : s)
        f.type(c);
}
bool renderer_valid(const LockFlow &f) {
    auto s = session_ui_state(f);
    if (s.screen != Screen::global_search || s.global_search != &f.global_search())
        return false;
    std::array<std::uint16_t, screen_width + 2> data{};
    bool changed = false;
    for (int accent = 0; accent < system_accent_count; ++accent) {
        s.accent_index = accent;
        for (int y = 0; y < screen_height; ++y) {
            data.fill(0x5a5a);
            render_row(s, y, data.data() + 1);
            if (data.front() != 0x5a5a || data.back() != 0x5a5a)
                return false;
            for (int x = 1; x <= screen_width; ++x)
                changed |= data[x] != 0x5a5a;
        }
    }
    return changed;
}
bool capture(const char *path, const LockFlow &f, int accent = 0) {
    auto s = session_ui_state(f);
    s.menu_demo_status = true;
    s.accent_index = accent;
    std::ofstream out(path, std::ios::binary);
    out << "P6\n240 135\n255\n";
    std::array<std::uint16_t, 240> row{};
    for (int y = 0; y < 135; ++y) {
        render_row(s, y, row.data());
        for (auto p : row) {
            out.put(char((p >> 11) * 255 / 31));
            out.put(char(((p >> 5) & 63) * 255 / 63));
            out.put(char((p & 31) * 255 / 31));
        }
    }
    return out.good();
}
int main(int argc, char **) {
    Store store;
    LockFlow f(verify, nullptr);
    f.load_settings(store);
    CHECK(!f.press(LockKey::tab));
    type(f, u"x");
    CHECK(f.press(LockKey::enter));
    CHECK(f.press(LockKey::tab) && f.screen() == LockScreen::global_search);
    CHECK(f.global_search().count() > 0);
    type(f, u"WiFi");
    CHECK(f.global_search().count() > 0);
    CHECK(f.global_search().hit(0).kind == SearchKind::app);
    CHECK(f.press(LockKey::escape));
    WifiInspector wifi;
    Survey survey;
    f.set_wifi_inspector(wifi, survey);
    CHECK(f.press(LockKey::tab));
    type(f, u"wifi");
    CHECK(f.global_search().hit(0).kind == SearchKind::wifi && survey.calls == 0);
    if (argc > 1)
        CHECK(capture("wifi.ppm", f));
    CHECK(f.press(LockKey::enter) && f.screen() == LockScreen::wifi_inspector);
    CHECK(f.press(LockKey::escape));
    if (f.screen() == LockScreen::wifi_inspector) CHECK(f.press(LockKey::escape));
    CHECK(f.screen() == LockScreen::net_diag);
    CHECK(f.press(LockKey::escape) && f.press(LockKey::escape));
    CHECK(f.press(LockKey::tab));
    CHECK(f.press(LockKey::escape) && f.global_search().query()[0] == 0);
    CHECK(f.press(LockKey::tab));
    type(f, u"BRILLO");
    CHECK(f.global_search().hit(0).kind == SearchKind::setting && renderer_valid(f));
    if (argc > 1) {
        CHECK(capture("brillo.ppm", f));
        CHECK(capture("accent.ppm", f, 2));
    }
    CHECK(f.press(LockKey::enter) && f.screen() == LockScreen::settings);
    CHECK(f.settings_selection() == int(SettingsRow::brightness));
    CHECK(f.press(LockKey::escape));
    CHECK(f.press(LockKey::tab));
    type(f, u"checksum");
    CHECK(f.global_search().hit(0).kind == SearchKind::command);
    CHECK(f.press(LockKey::enter) && f.screen() == LockScreen::global_search);
    CHECK(f.global_search().details() && f.shell().history_size() == 0);
    CHECK(f.press(LockKey::escape) && !f.global_search().details());
    CHECK(f.press(LockKey::escape));
    CHECK(f.press(LockKey::tab));
    type(f, u"calculator");
    CHECK(f.global_search().hit(0).kind == SearchKind::app);
    CHECK(f.press(LockKey::enter) && f.screen() == LockScreen::app_tool &&
          f.apps().selected() == AppId::calculator);
    CHECK(f.press(LockKey::escape) && f.press(LockKey::escape));
    CHECK(f.press(LockKey::tab));
    type(f, u"rm");
    CHECK(f.press(LockKey::enter) && f.global_search().details() && f.shell().history_size() == 0);
    CHECK(f.press(LockKey::quick_lock) && f.screen() == LockScreen::lock &&
          f.global_search().query()[0] == 0);
    CHECK(!f.press(LockKey::tab));
    type(f, u"x");
    CHECK(f.press(LockKey::enter) && f.screen() == LockScreen::menu);
    CHECK(store.writes == 0);
    CHECK(f.press(LockKey::tab));
    type(f, u"nonexistentxyz");
    CHECK(f.global_search().count() == 0 && !f.press(LockKey::enter));
    for (int i = 0; i < 100; ++i)
        f.type(u'x');
    CHECK(std::string_view(f.global_search().query()).size() == GlobalSearch::capacity);
    CHECK(!f.type(u'\u2603'));
    CHECK(f.press(LockKey::backspace));
    f.power_off();
    CHECK(f.global_search().query()[0] == 0);
    CHECK(store.writes == 0);
    LockFlow parked(verify, nullptr);
    type(parked, u"x");
    CHECK(parked.press(LockKey::enter));
    CHECK(parked.press(LockKey::enter) && parked.screen() == LockScreen::terminal);
    CHECK(parked.type(u'a') && parked.press(LockKey::sessions));
    CHECK(parked.press(LockKey::enter) && parked.screen() == LockScreen::apps);
    CHECK(parked.press(LockKey::escape) && parked.screen() == LockScreen::menu);
    CHECK(!parked.can_global_search() && !parked.press(LockKey::tab));
    CHECK(parked.press(LockKey::sessions) && parked.press(LockKey::enter));
    CHECK(parked.screen() == LockScreen::terminal &&
          std::string_view(parked.shell().input()) == "a");
    GlobalSearch s;
    s.open();
    CHECK(s.count() == Shell::catalogue_count() + 23);
    CHECK(!s.move(-1));
    for (int i = 1; i < s.count(); ++i)
        CHECK(s.move(1));
    CHECK(!s.move(1) && s.first() + GlobalSearch::visible_rows == s.count());
    s.clear();
    s.open(true);
    for (auto c : std::u16string_view(u"WiFi"))
        s.type(c);
    CHECK(s.hit(0).kind == SearchKind::wifi);
    CHECK(s.erase() && s.selection() == 0);
    s.open();
    for (auto c : std::u16string_view(u"informaci\u00f3n"))
        CHECK(s.type(c));
    CHECK(s.hit(0).kind == SearchKind::setting &&
          s.hit(0).target == static_cast<std::uint8_t>(SettingsRow::information));
    static_assert(sizeof(LockFlow) < 12288);
    std::printf("LockFlow=%zu search=%zu\n", sizeof(LockFlow), sizeof(GlobalSearch));
    return 0;
}
