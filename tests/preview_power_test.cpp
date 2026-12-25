#include "preview_power.hpp"
#include "basalt/lock_flow.hpp"
#include <cstdio>
using namespace basalt;
using namespace basalt::preview;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); return 1; } } while(false)

class Store final : public PowerStore {
public:
    Record durable{};
    Read state = Read::missing;
    bool fail = false;
    unsigned writes = 0;
    Read read(Record &out) noexcept override { if (state == Read::ready) out = durable; return state; }
    bool write(const Record &record) noexcept override {
        ++writes;
        if (fail) return false;
        durable = record;
        state = Read::ready;
        return true;
    }
};

static std::uint64_t clock_now = 0;
static std::uint64_t monotonic() noexcept { return clock_now; }

class SessionSettings final : public SettingsStore {
public:
    Record record{};
    Read read(Record &out) noexcept override { out = record; return Read::ready; }
    bool write(const Record &) noexcept override { return false; }
};

static bool session_survives_sleep(AutoLock lock) {
    clock_now = 0;
    SessionSettings settings;
    SettingsValues values{};
    values.auto_lock = lock;
    settings.record = SettingsStore::encode(values);
    LockFlow flow{[](const void *, std::u16string_view pin) noexcept { return pin == u"x"; }, nullptr};
    flow.set_clocks(monotonic, nullptr);
    flow.load_settings(settings);
    if (!flow.type(u'x') || !flow.press(LockKey::enter) || !flow.press(LockKey::enter) ||
        flow.screen() != LockScreen::terminal || !flow.type(u'z')) return false;
    Store store;
    PreviewPower power(store);
    power.load(clock_now);
    clock_now = 120000;
    if (!power.manager().update(clock_now) || !power.manager().off()) return false;
    // Same ordering as the live Win32 adapter: lock precedes wake and the wake key is consumed.
    flow.poll_auto_lock();
    if (!power.manager().activity(clock_now) || power.manager().off()) return false;
    if (lock != AutoLock::never) {
        if (flow.screen() != LockScreen::lock || !flow.type(u'x') || !flow.press(LockKey::enter)) return false;
    }
    return flow.screen() == LockScreen::terminal &&
        flow.press(LockKey::escape) && flow.screen() == LockScreen::menu && store.writes == 0;
}
int main() {
    CHECK(session_survives_sleep(AutoLock::never));
    CHECK(session_survives_sleep(AutoLock::minute1));
    Store s;
    PreviewPower a(s);
    a.load(0);
    CHECK(s.writes == 0 && a.profile() == PowerProfile{});
    a.select(1);
    CHECK(a.adjust(1) && a.draft().idle_seconds == 60 && a.profile().idle_seconds == 30);
    a.begin_settings();
    CHECK(a.selection() == 0 && a.draft() == a.profile());
    a.select(1); CHECK(a.adjust(-1));
    a.select(1); CHECK(a.adjust(1));
    a.select(1); CHECK(a.adjust(-1));
    s.fail = true;
    CHECK(!a.save(1) && a.status() == SettingsStatus::failed && a.profile().idle_seconds == 30);
    s.fail = false;
    CHECK(a.save(2) && a.profile().idle_seconds == 15 && a.profile().sleep_seconds == 180 && a.profile().idle_brightness == 10);
    auto &m = a.manager();
    CHECK(m.request_shutdown(ShutdownReason::requested, 3));
    s.fail = true;
    CHECK(!a.checkpoint(ResumeHint::terminal, 4) && !m.off() && m.checkpoint_failed());
    s.fail = false;
    CHECK(m.request_shutdown(ShutdownReason::requested, 5) && a.checkpoint(ResumeHint::terminal, 6) && m.off());
    PowerSaved saved{};
    CHECK(PowerStore::decode(s.durable, saved) && saved.checkpoint && saved.resume == ResumeHint::terminal);
    PreviewPower restarted(s);
    restarted.load(10);
    CHECK(restarted.profile() == a.profile() && restarted.manager().state() == PowerState::active);
    s.durable[9] ^= 1;
    PreviewPower bad(s);
    bad.load(20);
    const auto writes = s.writes;
    CHECK(bad.status() == SettingsStatus::failed && bad.manager().request_shutdown(ShutdownReason::requested, 21));
    CHECK(!bad.checkpoint(ResumeHint::menu, 22) && s.writes == writes);
    return 0;
}
