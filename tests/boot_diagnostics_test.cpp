#include "basalt/boot_diagnostics.hpp"

using namespace basalt;
int main() {
    BootDiagnostics report;
    if (report.memory != CheckState::unknown) return 1;
    MemoryObservation sample{128u*1024u, 96u*1024u, 64u*1024u, 64u*1024u, 4096u};
    report.record_memory(sample);
    if (report.memory != CheckState::ok) return 2;
    sample.largest = diagnostic_heap_warn;
    if (memory_status(sample) != CheckState::warning) return 3;
    sample.stack = 0;
    if (memory_status(sample) != CheckState::failed) return 4;
    sample.stack.reset();
    sample.largest = diagnostic_heap_critical;
    if (memory_status(sample) != CheckState::failed) return 5;
    sample.largest = 64u*1024u;
    if (memory_status(sample) != CheckState::unknown) return 6;
    sample.stack = 4096;
    sample.largest = 128u*1024u;
    if (memory_status(sample) != CheckState::unknown) return 7;
    sample.largest = 64u*1024u;
    sample.minimum = 128u*1024u;
    if (memory_status(sample) != CheckState::unknown) return 8;
    report.record_flash({1048576u, 1015808u});
    if (report.flash != CheckState::ok || report.flash_reserve != 32768u) return 9;
    report.record_flash({1048576u, 1015809u});
    if (report.flash != CheckState::warning || report.flash_reserve != 32767u) return 10;
    report.record_flash({1048576u, 1048576u});
    if (report.flash != CheckState::failed || report.flash_reserve != 0u) return 11;
    report.record_flash({1024u, 1025u});
    if (report.flash != CheckState::failed || report.flash_reserve) return 12;
    report.record_flash({1024u, {}, true});
    if (report.flash != CheckState::failed || report.flash_reserve) return 13;
    report.record_flash({});
    if (report.flash != CheckState::unknown || report.flash_reserve) return 14;
    report.display_opened(true);
    if (report.display != CheckState::deferred) return 15;
    report.display_transferred(true);
    if (report.display != CheckState::ok) return 16;
    report.display_transferred(false);
    if (report.display != CheckState::failed) return 17;
    report.display_opened(false);
    if (report.display != CheckState::failed) return 18;
    report.keyboard_started(false);
    if (report.keyboard != CheckState::failed) return 19;
    report.keyboard_started(true);
    if (report.keyboard != CheckState::ok) return 20;
    if (configuration_status(ConfigurationIntegrity::crc_valid) != CheckState::ok ||
        configuration_status(ConfigurationIntegrity::legacy) != CheckState::warning ||
        configuration_status(ConfigurationIntegrity::defaults) != CheckState::deferred ||
        configuration_status(ConfigurationIntegrity::invalid) != CheckState::failed ||
        configuration_status(ConfigurationIntegrity::unreadable) != CheckState::failed ||
        configuration_status(ConfigurationIntegrity::unknown) != CheckState::unknown) return 21;
    if (media_status(MediaDiagnostic::ready) != CheckState::ok ||
        media_status(MediaDiagnostic::mount_unavailable) != CheckState::warning ||
        media_status(MediaDiagnostic::deferred) != CheckState::deferred ||
        media_status(MediaDiagnostic::metadata_pending) != CheckState::deferred ||
        media_status(MediaDiagnostic::metadata_fault) != CheckState::failed ||
        media_status(MediaDiagnostic::simulated) != CheckState::simulated) return 22;
}
