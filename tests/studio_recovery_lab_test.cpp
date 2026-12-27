#include "studio_recovery.hpp"

#include <cstdio>

using namespace basalt;
using namespace basalt::preview;
using Scenario = StudioRecovery::Scenario;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); return 1; } } while (false)

void unlock(LockFlow &flow, std::u16string_view key) {
    for (auto c : key) flow.type(c);
    flow.press(LockKey::enter);
}

int main() {
    for (auto scenario : {Scenario::interrupted, Scenario::corrupt, Scenario::stable}) {
        StudioRecovery settings(scenario);
        SettingsStore::Record before{}, after{};
        settings.read(before);
        EventLog journal;
        LockFlow flow([](const void *, std::u16string_view key) noexcept { return key == u"studio"; }, nullptr);
        flow.set_event_log(&journal);
        settings.start(flow, journal, 0);
        CHECK(flow.screen() == LockScreen::lock);
        unlock(flow, u"wrong");
        CHECK(flow.screen() == LockScreen::lock);
        unlock(flow, u"studio");
        if (scenario == Scenario::interrupted) {
            CHECK(flow.screen() == LockScreen::recovery && flow.safe_boot());
            CHECK(flow.recovery_fault() == RecoveryFault::boot_interrupted);
            CHECK(!flow.recovery_can_reset());
            flow.press(LockKey::help);
            CHECK(flow.screen() == LockScreen::menu && !flow.safe_boot());
            CHECK(journal.newest(0)->code == EventCode::safe_boot_restored);
        } else if (scenario == Scenario::corrupt) {
            CHECK(flow.screen() == LockScreen::recovery && !flow.safe_boot());
            CHECK(flow.recovery_fault() == RecoveryFault::settings_invalid);
            CHECK(flow.settings_integrity() == ConfigurationIntegrity::invalid);
            flow.press(LockKey::commands);
            settings.read(after);
            CHECK(after == before);
            flow.press(LockKey::enter);
            CHECK(flow.settings_integrity() == ConfigurationIntegrity::crc_valid);
            settings.read(after);
            CHECK(after != before);
            SettingsValues defaults{};
            CHECK(SettingsStore::decode(after, defaults));
            CHECK(defaults == SettingsValues{});
            continue;
        } else {
            CHECK(flow.screen() == LockScreen::menu && !flow.safe_boot());
            CHECK(journal.size() == 1 && journal.newest(0)->code == EventCode::reset_watchdog);
        }
        settings.read(after);
        CHECK(before == after);
    }
    return 0;
}
