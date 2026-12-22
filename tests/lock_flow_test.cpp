#include "basalt/lock_flow.hpp"

#include <algorithm>
#include <iostream>

namespace {

bool verify(const void *context, std::u16string_view input) noexcept {
    return input == *static_cast<const std::u16string_view *>(context);
}

class FakeSettings final : public basalt::SettingsStore {
  public:
    Record record{};
    bool present = false, fail = false;
    Read failure = Read::ready;
    int writes = 0;
    Read read(Record &out) noexcept override {
        if (failure != Read::ready) return failure;
        if (!present) return Read::missing;
        out = record;
        return Read::ready;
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

bool check_quick_lock() {
    using namespace basalt;
    using K = LockKey;
    using S = LockScreen;
    const std::u16string_view pin = u"Test-9";
    FakeSettings settings;
    SettingsValues base{};
    base.unlock_destination = UnlockDestination::terminal;
    settings.record = SettingsStore::encode(base);
    std::fill(settings.record.end() - 4, settings.record.end(), 0);
    settings.record[4] = 7; // v7 expects byte 15 to remain zero.
    settings.present = true;
    const auto enter = [](LockFlow &flow, std::u16string_view input) {
        for (auto c : input) if (!flow.type(c)) return false;
        return flow.press(K::enter);
    };
    const auto quick_row = [](LockFlow &flow) {
        return flow.open_security_settings() && flow.press(K::up) && flow.security_selection() == 2;
    };

    LockFlow flow(verify, &pin);
    flow.load_settings(settings);
    if (!enter(flow, pin) || flow.quick_lock() || flow.press(K::quick_lock) ||
        flow.screen() != S::terminal || !flow.press(K::escape) || !quick_row(flow) ||
        !flow.press(K::right) || !flow.quick_lock() || flow.press(K::quick_lock) ||
        !flow.press(K::escape) || !flow.press(K::escape) || flow.quick_lock() || settings.writes)
        return false;
    if (!quick_row(flow) || !flow.press(K::right)) return false;
    settings.fail = true;
    if (!flow.press(K::commands) || flow.settings_status() != SettingsStatus::failed ||
        flow.press(K::quick_lock) || settings.record[4] != 7) return false;
    settings.fail = false;
    if (!flow.press(K::commands) || settings.record[4] != SettingsStore::version || settings.record[15] != 1 ||
        !flow.press(K::escape) || !flow.press(K::escape)) return false;

    LockFlow restarted(verify, &pin);
    restarted.load_settings(settings);
    if (restarted.press(K::quick_lock) || !restarted.quick_lock() || !enter(restarted, pin) ||
        restarted.screen() != S::terminal || !restarted.type(u'9') || !restarted.press(K::quick_lock) ||
        restarted.screen() != S::lock || restarted.password_length() ||
        restarted.press(K::quick_lock) || !restarted.press(K::enter) || !enter(restarted, u"wrong") ||
        restarted.screen() != S::lock || !enter(restarted, pin) || restarted.screen() != S::terminal ||
        std::string_view(restarted.shell().input()) != "9") return false;

    // A quick lock returns to Apps, not the configured terminal landing screen.
    if (!restarted.press(K::escape) || !restarted.press(K::down) || !restarted.press(K::down) ||
        !restarted.press(K::enter) || restarted.screen() != S::apps ||
        !restarted.press(K::quick_lock) || !enter(restarted, pin) || restarted.screen() != S::apps)
        return false;
    // Uncommitted disabling cannot disarm the shortcut; exit drops the draft.
    if (!restarted.press(K::escape) || !quick_row(restarted) || !restarted.press(K::left) ||
        restarted.quick_lock() || !restarted.press(K::quick_lock) || !enter(restarted, pin) ||
        restarted.screen() != S::menu || !restarted.quick_lock()) return false;
    // A quick lock cancels destructive confirmations and writes nothing.
    const auto system = [](LockFlow &f) {
        while (f.selection() != 3) if (!f.press(K::down)) return false;
        if (!f.press(K::enter) || f.screen() != S::settings) return false;
        while (f.settings_selection() != static_cast<int>(SettingsRow::information))
            if (!f.press(K::down)) return false;
        return f.press(K::enter) && f.screen() == S::system_info;
    };
    const int writes = settings.writes;
    if (!system(restarted) || !restarted.press(K::commands) ||
        restarted.reset_settings_notice() != ResetSettingsNotice::confirm ||
        !restarted.press(K::quick_lock) ||
        restarted.reset_settings_notice() != ResetSettingsNotice::none ||
        !enter(restarted, pin) || !system(restarted) || settings.writes != writes ||
        !restarted.press(K::commands) || !restarted.press(K::enter) ||
        restarted.quick_lock() || restarted.press(K::quick_lock) ||
        settings.record[15] != 0 || settings.writes != writes + 1) return false;
    settings.record[15] = 2;
    LockFlow damaged(verify, &pin);
    damaged.load_settings(settings);
    return !damaged.quick_lock() && enter(damaged, pin) && damaged.screen() == S::recovery &&
           damaged.recovery_fault() == RecoveryFault::settings_invalid;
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
    std::fill(store.record.end() - 4, store.record.end(), 0);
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

    if (store.writes != 2 || store.record[4] != SettingsStore::version) return false;
    store.record[14] = 255;
    LockFlow damaged(verify, &pin);
    damaged.load_settings(store);
    return enter(damaged, pin) && damaged.screen() == S::recovery &&
           damaged.recovery_fault() == RecoveryFault::settings_invalid && store.writes == 2;
}

bool check_reading_font() {
    using namespace basalt;
    using K = LockKey;
    using S = LockScreen;
    const std::u16string_view pin = u"test";
    FakeSettings store;
    // Load the previous format and preserve brightness and accent.
    store.record = SettingsStore::encode({40, 2});
    std::fill(store.record.end() - 4, store.record.end(), 0);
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
        reboot.accent_index() != 2 || store.record[4] != SettingsStore::version) return false;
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


bool check_reset_settings() {
    using namespace basalt;
    using K = LockKey;
    using S = LockScreen;
    using N = ResetSettingsNotice;
    const std::u16string_view pin = u"Example9-Only";
    FakeSettings settings;
    FakeHistory history;
    SettingsValues original;
    original.brightness = 40;
    original.accent = 2;
    original.display_timeout = DisplayTimeout::seconds30;
    original.dim_before_off = false;
    original.key_repeat = KeyRepeatMode::fast;
    original.terminal_start = TerminalStart::sd;
    original.keep_history = true;
    original.auto_lock = AutoLock::minute1;
    original.reading_font = ReadingFont::large;
    original.unlock_destination = UnlockDestination::terminal;
    const auto expected = SettingsStore::encode(original);
    settings.record = expected;
    settings.present = true;
    struct CardSentinel final : Card::Provider {
        int writes = 0;
        bool mounted() const noexcept override { return true; }
        Card::Error stat(const char *, Card::Info &info) const noexcept override {
            info = {true, 0};
            return Card::Error::none;
        }
        Card::Error list(const char *, Card::Visit, void *) const noexcept override { return Card::Error::none; }
        Card::Error read(const char *, std::uint64_t, char *, std::size_t,
                         std::size_t &) const noexcept override { return Card::Error::io; }
        Card::Error space(Card::Space &) const noexcept override { return Card::Error::none; }
        Card::Error mutate(Card::Write, const char *, const char *) noexcept override {
            ++writes;
            return Card::Error::read_only;
        }
        Card::Error append_note(std::string_view) noexcept override {
            ++writes;
            return Card::Error::read_only;
        }
        Card::Error replace_text(const char *, std::string_view) noexcept override {
            ++writes;
            return Card::Error::read_only;
        }
    } card;
    const auto enter = [](LockFlow &f, std::u16string_view chars) {
        for (auto c : chars) if (!f.type(c)) return false;
        return f.press(K::enter);
    };
    const auto open_settings = [](LockFlow &f) {
        while (f.selection() != 3) if (!f.press(K::down)) return false;
        return f.press(K::enter) && f.screen() == S::settings;
    };
    const auto open_system = [](LockFlow &f) {
        while (f.settings_selection() != static_cast<int>(SettingsRow::information))
            if (!f.press(K::down)) return false;
        return f.press(K::enter) && f.screen() == S::system_info;
    };
    int pin_changes = 0;
    LockFlow flow(verify, &pin, Card{card}, false, nullptr, nullptr, &history);
    flow.set_clocks(mock_clock, nullptr);
    flow.set_change_key([](void *ctx, std::u16string_view, std::u16string_view) noexcept {
        ++*static_cast<int *>(ctx);
        return CredentialChange::denied;
    }, &pin_changes);
    clock_ms = 100;
    flow.load_settings(settings);
    if (!enter(flow, pin) || flow.screen() != S::terminal || !enter(flow, u"pwd") ||
        !enter(flow, u"exit") || !history.present || history.writes != 1 || !open_settings(flow))
        return false;
    const auto saved_history = history.record;
    // The old appearance shortcut must neither reset other preferences nor write immediately.
    while (flow.settings_selection() != static_cast<int>(SettingsRow::restore))
        if (!flow.press(K::down)) return false;
    if (!flow.press(K::enter) || flow.brightness() != 100 || flow.accent_index() != 0 ||
        !flow.keep_history() || flow.auto_lock() != original.auto_lock ||
        flow.unlock_destination() != original.unlock_destination || settings.writes ||
        !flow.press(K::escape) || !open_settings(flow) || !flow.press(K::right) ||
        flow.brightness() != 50 || !open_system(flow) || !flow.press(K::commands) ||
        flow.reset_settings_notice() != N::confirm || flow.press(K::commands) ||
        !flow.press(K::escape) || flow.screen() != S::system_info ||
        flow.reset_settings_notice() != N::none || flow.brightness() != 50 || settings.writes)
        return false;
    // A failed write must preserve both the preview and the last durable values.
    settings.fail = true;
    if (!flow.press(K::commands) || !flow.press(K::enter) ||
        flow.reset_settings_notice() != N::failed || flow.brightness() != 50 ||
        settings.record != expected || settings.writes != 1 ||
        !flow.press(K::escape) || !flow.press(K::escape) || flow.brightness() != 40)
        return false;
    settings.fail = false;
    // An unattended confirmation goes away at the normal lock boundary.
    if (!open_settings(flow) || !open_system(flow) || !flow.press(K::commands)) return false;
    clock_ms = 60100;
    if (!flow.poll_auto_lock() || flow.screen() != S::lock || !enter(flow, pin) ||
        flow.screen() != S::menu || !open_settings(flow) || !open_system(flow) ||
        flow.reset_settings_notice() != N::none || settings.writes != 1)
        return false;
    // Only confirmed success updates defaults and the Esc rollback point.
    if (!flow.press(K::commands) || !flow.press(K::enter) ||
        flow.reset_settings_notice() != N::restored || flow.settings_status() != SettingsStatus::saved ||
        settings.writes != 2 || settings.record != SettingsStore::encode({}) ||
        !flow.press(K::escape) || !flow.press(K::escape) ||
        flow.brightness() != 100 || flow.keep_history() || flow.auto_lock() != AutoLock::never)
        return false;
    LockFlow rebooted(verify, &pin, Card{card}, false, nullptr, nullptr, &history);
    rebooted.load_settings(settings);
    if (!enter(rebooted, u"wrong") || rebooted.screen() != S::lock ||
        !enter(rebooted, pin) || rebooted.screen() != S::menu ||
        rebooted.reading_font() != ReadingFont::compact || rebooted.keep_history() ||
        !rebooted.press(K::enter) || rebooted.screen() != S::terminal || !enter(rebooted, u"ls"))
        return false;
    clock_ms = 0;
    return history.writes == 1 && history.erases == 0 && history.present &&
           history.record == saved_history && !card.writes && !pin_changes;
}


bool check_recovery() {
    using namespace basalt;
    using K = LockKey;
    using S = LockScreen;
    using N = ResetSettingsNotice;
    const std::u16string_view pin = u"Example9-Only";
    const auto enter = [](LockFlow &f, std::u16string_view chars) {
        for (auto c : chars) if (!f.type(c)) return false;
        return f.press(K::enter);
    };
    FakeSettings settings;
    FakeHistory history;
    LockFlow first(verify, &pin, Card{}, false, nullptr, nullptr, &history);
    first.load_settings(settings);
    if (!enter(first, pin) || first.screen() != S::menu || settings.writes) return false;
    SettingsValues original;
    original.quick_lock = true;
    original.keep_history = true;
    original.unlock_destination = UnlockDestination::terminal;
    settings.present = true;
    settings.record = SettingsStore::encode(original);
    LockFlow seeded(verify, &pin, Card{}, false, nullptr, nullptr, &history);
    seeded.load_settings(settings);
    if (!enter(seeded, pin) || seeded.screen() != S::terminal || !enter(seeded, u"pwd") ||
        history.writes != 1) return false;
    const auto saved_history = history.record;
    settings.record[4] = SettingsStore::version + 1;
    const auto damaged = settings.record;
    LockFlow bad(verify, &pin, Card{}, false, nullptr, nullptr, &history);
    bad.load_settings(settings);
    // No action or recovery page is reachable until the real PIN verifies.
    if (bad.screen() != S::lock || bad.press(K::commands) || !enter(bad, u"wrong") ||
        bad.screen() != S::lock || !bad.invalid() || settings.writes ||
        !enter(bad, pin) || bad.screen() != S::recovery ||
        bad.recovery_fault() != RecoveryFault::settings_invalid || bad.brightness() != 100 ||
        bad.quick_lock() || bad.keep_history()) return false;
    if (!bad.press(K::enter) || bad.screen() != S::monitor || !bad.monitor().active() ||
        !bad.press(K::escape) || bad.screen() != S::recovery || bad.monitor().active() ||
        !bad.press(K::commands) || bad.reset_settings_notice() != N::confirm ||
        !bad.press(K::escape) || bad.reset_settings_notice() != N::none ||
        !bad.press(K::escape) || bad.screen() != S::menu || settings.writes ||
        settings.record != damaged) return false;
    // A canceled visit does not silently repair the underlying record.
    if (!bad.press(K::escape) || bad.screen() != S::lock ||
        !enter(bad, pin) || bad.screen() != S::recovery) return false;
    settings.fail = true;
    if (!bad.press(K::commands) || !bad.press(K::enter) ||
        bad.reset_settings_notice() != N::failed || settings.record != damaged || settings.writes != 1)
        return false;
    settings.fail = false;
    if (!bad.press(K::commands) || !bad.press(K::enter) ||
        bad.reset_settings_notice() != N::restored || settings.record != SettingsStore::encode({}) ||
        settings.writes != 2 || history.writes != 1 || history.erases || history.record != saved_history ||
        !bad.press(K::escape) || bad.screen() != S::menu)
        return false;
    LockFlow rebooted(verify, &pin, Card{}, false, nullptr, nullptr, &history);
    rebooted.load_settings(settings);
    if (!enter(rebooted, pin) || rebooted.screen() != S::menu) return false;
    // First boot lacks a record; bad file size and failed storage reads are not first boot.
    for (const auto failed_read : {SettingsStore::Read::io, SettingsStore::Read::invalid}) {
        settings.failure = failed_read;
        LockFlow unreadable(verify, &pin);
        unreadable.load_settings(settings);
        if (!enter(unreadable, pin) || unreadable.screen() != S::recovery ||
            unreadable.recovery_fault() != (failed_read == SettingsStore::Read::io ?
                RecoveryFault::settings_io : RecoveryFault::settings_invalid) || settings.writes != 2)
            return false;
    }
    settings.failure = SettingsStore::Read::ready;
    settings.record = SettingsStore::encode(original);
    LockFlow missing_clock(verify, &pin);
    missing_clock.load_settings(settings);
    if (!enter(missing_clock, pin) || !enter(missing_clock, u"exit") ||
        !missing_clock.press(K::down) || !missing_clock.press(K::down) ||
        !missing_clock.press(K::enter) || missing_clock.screen() != S::apps ||
        !missing_clock.press(K::right) || !missing_clock.press(K::enter) ||
        missing_clock.screen() != S::recovery || missing_clock.recovery_fault() != RecoveryFault::stopwatch ||
        !missing_clock.press(K::commands) || missing_clock.reset_settings_notice() != N::confirm ||
        !missing_clock.press(K::quick_lock) || missing_clock.screen() != S::lock ||
        !enter(missing_clock, u"wrong") || missing_clock.screen() != S::lock ||
        !enter(missing_clock, pin) || missing_clock.screen() != S::recovery ||
        missing_clock.reset_settings_notice() != N::none ||
        !missing_clock.press(K::escape) || missing_clock.screen() != S::apps ||
        missing_clock.apps().selected() != AppId::stopwatch || settings.writes != 2)
        return false;
    missing_clock.set_clocks(mock_clock, nullptr);
    return missing_clock.press(K::enter) && missing_clock.screen() == S::app_tool;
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
        flow.screen() != LockScreen::system_info ||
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
    std::fill(v2.end() - 4, v2.end(), 0);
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
        for (auto c : password) if (!corrupt.type(c)) return false;
        if (corrupt.brightness() != 100 || corrupt.accent_index() != 0 ||
            !corrupt.press(LockKey::enter) || corrupt.screen() != LockScreen::recovery || store.writes != 5)
            return false;
    }
    return true;
}

bool check_battery_saver() {
    using namespace basalt;
    const std::u16string_view password = u"test";
    FakeSettings store;
    auto old = SettingsStore::encode({});
    std::fill(old.end() - 4, old.end(), 0);
    old[4] = 9;
    SettingsValues decoded{};
    if (!SettingsStore::decode(old, decoded) || decoded.battery_saver != BatterySaver::auto20) return false;
    old[16] = 1;
    if (SettingsStore::decode(old, decoded)) return false;
    old[4] = 10;
    if (!SettingsStore::decode(old, decoded) || decoded.battery_saver != BatterySaver::manual) return false;
    old[16] = 0;
    if (!SettingsStore::decode(old, decoded) || decoded.battery_saver != BatterySaver::auto20) return false;
    auto bad = SettingsStore::encode({});
    bad[20] = 255;
    if (SettingsStore::decode(bad, decoded)) return false;
    const auto login = [&](LockFlow &f) {
        for (auto c : password) f.type(c);
        return f.press(LockKey::enter) && f.screen() == LockScreen::menu;
    };
    LockFlow flow(verify, &password);
    flow.load_settings(store);
    flow.set_clocks(mock_clock, nullptr);
    clock_ms = 100;
    flow.post_header_notice(HeaderNotice::settings_saved); // Locked.
    if (!login(flow) || flow.header_notice() != HeaderNotice::none) return false;
    while (flow.selection() != 3) if (!flow.press(LockKey::down)) return false;
    if (!flow.press(LockKey::enter) || flow.screen() != LockScreen::settings) return false;
    while (flow.settings_selection() != static_cast<int>(SettingsRow::battery))
        if (!flow.press(LockKey::down)) return false;
    if (!flow.press(LockKey::enter) || flow.screen() != LockScreen::battery_settings ||
        !flow.press(LockKey::left) || !flow.press(LockKey::left) || flow.battery_saver() != BatterySaver::manual || flow.battery_saver_active() ||
        !flow.press(LockKey::escape) || flow.battery_saver() != BatterySaver::auto20 || store.writes ||
        !flow.press(LockKey::enter) || !flow.press(LockKey::left) || !flow.press(LockKey::left)) return false;
    store.fail = true;
    if (!flow.press(LockKey::commands) || flow.battery_saver_active() ||
        flow.settings_status() != SettingsStatus::failed || flow.header_notice() != HeaderNotice::none) return false;
    store.fail = false;
    if (!flow.press(LockKey::commands) || !flow.battery_saver_active() ||
        flow.effective_brightness() != 35 || flow.brightness() != 100 ||
        flow.effective_display_timeout() != DisplayTimeout::seconds30 ||
        !flow.press(LockKey::left) || !flow.press(LockKey::escape) || !flow.battery_saver_active()) return false;
    if (flow.header_notice() != HeaderNotice::saver_enabled) return false;
    clock_ms = 2099;
    if (flow.header_notice() != HeaderNotice::saver_enabled) return false;
    clock_ms = 2100;
    if (flow.header_notice() != HeaderNotice::none || !flow.press(LockKey::commands) ||
        flow.header_notice() != HeaderNotice::settings_saved) return false;
    flow.post_header_notice(HeaderNotice::saver_disabled); // Replaces the prior notice.
    if (flow.header_notice() != HeaderNotice::saver_disabled || !flow.press(LockKey::escape) ||
        !flow.press(LockKey::escape) || !login(flow) || flow.header_notice() != HeaderNotice::none) return false;
    LockFlow restarted(verify, &password);
    restarted.load_settings(store);
    if (!restarted.battery_saver_active() || restarted.effective_brightness() != 35 ||
        restarted.brightness() != 100) return false;

    for (auto mode : {BatterySaver::auto20, BatterySaver::auto40, BatterySaver::auto60, BatterySaver::off}) {
        FakeSettings initial;
        SettingsValues values;
        values.battery_saver = mode;
        initial.record = SettingsStore::encode(values);
        initial.present = true;
        LockFlow automatic(verify, &password);
        automatic.load_settings(initial);
        automatic.set_clocks(mock_clock, nullptr);
        if (!login(automatic) || automatic.battery_saver() != mode || automatic.battery_saver_active() ||
            automatic.update_battery_percent(101)) return false;
        const int limit = battery_threshold(mode);
        if (!limit) {
            if (!automatic.update_battery_percent(0) || automatic.battery_saver_active() ||
                automatic.header_notice() != HeaderNotice::none) return false;
            continue;
        }
        if (!automatic.update_battery_percent(limit + 1) || automatic.battery_saver_active() ||
            automatic.header_notice() != HeaderNotice::none ||
            !automatic.update_battery_percent(limit) || !automatic.battery_saver_active() ||
            automatic.effective_brightness() != 35 || automatic.header_notice() != HeaderNotice::saver_enabled ||
            automatic.update_battery_percent(limit)) return false;
        clock_ms += 2000;
        if (automatic.header_notice() != HeaderNotice::none ||
            !automatic.update_battery_percent(-1) || !automatic.battery_saver_active() ||
            !automatic.update_battery_percent(limit + 4) || !automatic.battery_saver_active() ||
            automatic.header_notice() != HeaderNotice::none ||
            !automatic.update_battery_percent(limit + 5) || automatic.battery_saver_active() ||
            automatic.header_notice() != HeaderNotice::saver_disabled || initial.writes) return false;
    }

    FakeSettings threshold_store;
    LockFlow threshold_flow(verify, &password);
    threshold_flow.load_settings(threshold_store);
    threshold_flow.set_clocks(mock_clock, nullptr);
    if (!login(threshold_flow) || !threshold_flow.update_battery_percent(39)) return false;
    while (threshold_flow.selection() != 3) if (!threshold_flow.press(LockKey::down)) return false;
    if (!threshold_flow.press(LockKey::enter)) return false;
    while (threshold_flow.settings_selection() != static_cast<int>(SettingsRow::battery))
        if (!threshold_flow.press(LockKey::down)) return false;
    if (!threshold_flow.press(LockKey::enter) || !threshold_flow.press(LockKey::right) ||
        threshold_flow.battery_saver_active() || !threshold_flow.press(LockKey::commands) ||
        !threshold_flow.battery_saver_active() ||
        threshold_flow.header_notice() != HeaderNotice::saver_enabled) return false;
    LockFlow cold_start(verify, &password);
    cold_start.load_settings(threshold_store);
    return cold_start.battery_saver() == BatterySaver::auto40 &&
        !cold_start.battery_saver_active() && cold_start.update_battery_percent(40) &&
        cold_start.battery_saver_active() && cold_start.header_notice() == HeaderNotice::none;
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
    if (!check_flow() || !check_recovery() || !check_reset_settings() || !check_settings() || !check_terminal_settings() ||
        !check_reading_font() || !check_unlock_destination() || !check_security_settings() || !check_quick_lock() || !check_battery_saver()) {
        std::cerr << "Lock flow state or input invariant failed\n";
        return 1;
    }
    return 0;
}
