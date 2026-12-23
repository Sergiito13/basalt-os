# ADR 0007: observed nonessential capability degradation

## Pre-feature assessment

* Reuse MediaPoll/LockFlow::storage_changed for storage invalidation and
  existing peripheral retry for LCD/keyboard; do not bypass their ownership.
* Use existing system controls and header notices; one typed reason mask
  in SystemControls, no new screen, task, heap allocation or persistence.
  Explicit unavailable/fault SD, measured current contiguous heap, and a
  failed existing Wi-Fi result are independent. Intentional radio off,
  deferred SD, unknown and simulated observations do not imply failure.
* Hysteresis for current contiguous internal heap: enter <= 16 KiB, recover
  >= 32 KiB. No claim that these margins guarantee an allocation.
  The device checks at most once per 2 s while unlocked, no extra I/O.
* Block new file-manager, editor and viewer sessions when SD/RAM is limited.
  Existing work is retained; Card's existing unavailable/IO handling still
  guards file operations. Monitor, settings and basic terminal stay usable.
  No forced radio retry, scan, restart, credential change or data erasure.
* Persistent unlocked banner indicates the cause; the typed journal records
  each transition once. All producers are serialized in the current loop.
* Tests cover overlapping states, thresholds, unknown/pending, recovery and
  actual entry points, auth remains unchanged. Verify host model sizes,
  existing golden frames, Debug/Release and later ESP32 CI. Hardware
  measurements remain pending.
