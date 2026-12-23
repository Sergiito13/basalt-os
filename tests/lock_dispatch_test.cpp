#include "basalt/lock_flow.hpp"

#include <cstdint>
#include <iostream>
#include <string_view>

namespace {
using namespace basalt;
using K = LockKey;
using S = LockScreen;

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            std::cerr << __LINE__ << ": " #condition "\n";                                         \
            return false;                                                                          \
        }                                                                                          \
    } while (false)

std::uint64_t now_ms = 0;
std::uint64_t clock_ms() noexcept { return now_ms; }

// Observe the public state at the storage boundary, including unsuccessful attempts.
struct Store final : SettingsStore {
    Record saved{}, attempted{};
    const LockFlow *session = nullptr;
    S screen = S::lock;
    HeaderNotice notice = HeaderNotice::none;
    int writes = 0;
    bool published = false;
    bool accept = false;

    Read read(Record &record) noexcept override {
        record = saved;
        return Read::ready;
    }
    bool write(const Record &record) noexcept override {
        ++writes;
        attempted = record;
        screen = session->screen();
        notice = session->header_notice();
        published = session->apps().favorite(AppId::calculator);
        if (accept)
            saved = record;
        return accept;
    }
};

struct Session {
    Store store;
    SettingsValues initial;
    LockFlow flow{[](const void *, std::u16string_view input) noexcept { return input == u"x"; },
                  nullptr};

    Session() {
        now_ms = 10;
        initial.quick_lock = true;
        initial.auto_lock = AutoLock::minute1;
        store.saved = SettingsStore::encode(initial);
        store.session = &flow;
        flow.set_clocks(clock_ms, nullptr);
        flow.load_settings(store);
    }

    bool key(K k) { return flow.press(k); }
    bool submit(std::u16string_view value) {
        for (auto c : value)
            if (!flow.type(c))
                return false;
        return key(K::enter);
    }
    bool open(int row) {
        for (int i = 0; i < row; ++i)
            if (!key(K::down))
                return false;
        return key(K::enter);
    }
};

bool settings_transaction() {
    Session s;
    const auto &f = s.flow;
    CHECK(s.submit(u"x") && s.open(3) && f.screen() == S::settings);
    CHECK(s.key(K::left) && f.brightness() == 90);
    CHECK(s.key(K::commands) && f.settings_status() == SettingsStatus::failed);
    CHECK(s.store.writes == 1 && s.store.saved == SettingsStore::encode(s.initial));
    CHECK(s.store.screen == S::settings && f.header_notice() == HeaderNotice::none);
    const auto rejected = s.store.attempted;
    s.store.accept = true;
    CHECK(s.key(K::commands) && s.store.saved == rejected && s.store.writes == 2);
    CHECK(s.store.notice == HeaderNotice::none &&
          f.header_notice() == HeaderNotice::settings_saved);
    CHECK(s.key(K::commands) && s.store.writes == 2);
    CHECK(s.key(K::left) && f.brightness() == 80);
    CHECK(s.open(static_cast<int>(SettingsRow::keyboard_test)));
    CHECK(s.key(K::quick_lock) && f.screen() == S::keyboard_test && f.test_key_count() == 1);
    CHECK(s.key(K::escape) && f.test_key_count() == 0);
    // The same key elsewhere discards only the preview and returns to the menu on unlock.
    CHECK(s.key(K::quick_lock) && f.screen() == S::lock && f.brightness() == 90);
    CHECK(s.submit(u"x") && f.screen() == S::menu && s.store.writes == 2);
    return true;
}

bool app_timeout() {
    Session s;
    const auto &f = s.flow;
    CHECK(s.submit(u"x") && s.open(2) && f.screen() == S::apps);
    CHECK(s.key(K::commands) && f.apps().favorite_save_failed());
    CHECK(!s.store.published && !f.apps().favorite(AppId::calculator));
    s.store.accept = true;
    CHECK(s.key(K::commands) && s.store.writes == 2 && s.store.screen == S::apps);
    CHECK(!s.store.published && f.apps().favorite(AppId::calculator));
    CHECK(s.key(K::enter) && f.app_lifecycle().foreground(AppId::calculator));
    now_ms += auto_lock_ms(AutoLock::minute1);
    // An expiring session consumes Escape before the app can close.
    CHECK(s.key(K::escape) && f.screen() == S::lock);
    CHECK(f.app_lifecycle().state() == AppState::suspended &&
          f.app_lifecycle().last_exit() == AppExit::none);
    CHECK(s.submit(u"x") && f.screen() == S::app_tool && f.app_lifecycle().foreground());
    CHECK(s.key(K::escape) && f.screen() == S::apps &&
          f.app_lifecycle().last_exit() == AppExit::returned);
    now_ms += auto_lock_ms(AutoLock::minute1);
    CHECK(s.key(K::commands) && f.screen() == S::lock && s.store.writes == 2);
    CHECK(s.submit(u"x") && f.screen() == S::apps && f.apps().favorite(AppId::calculator));
    return true;
}

bool draft_and_return() {
    Session s;
    const auto &f = s.flow;
    CHECK(s.submit(u"x") && s.key(K::enter) && s.submit(u"edit /sd/docs/nota.txt"));
    CHECK(f.screen() == S::editor && s.flow.type(u'Z') && s.key(K::escape));
    CHECK(f.editor().mode() == TextEditor::Mode::confirm_exit);
    CHECK(s.key(K::quick_lock) && f.screen() == S::lock && s.submit(u"x"));
    CHECK(f.screen() == S::editor && f.editor().mode() == TextEditor::Mode::confirm_exit);
    CHECK(s.key(K::enter) && f.editor().dirty() && f.editor().content().front() == 'Z');
    CHECK(s.key(K::escape) && s.key(K::escape) && f.screen() == S::terminal);
    CHECK(s.key(K::commands) && f.shell().palette_active());
    CHECK(s.key(K::escape) && f.screen() == S::terminal && !f.shell().palette_active());
    CHECK(s.key(K::escape) && f.screen() == S::menu && s.store.writes == 0);
    return true;
}
} // namespace

int main() { return settings_transaction() && app_timeout() && draft_and_return() ? 0 : 1; }
