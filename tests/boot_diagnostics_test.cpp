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
}
