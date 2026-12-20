#include "basalt/lock_flow.hpp"

#include <iostream>

namespace {

bool verify(const void *context, std::u16string_view input) noexcept {
    return input == *static_cast<const std::u16string_view *>(context);
}

class FakeSettings final : public basalt::SettingsStore {
  public:
    Record record{};
    bool present = false, fail = false;
    int writes = 0;
    bool read(Record &out) noexcept override {
        if (!present) return false;
        out = record;
        return true;
    }
    bool write(const Record &next) noexcept override {
        ++writes;
        if (fail) return false;
        record = next;
        present = true;
        return true;
    }
};

class FakeHistory final : public basalt::HistoryStore {
  public:
    Record record{};
    bool present = false, fail = false;
    int writes = 0, erases = 0;
    Read read(Record &result) noexcept override {
        if (fail) return Read::io;
        if (!present) return Read::missing;
        result = record;
        return Read::ready;
    }
    bool write(const Record &next) noexcept override {
        if (fail) return false;
        record = next;
        present = true;
        ++writes;
        return true;
    }
    bool erase() noexcept override {
        if (fail) return false;
        record = {};
        present = false;
        ++erases;
        return true;
    }
};

std::uint64_t clock_ms = 0;
std::uint64_t mock_clock() noexcept { return clock_ms; }

bool check_security_settings() {
    using namespace basalt;
    struct Keys { std::u16string_view current; int writes = 0; bool fail = false; };
    Keys keys{u"Example9-Only"};
    auto verify_key = [](const void *ctx, std::u16string_view value) noexcept {
        return static_cast<const Keys *>(ctx)->current == value;
    };
    auto change = [](void *ctx, std::u16string_view old, std::u16string_view next) noexcept {
        auto &keys = *static_cast<Keys *>(ctx);
        if (old != keys.current || next != u"Another0-Key") return CredentialChange::denied;
        if (keys.fail) return CredentialChange::io;
        ++keys.writes;
        keys.current = u"Another0-Key";
        return CredentialChange::saved;
    };
    const auto run = [](LockFlow &f, std::u16string_view input) {
        for (auto c : input) if (!f.type(c)) return false;
        return f.press(LockKey::enter);
    };
    FakeSettings settings;
    LockFlow flow(verify_key, &keys);
    flow.set_clocks(mock_clock, nullptr);
    flow.set_change_key(change, &keys);
    flow.load_settings(settings);
    clock_ms = 100;
    using K = LockKey;
    using S = LockScreen;
    if (!run(flow, keys.current) || !flow.open_security_settings() || !flow.press(K::right) ||
        flow.auto_lock() != AutoLock::minute1 || !flow.press(K::commands) ||
        !flow.press(K::down) || !flow.press(K::enter) || flow.screen() != S::change_key) return false;
    if (!run(flow, u"wrong") || !run(flow, u"short") || flow.security_notice() != SecurityNotice::weak ||
        !run(flow, u"Another0-Key") || !run(flow, u"Another0-Kez") ||
        flow.security_notice() != SecurityNotice::mismatch || keys.writes) return false;
    if (!run(flow, u"Another0-Key") || !run(flow, u"Another0-Key") ||
        flow.security_notice() != SecurityNotice::denied || flow.key_change_length() || keys.writes) return false;
    keys.fail = true;
    if (!run(flow, keys.current) || !run(flow, u"Another0-Key") || !run(flow, u"Another0-Key") ||
        flow.security_notice() != SecurityNotice::io || keys.writes) return false;
    keys.fail = false;
    if (!run(flow, keys.current) || !run(flow, u"Another0-Key") || !run(flow, u"Another0-Key") ||
        flow.screen() != S::security_settings || keys.writes != 1 || flow.key_change_length() ||
        !flow.press(K::escape) || !flow.press(K::escape) || !flow.press(K::enter) ||
        flow.screen() != S::terminal || !flow.type(u'x')) return false;
    clock_ms = 60099;
    if (flow.poll_auto_lock()) return false;
    clock_ms = 60100;
    if (!flow.poll_auto_lock() || flow.screen() != S::lock || flow.password_length() ||
        !run(flow, u"Example9-Only") || flow.screen() != S::lock ||
        !run(flow, keys.current) || flow.screen() != S::terminal ||
        std::string_view(flow.shell().input()) != "x") return false;
    LockFlow restarted(verify_key, &keys);
    restarted.load_settings(settings);
    return restarted.auto_lock() == AutoLock::minute1;
}

bool check_unlock_destination() {
    using namespace basalt;
    using K = LockKey;
    using S = LockScreen;
    const std::u16string_view pin = u"test";
    FakeSettings store;
    SettingsValues base{};
    base.brightness = 40;
    base.accent = 2;
    base.terminal_start = TerminalStart::sd;
    base.reading_font = ReadingFont::large;
    base.auto_lock = AutoLock::minute1;
    store.record = SettingsStore::encode(base);
    // Old records keep appearance and use the main menu without writing.
    store.record[4] = 6;
    store.present = true;
    const auto enter = [](LockFlow &f, std::u16string_view keys) {
        for (auto c : keys) if (!f.type(c)) return false;
        return f.press(K::enter);
    };
    const auto open_destination = [](LockFlow &f) {
        while (f.selection() != 3) if (!f.press(K::down)) return false;
        if (!f.press(K::enter) || f.screen() != S::settings) return false;
        while (f.settings_selection() != static_cast<int>(SettingsRow::unlock_destination))
            if (!f.press(K::up)) return false;
        return true;
    };
    LockFlow flow(verify, &pin, Card{true});
    flow.load_settings(store);
    if (!enter(flow, pin) || flow.screen() != S::menu || flow.brightness() != 40 ||
        flow.accent_index() != 2 || flow.reading_font() != ReadingFont::large ||
        !open_destination(flow) || !flow.press(K::right) ||
        flow.unlock_destination() != UnlockDestination::terminal ||
        !flow.press(K::escape) || flow.unlock_destination() != UnlockDestination::menu || store.writes)
        return false;

    if (!open_destination(flow) || !flow.press(K::right) || !flow.press(K::commands) ||
        !flow.press(K::escape) || !flow.press(K::escape)) return false;
    LockFlow terminal(verify, &pin, Card{true});
    terminal.load_settings(store);
    if (terminal.screen() != S::lock || terminal.press(K::escape) ||
        !enter(terminal, u"wrong") || terminal.screen() != S::lock || !terminal.invalid() ||
        !enter(terminal, pin) || terminal.screen() != S::terminal ||
        std::string_view(terminal.shell().cwd()) != "/sd" || !terminal.press(K::escape) ||
        terminal.screen() != S::menu || terminal.selection() != 0 ||
        !open_destination(terminal) || !terminal.press(K::right) || !terminal.press(K::commands))
        return false;

    LockFlow apps(verify, &pin, Card{false});
    apps.set_clocks(mock_clock, nullptr);
    apps.load_settings(store);
    clock_ms = 100;
    if (!enter(apps, u"wrong") || apps.screen() != S::lock ||
        !enter(apps, pin) || apps.screen() != S::apps || apps.apps().selection() != 0 ||
        !apps.press(K::escape) || apps.screen() != S::menu || apps.selection() != 2 ||
        !apps.press(K::up) || !apps.press(K::up) || !apps.press(K::enter) ||
        apps.screen() != S::terminal || std::string_view(apps.shell().cwd()) != "/" ||
        !apps.type(u'x')) return false;
    clock_ms = 60100;
    if (!apps.poll_auto_lock() || apps.screen() != S::lock ||
        !enter(apps, pin) || apps.screen() != S::terminal ||
        std::string_view(apps.shell().input()) != "x") return false;

    if (store.writes != 2 || store.record[4] != 7) return false;
    store.record[14] = 255;
    LockFlow damaged(verify, &pin);
    damaged.load_settings(store);
    return enter(damaged, pin) && damaged.screen() == S::menu && store.writes == 2;
}

bool check_reading_font() {
    using namespace basalt;
    using K = LockKey;
    using S = LockScreen;
    const std::u16string_view pin = u"test";
    FakeSettings store;
    // Load the previous format and preserve brightness and accent.
    store.record = SettingsStore::encode({40, 2});
    store.record[4] = 5;
    store.present = true;
    LockFlow flow(verify, &pin);
    flow.load_settings(store);
    const auto open_font = [](LockFlow &f) {
        while (f.selection() != 3) if (!f.press(K::down)) return false;
        return f.press(K::enter) && f.press(K::up) && f.press(K::up) &&
               f.press(K::enter) && f.screen() == S::terminal_settings &&
               f.press(K::down) && f.press(K::down) && f.terminal_settings_selection() == 2;
    };
    for (auto c : pin) if (!flow.type(c)) return false;
    if (!flow.press(K::enter) || flow.reading_font() != ReadingFont::compact ||
        !open_font(flow) || !flow.press(K::right) || flow.reading_font() != ReadingFont::large ||
        !flow.press(K::escape) || !flow.press(K::escape) || store.writes ||
        flow.reading_font() != ReadingFont::compact) return false;
    if (!open_font(flow) || !flow.press(K::right) || !flow.press(K::commands) ||
        !flow.press(K::left) || !flow.press(K::escape) || !flow.press(K::escape) ||
        flow.reading_font() != ReadingFont::large || store.writes != 1) return false;
    LockFlow reboot(verify, &pin);
    reboot.load_settings(store);
    if (reboot.reading_font() != ReadingFont::large || reboot.brightness() != 40 ||
        reboot.accent_index() != 2 || store.record[4] != 7) return false;
    for (auto c : pin) if (!reboot.type(c)) return false;
    if (!reboot.press(K::enter) || !open_font(reboot) || !reboot.press(K::left) ||
        !reboot.press(K::commands)) return false;
    flow.load_settings(store);
    return flow.reading_font() == ReadingFont::compact && store.writes == 2;
}

bool check_terminal_settings() {
    using namespace basalt;
    const std::u16string_view password = u"test";
    FakeSettings settings;
    FakeHistory history;
    const auto run = [](LockFlow &f, std::u16string_view input) {
        for (auto c : input) if (!f.type(c)) return false;
        return f.press(LockKey::enter);
    };
    const auto open_settings = [](LockFlow &f) {
        for (int i = 0; i < 8 && f.selection() != 3; ++i) f.press(LockKey::down);
        return f.selection() == 3 && f.press(LockKey::enter) && f.press(LockKey::up) &&
               f.press(LockKey::up) && f.press(LockKey::enter) && f.screen() == LockScreen::terminal_settings;
    };
    const auto open_terminal = [](LockFlow &f) {
        for (int i = 0; i < 8 && f.selection(); ++i) f.press(LockKey::up);
        return f.selection() == 0 && f.press(LockKey::enter) && f.screen() == LockScreen::terminal;
    };
    LockFlow flow(verify, &password, Card{}, false, nullptr, nullptr, &history);
    flow.load_settings(settings);
    if (!run(flow, password) || !open_settings(flow) || !flow.press(LockKey::right) ||
        flow.terminal_start() != TerminalStart::sd || !flow.press(LockKey::down) ||
        !flow.press(LockKey::right) || !flow.keep_history() ||
        !flow.press(LockKey::escape) || !flow.press(LockKey::escape) ||
        flow.terminal_start() != TerminalStart::home || flow.keep_history() || settings.writes ||
        !open_terminal(flow) || std::string_view(flow.shell().cwd()) != "/" ||
        !run(flow, u"pwd") || history.writes || !run(flow, u"exit")) return false;

    if (!open_settings(flow) || !flow.press(LockKey::right) || !flow.press(LockKey::down) ||
        !flow.press(LockKey::right) || !flow.press(LockKey::commands) || settings.writes != 1 ||
        !flow.press(LockKey::escape) || !flow.press(LockKey::escape) ||
        !open_terminal(flow) || std::string_view(flow.shell().cwd()) != "/sd" ||
        !run(flow, u"pwd") || history.writes != 1 ||
        !run(flow, u"ls /sd/docs") || !run(flow, u"echo private") || history.writes != 1 ||
        !run(flow, u"exit")) return false;

    LockFlow rebooted(verify, &password, Card{false}, false, nullptr, nullptr, &history);
    rebooted.load_settings(settings);
    if (!run(rebooted, password) || !open_terminal(rebooted) ||
        std::string_view(rebooted.shell().cwd()) != "/" ||
        rebooted.shell().output() != ShellOutput::welcome || !rebooted.press(LockKey::up) ||
        std::string_view(rebooted.shell().input()) != "pwd" ||
        !rebooted.press(LockKey::escape) || !open_settings(rebooted) ||
        !rebooted.press(LockKey::up) || !rebooted.press(LockKey::enter) ||
        rebooted.history_notice() != HistoryNotice::confirm || !rebooted.press(LockKey::escape) ||
        history.erases || !rebooted.press(LockKey::enter)) return false;
    history.fail = true;
    if (!rebooted.press(LockKey::enter) || rebooted.history_notice() != HistoryNotice::error ||
        !history.present || history.erases) return false;
    history.fail = false;
    if (!rebooted.press(LockKey::enter) || !rebooted.press(LockKey::enter) ||
        rebooted.history_notice() != HistoryNotice::erased || history.present || history.erases != 1) return false;

    if (!open_settings(flow) || !flow.press(LockKey::right) || flow.terminal_start() != TerminalStart::last ||
        !flow.press(LockKey::commands) || !flow.press(LockKey::escape) || !flow.press(LockKey::escape) ||
        !open_terminal(flow) || !run(flow, u"cd /sd/docs") || !run(flow, u"exit") ||
        !open_terminal(flow) || std::string_view(flow.shell().cwd()) != "/sd/docs" ||
        !run(flow, u"lock") || !run(flow, password) || !open_terminal(flow) ||
        std::string_view(flow.shell().cwd()) != "/") return false;
    return true;
}

bool check_settings() {
    using namespace basalt;
    const std::u16string_view password = u"test";
    FakeSettings store;
    const auto login = [&](LockFlow &f) {
        for (auto c : password) f.type(c);
        return f.press(LockKey::enter) && f.screen() == LockScreen::menu;
    };
    const auto open = [&](LockFlow &f) {
        for (int i = 0; i < 8 && f.selection() != 3; ++i) f.press(LockKey::down);
        return f.selection() == 3 && f.press(LockKey::enter) && f.screen() == LockScreen::settings;
    };
    LockFlow flow(verify, &password, Card{false});
    flow.load_settings(store);
    if (!login(flow) || !open(flow) || flow.files().available() ||
        flow.settings_selection() != 0 || flow.type(u'x') || flow.press(LockKey::right)) return false;
    for (int i = 0; i < 9; ++i)
        if (!flow.press(LockKey::left) || flow.brightness() != 90 - i * 10) return false;
    if (flow.press(LockKey::left) || !flow.press(LockKey::down) || !flow.press(LockKey::left) ||
        flow.accent_index() != 3 || !flow.press(LockKey::right) || flow.accent_index() != 0 ||
        !flow.press(LockKey::right) || flow.accent_index() != 1 ||
        flow.appearance().theme != Theme::basalto || flow.settings_status() != SettingsStatus::dirty) return false;

    // Visiting Information must not discard the preview or save it.
    if (!flow.press(LockKey::down) || !flow.press(LockKey::enter) ||
        flow.screen() != LockScreen::system_info || flow.press(LockKey::commands) ||
        !flow.press(LockKey::enter) || flow.screen() != LockScreen::monitor || !flow.monitor().active() ||
        !flow.poll_monitor(0) || std::string_view(flow.monitor().value(1)) != "No disponible" ||
        !flow.press(LockKey::right) || flow.monitor().page() != 1 ||
        std::string_view(flow.monitor().value(1)) != "No disponible" ||
        !flow.press(LockKey::escape) || flow.screen() != LockScreen::system_info ||
        flow.monitor().active() || flow.poll_monitor(5000) ||
        !flow.press(LockKey::escape) || flow.settings_selection() != 2 ||
        flow.brightness() != 10 || flow.accent_index() != 1 || store.writes) return false;
    if (!flow.press(LockKey::escape) || flow.brightness() != 100 || flow.accent_index() != 0 ||
        store.writes || !open(flow)) return false;

    // Save as a single transaction. Repeating Save does not rewrite it.
    if (!flow.press(LockKey::left) || !flow.press(LockKey::down) || !flow.press(LockKey::left) ||
        !flow.press(LockKey::commands) || flow.settings_status() != SettingsStatus::saved ||
        !flow.press(LockKey::commands) || store.writes != 1) return false;
    if (!flow.press(LockKey::left) || flow.accent_index() != 2 ||
        !flow.press(LockKey::escape) || flow.accent_index() != 3 || flow.brightness() != 90) return false;

    LockFlow rebooted(verify, &password, Card{false});
    rebooted.load_settings(store);
    if (rebooted.screen() != LockScreen::lock || rebooted.accent_index() != 3 ||
        rebooted.brightness() != 90 || !login(rebooted) || !open(rebooted)) return false;

    // An I/O failure leaves the unsaved preview visible, then Esc rolls it back.
    store.fail = true;
    for (int i = 0; i < settings_row_count - 3; ++i) if (!rebooted.press(LockKey::up)) return false;
    if (rebooted.settings_selection() != 3 ||
        !rebooted.press(LockKey::enter) || rebooted.brightness() != 100 ||
        rebooted.accent_index() != 0 || !rebooted.press(LockKey::commands) ||
        rebooted.settings_status() != SettingsStatus::failed ||
        !rebooted.press(LockKey::escape) || rebooted.brightness() != 90 ||
        rebooted.accent_index() != 3 || store.writes != 2) return false;
    LockFlow recovered(verify, &password);
    recovered.load_settings(store);
    if (recovered.brightness() != 90 || recovered.accent_index() != 3) return false;

    store.fail = false;
    if (!open(rebooted)) return false;
    for (int i = 0; i < settings_row_count - 3; ++i) if (!rebooted.press(LockKey::up)) return false;
    if (!rebooted.press(LockKey::enter) || !rebooted.press(LockKey::commands)) return false;
    recovered.load_settings(store);
    if (recovered.brightness() != 100 || recovered.accent_index() != 0 || store.writes != 3) return false;

    // Existing v1 records still load the saved color and brightness without rewriting.
    store.record = {'B', 'S', 'E', 'T', 1, 50, 2};
    recovered.load_settings(store);
    if (recovered.brightness() != 50 || recovered.accent_index() != 2 ||
        recovered.display_timeout() != DisplayTimeout::never || !recovered.dim_before_off() ||
        store.writes != 3 || !login(recovered) || !open(recovered)) return false;
    const auto set_idle = [](LockFlow &f) {
        for (int i = 0; i < 4; ++i) if (!f.press(LockKey::down)) return false;
        return f.press(LockKey::right) && f.display_timeout() == DisplayTimeout::seconds30 &&
               f.press(LockKey::down) && f.press(LockKey::left) && !f.dim_before_off();
    };
    if (!set_idle(recovered) || !recovered.press(LockKey::escape) ||
        recovered.display_timeout() != DisplayTimeout::never || !recovered.dim_before_off() ||
        !open(recovered) || !set_idle(recovered) || !recovered.press(LockKey::commands) ||
        store.writes != 4) return false;
    LockFlow saved_idle(verify, &password);
    saved_idle.load_settings(store);
    if (saved_idle.display_timeout() != DisplayTimeout::seconds30 ||
        saved_idle.dim_before_off() || saved_idle.brightness() != 50 || saved_idle.accent_index() != 2) return false;

    // v2 documents carry the idle setting but no keyboard preference.
    auto v2 = store.record;
    v2[4] = 2;
    SettingsValues migrated{};
    if (!SettingsStore::decode(v2, migrated) || migrated.display_timeout != DisplayTimeout::seconds30 ||
        migrated.key_repeat != KeyRepeatMode::normal) return false;
    if (!login(saved_idle) || !open(saved_idle)) return false;
    while (saved_idle.settings_selection() != static_cast<int>(SettingsRow::repeat))
        if (!saved_idle.press(LockKey::down)) return false;
    if (!saved_idle.press(LockKey::right) ||
        saved_idle.key_repeat_mode() != KeyRepeatMode::fast ||
        !saved_idle.press(LockKey::down) || !saved_idle.press(LockKey::enter) ||
        saved_idle.screen() != LockScreen::keyboard_test || !saved_idle.type(u'q') ||
        std::string_view(saved_idle.last_test_key()) != "q" ||
        !saved_idle.press(LockKey::commands) || std::string_view(saved_idle.last_test_key()) != "Fn+2 / F2" ||
        saved_idle.test_key_count() != 2 || store.writes != 4 ||
        !saved_idle.press(LockKey::escape) || saved_idle.test_key_count() ||
        !saved_idle.press(LockKey::commands) || !saved_idle.press(LockKey::escape) ||
        store.writes != 5) return false;
    LockFlow saved_keyboard(verify, &password);
    saved_keyboard.load_settings(store);
    if (saved_keyboard.key_repeat_mode() != KeyRepeatMode::fast ||
        saved_keyboard.display_timeout() != DisplayTimeout::seconds30) return false;
    for (int invalid : {4, 5, 6, 7, 8, 9, 10, 11, 12, 13}) {
        store.record = SettingsStore::encode({40, 2});
        store.record[invalid] = 255;
        LockFlow corrupt(verify, &password);
        corrupt.load_settings(store);
        if (corrupt.brightness() != 100 || corrupt.accent_index() != 0 ||
            !login(corrupt) || store.writes != 5) return false;
    }
    return true;
}

bool check_flow() {
    using namespace basalt;
    const std::u16string_view password = u"test";
    LockFlow flow(verify, &password);
    if (flow.screen() != LockScreen::lock || flow.press(LockKey::escape)) {
        return false;
    }
    for (std::size_t index = 0; index < LockInput::capacity; ++index) {
        if (!flow.type(u'x')) {
            return false;
        }
    }
    if (flow.type(u'x') || flow.password_length() != static_cast<int>(LockInput::capacity) ||
        !flow.press(LockKey::enter) || !flow.invalid() || flow.password_length() ||
        flow.screen() != LockScreen::lock) {
        return false;
    }
    for (char16_t code : password) {
        flow.type(code);
    }
    if (flow.invalid() || !flow.type(u'x') || !flow.press(LockKey::backspace) ||
        !flow.press(LockKey::enter) || flow.screen() != LockScreen::menu ||
        flow.password_length() || flow.selection() != 0 || flow.type(u'x')) {
        return false;
    }
    if (flow.press(LockKey::left) || flow.press(LockKey::right) ||
        !flow.press(LockKey::up) || flow.selection() != 7 ||
        !flow.press(LockKey::down) || flow.selection() != 0) {
        return false;
    }
    for (int item = 1; item <= 7; ++item) {
        if (!flow.press(LockKey::down) || flow.selection() != item) return false;
    }
    if (!flow.press(LockKey::enter) || flow.screen() != LockScreen::unavailable ||
        flow.press(LockKey::up) || !flow.press(LockKey::escape) ||
        flow.screen() != LockScreen::menu || flow.selection() != 7 ||
        !flow.press(LockKey::up) || flow.selection() != 6 ||
        !flow.press(LockKey::escape) || flow.screen() != LockScreen::lock) {
        return false;
    }
    flow.press(LockKey::enter);
    if (!flow.invalid() || flow.screen() != LockScreen::lock) {
        return false;
    }
    LockFlow closed(nullptr, nullptr);
    closed.type(u'x');
    closed.press(LockKey::enter);
    return closed.invalid() && closed.screen() == LockScreen::lock;
}

} // namespace

int main() {
    if (!check_flow() || !check_settings() || !check_terminal_settings() || !check_reading_font() || !check_unlock_destination() || !check_security_settings()) {
        std::cerr << "Lock flow state or input invariant failed\n";
        return 1;
    }
    return 0;
}
