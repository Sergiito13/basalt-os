# Application memory policy (host-first)

The firmware permanently provisions the fixed owners for the calculator,
stopwatch, converter, Monitor, network diagnostics and subnet tool. They share
session storage and do not receive private heaps. Their declared *additional
heap reserve for admission* is 0 bytes each, not their measured memory usage.
The File Browser, Editor and Viewer also have fixed shared-lifetime owners;
their document provider can require temporary memory. Admission requests
24,576 bytes of estimated contiguous headroom, with recovery at 32,768 bytes.
Both are provisional policy targets, not allocations or a guarantee.

The existing internal 8-bit largest-block observation is reused; no new
hardware probe, poll, disk, NVS or COM action is added. Only the ADV runtime's
existing heap observation or an explicitly injected simulator sample can
change admission. Windows process/host RAM is not treated as an ADV heap.
Unknown allows the established behavior initially; if a reliably observed
low margin has latched admission, unknown does not clear it. Existing critical
16 KiB / recovery 32 KiB degraded-mode behavior remains unchanged.

New document launches through menu and shell are deferred before storage
work; existing users' drafts, paused sessions and open owners are not evicted
by the preventive policy. Closing an app uses its existing lifecycle cleanup
(including network and Monitor); the preallocated shared objects remain
reserved for the operating system. Monitor's RAM-margin page distinguishes
fixed additional reserve, estimated document reserve and admission state.
Settings, diagnostic Monitor, terminal and recovery remain available.

ADV calibration pending: capture allocator largest internal free block,
minimum and total free, stack headroom, temporary document-provider workload
and frame/keyboard latency across opened/closed and parked sessions.
Check thresholds under fragmented heap and media failure and tune if needed.
No physical memory isolation, per-app heap attribution or actual ADV
measurements are asserted.
