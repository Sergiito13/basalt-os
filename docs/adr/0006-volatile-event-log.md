# ADR 0006: bounded volatile system event journal

## Pre-feature assessment

* Boot observations in `boot_diagnostics.hpp` and `runtime.cpp` are real
  diagnostic results; existing ESP logs report failures but have no local
  viewer. Monitor samples only while open. Shell scrollback/history records
  user output, not autonomous system events.
* A portable typed ring captures allowlisted codes. Platform adapters own the
  journal for the boot/session lifetime, surviving ADV peripheral teardown.
  LockFlow, Monitor and Shell borrow it read-only. Independent simulation logs
  are explicitly marked SIM.
* No file, PIN, key, command, address, or network payload is accepted. No
  extra reads, flash writes, real-time clock, threads or new dependencies.
  Existing serialized runtime loop owns all writes/readers.
* 32 records, fixed storage, O(1) append/index, saturating overwritten count,
  relative monotonic seconds. No persistent history across reboots; actual
  previous reset reason when known. Unknown is not failure.
* Monitor adds a fifth page only when the journal is supplied. The shell
  `events [page]` / `eventos [pagina]` displays five newest-first entries
  per page, read-only.
* Target <= 320 bytes journal and existing LockFlow/Monitor size guards.
  Test boundaries, overflow, unknown provider, actual boot and SD transitions,
  shell and monitor entry points. Measure host builds and ADV CI separately;
  hardware RAM/flash validation pending. No baseline/budget weakened.

Accepted: no persistent log, crash dumps, arbitrary strings or tracing framework.
