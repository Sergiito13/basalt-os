#include "basalt/boot_progress.hpp"
#include "basalt/lock_flow.hpp"

#include <cstdio>
#include <type_traits>

using namespace basalt;
static_assert(std::is_trivial_v<BootProgress>);
namespace {
using K = LockKey;
using S = LockScreen;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); return false; } } while (false)

struct Store : SettingsStore {
    Record record{};
    Read read_result = Read::ready;
    unsigned writes = 0;
    Read read(Record &out) noexcept override {
        if (read_result == Read::ready) out = record;
        return read_result;
    }
    bool write(const Record &out) noexcept override {
        ++writes;
        record = out;
        return true;
    }
};
struct History : HistoryStore {
    unsigned reads = 0, writes = 0, erases = 0;
    Read read(Record &) noexcept override { ++reads; return Read::missing; }
    bool write(const Record &) noexcept override { ++writes; return true; }
    bool erase() noexcept override { ++erases; return true; }
};
bool verify(const void *ctx, std::u16string_view pin) noexcept {
    ++*static_cast<unsigned *>(const_cast<void *>(ctx));
    return pin == u"local";
}
bool enter(LockFlow &flow, std::u16string_view pin) {
    for (auto c : pin) if (!flow.type(c)) return false;
    return flow.press(K::enter);
}

bool marker() {
    BootProgress progress{};
    CHECK(!BootProgress::session_stable(0, true));
    CHECK(!BootProgress::session_stable(29999, true));
    CHECK(!BootProgress::session_stable(30000, false));
    CHECK(!BootProgress::session_stable(UINT64_MAX, false));
    CHECK(BootProgress::session_stable(30000, true));
    for (unsigned i = 0; i < 1000; ++i) {
        // Cold, software, brownout, or otherwise unqualified reset: no inference.
        CHECK(!progress.begin(false));
        CHECK(progress.value == BootProgress::pending && progress.inverse == ~BootProgress::pending);
        CHECK(progress.begin(true)); // qualified interruption before the stable gate
        progress.ready();
        CHECK(!progress.begin(true)); // qualified reset after healthy boot is not an interrupted boot
        progress.inverse ^= 1u;
        CHECK(!progress.begin(true)); // corrupt retained state is not evidence
    }
    return true;
}

bool session() {
    Store store;
    History history;
    unsigned attempts = 0;
    SettingsValues original{};
    original.brightness = 20;
    original.accent = 2;
    original.display_timeout = DisplayTimeout::seconds30;
    original.unlock_destination = UnlockDestination::terminal;
    original.terminal_start = TerminalStart::sd;
    original.quick_lock = true;
    original.auto_lock = AutoLock::minute1;
    original.keep_history = true;
    original.battery_saver = BatterySaver::manual;
    store.record = SettingsStore::encode(original);
    const auto saved = store.record;
    EventLog journal;
    {
        LockFlow flow(verify, &attempts, Card{false}, true, nullptr, nullptr, &history);
        flow.set_event_log(&journal);
        flow.load_settings(store, true);
        CHECK(flow.screen() == S::lock && flow.safe_boot() && flow.brightness() == 100);
        CHECK(flow.settings_integrity() == ConfigurationIntegrity::crc_valid);
        CHECK(flow.unlock_destination() == UnlockDestination::menu && flow.terminal_start() == TerminalStart::home);
        CHECK(flow.display_timeout() == DisplayTimeout::never && flow.key_repeat_mode() == KeyRepeatMode::normal);
        CHECK(flow.auto_lock() == original.auto_lock && flow.quick_lock() && flow.keep_history());
        CHECK(!flow.press(K::help) && enter(flow, u"wrong") && flow.screen() == S::lock);
        CHECK(enter(flow, u"local") && flow.screen() == S::recovery);
        CHECK(flow.recovery_fault() == RecoveryFault::boot_interrupted && !flow.recovery_can_reset());
        CHECK(flow.header_notice() == HeaderNotice::safe_boot && !flow.press(K::commands));
        CHECK(!flow.press(K::sessions) && !flow.session_view().enabled);
        CHECK(flow.press(K::escape) && flow.screen() == S::menu && flow.safe_boot());
        CHECK(!flow.session_view().enabled && !flow.press(K::sessions));
        // Ordinary preferences and favorite writes cannot persist the overlay.
        CHECK(flow.press(K::down) && flow.press(K::down) && flow.press(K::enter) && flow.screen() == S::apps);
        CHECK(flow.press(K::commands) && store.writes == 0);
        CHECK(flow.press(K::escape) && flow.press(K::down) && flow.press(K::enter) && flow.screen() == S::settings);
        CHECK(flow.press(K::left) && flow.press(K::commands) && flow.settings_status() == SettingsStatus::failed);
        CHECK(flow.press(K::down) && flow.press(K::down) && flow.press(K::enter) && flow.screen() == S::system_info);
        CHECK(flow.press(K::commands) && flow.reset_settings_notice() == ResetSettingsNotice::failed);
        CHECK(flow.press(K::help) && flow.screen() == S::recovery);
        CHECK(flow.press(K::help) && flow.screen() == S::menu && !flow.safe_boot());
        CHECK(flow.brightness() == original.brightness && flow.display_timeout() == original.display_timeout);
        CHECK(flow.unlock_destination() == original.unlock_destination && flow.quick_lock() && flow.keep_history());
        CHECK(journal.size() == 1 && journal.newest(0)->code == EventCode::safe_boot_restored);
        CHECK(store.record == saved && !store.writes && !history.reads && !history.writes && !history.erases);
    }
    // A real host session reconstruction over the same durable record.
    {
        LockFlow rebooted(verify, &attempts, Card{false}, true, nullptr, nullptr, &history);
        rebooted.load_settings(store);
        CHECK(!rebooted.safe_boot() && rebooted.brightness() == original.brightness);
        CHECK(rebooted.screen() == S::lock && enter(rebooted, u"wrong") && rebooted.screen() == S::lock);
    }
    store.read_result = SettingsStore::Read::io;
    LockFlow unavailable(verify, &attempts);
    unavailable.load_settings(store, true);
    CHECK(!unavailable.safe_boot() && unavailable.settings_integrity() == ConfigurationIntegrity::unreadable);
    CHECK(unavailable.screen() == S::lock && enter(unavailable, u"wrong") && unavailable.screen() == S::lock);
    CHECK(!store.writes && store.record == saved && attempts == 4);
    return true;
}
}
int main() {
    return marker() && session() ? 0 : 1;
}
