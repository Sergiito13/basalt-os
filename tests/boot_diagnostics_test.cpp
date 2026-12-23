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
}
