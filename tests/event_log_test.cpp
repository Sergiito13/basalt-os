#include "basalt/event_log.hpp"
#include <cstdio>
#include <limits>
#include <string_view>

using namespace basalt;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #x); return 1; } } while (false)

int main() {
    EventLog log(5000);
    CHECK(!log.size() && !log.newest(0) && !log.overwritten() && !log.revision());
    log.record(EventCode::boot, 5000);
    CHECK(log.newest(0)->seconds == 0 && log.newest(0)->code == EventCode::boot);
    log.record(EventCode::reset_software, 7000);
    CHECK(log.newest(0)->seconds == 2 && log.newest(1)->seconds == 0);
    CHECK(!log.newest(2) && !log.newest(std::numeric_limits<std::size_t>::max()));
    for (unsigned i = 0; i < 1000; ++i) log.record(EventCode::session_ready, 8000 + i * 1000);
    CHECK(log.size() == EventLog::capacity && log.overwritten() == 970 && log.revision() == 1002);
    CHECK(log.newest(0)->seconds == 1002 && log.newest(31)->seconds == 971);
    log.record(EventCode::boot, 0);
    CHECK(log.newest(0)->seconds == 0);
    log.record(EventCode::keyboard_io, std::numeric_limits<std::uint64_t>::max());
    CHECK(log.newest(0)->seconds == std::numeric_limits<std::uint32_t>::max());
    char text[35]{};
    format_event(text, sizeof text, *log.newest(0));
    CHECK(std::string_view(text) == "+4294967295s E E/S teclado");
    EventLog observed;
    BootDiagnostics boot{};
    observed.observe_boot(boot, 0);
    CHECK(!observed.size());
    boot.memory = CheckState::warning;
    boot.flash = CheckState::failed;
    boot.configuration = ConfigurationIntegrity::invalid;
    observed.observe_boot(boot, 500);
    CHECK(observed.size() == 3 && observed.newest(0)->code == EventCode::configuration_failed);
    CHECK(observed.newest(1)->code == EventCode::flash_failed);
    CHECK(describe(observed.newest(2)->code).level == EventLevel::warning);
    observed.observe_media(MediaDiagnostic::deferred, MediaDiagnostic::metadata_pending, 1000);
    observed.observe_media(MediaDiagnostic::metadata_pending, MediaDiagnostic::ready, 2000);
    observed.observe_media(MediaDiagnostic::ready, MediaDiagnostic::ready, 3000);
    observed.observe_media(MediaDiagnostic::ready, MediaDiagnostic::metadata_fault, 4000);
    observed.observe_media(MediaDiagnostic::metadata_fault, MediaDiagnostic::mount_unavailable, 5000);
    CHECK(observed.size() == 6 && observed.newest(0)->code == EventCode::sd_unavailable);
    CHECK(observed.newest(1)->code == EventCode::sd_failed && observed.newest(2)->code == EventCode::sd_ready);
    observed.observe_memory(CheckState::ok, CheckState::warning, 6000);
    observed.observe_memory(CheckState::warning, CheckState::warning, 7000);
    observed.observe_memory(CheckState::warning, CheckState::failed, 8000);
    observed.observe_memory(CheckState::failed, CheckState::unknown, 9000);
    CHECK(observed.size() == 8 && observed.newest(0)->code == EventCode::memory_failed);
    CHECK(observed.newest(1)->code == EventCode::memory_warning);
    for (unsigned i = 0; i <= static_cast<unsigned>(EventCode::safe_boot_restored); ++i) {
        const auto d = describe(static_cast<EventCode>(i));
        CHECK(std::string_view(d.text).size() <= 19);
        CHECK(d.level == EventLevel::info || d.level == EventLevel::warning || d.level == EventLevel::error);
    }
}
