#include "preview_power.hpp"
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
int main() {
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
