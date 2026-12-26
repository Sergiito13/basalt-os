# Studio energy laboratory (BSF4)

## Design review before implementation

- Reuse the `PowerManager`, `PowerMeasurement`, CRC-checked `PowerStore` and
  `PreviewPower` from PR #59 (`tests/power_manager_test.cpp` and
  `tests/preview_power_test.cpp`). The existing `studio_bridge.cpp` owns the
  isolated host-only session and renderer; it currently has no energy driver.
- Add an opt-in `--energy-lab` mode: no changes to BSF1/2/3 framing, no
  hardware-specific APIs, no physical sleep, no network/COM and no NVS or
  disk writes. The checkpoint uses the actual encoder with a bounded 25-byte
  in-memory store, and the same session and LCD renderer remain in memory.
- The lab owns a monotonic clock with an explicit positive offset. Advancing
  to the next manager deadline exercises the real inactivity policy without
  waiting. Default energy profile is 30/120 s and 20% idle brightness.
  Rendering uses the real policy brightness, native warning and black screen.
  During non-active idle the bridge reuses the previous framebuffer when no
  state/input changes; fixed replies remain a transport requirement, not LCD
  transfers. Wake obeys the existing session lock policy and consumes the
  first wake key only when the core says it should.
- Record the real manager state and accumulated dwell, wake count and timing
  on the host. Dwell includes explicit simulated clock jumps; timing of a
  wake/render and subsequent key dispatch uses host time, never an estimate
  of board latency. Current, temperature, mWh and physical wake are N/D.
- No new third-party dependencies. Host footprint is fixed (25-byte checkpoint,
  40-byte metadata and a single policy); no new framebuffer, threads or device
  code. The frontend bounds its own timeline. No firmware flash/DIRAM impact
  is inferred beyond the fact that build inputs for firmware are unchanged.
- Validate real bridge output through CTest: boot, exact packet shapes, short
  idle, long idle, dark framebuffer, wake key consumption, subsequent key,
  low and critical battery, recovery, explicit off, reserved commands and
  unchanged legacy versions. Compare with existing CTest framing and policy
  tests. Platform-specific hardware calibration remains outside this phase.

## Serial byte protocol (local child pipes only)

`--energy-lab` selects BSF4. The 8-byte wire header and 64800-byte RGB565
frame are followed by the extended 168-byte BSF2 diagnostic trailer and a
40-byte energy trailer. The diagnostic faults are not injectable in this mode;
BSF1/2/3 and their commands remain unchanged. The new one-byte controls are:

| Code | Control |
| --- | --- |
| 141 | Advance to the next inactivity deadline (one state transition) |
| 142 | Request logical off and complete an in-RAM checkpoint |
| 143 | Wake without sending an application key |
| 144 | Inject battery 15% (low) |
| 145 | Inject battery 5% (critical) |
| 146 | Inject battery 30% (recovered) |
| 147 | Inject missing battery sample (cannot clear critical status) |

Trailer offsets: 0 state (`PowerState`, 0-3); 1 effective brightness (0-100%,
0 while screen off); 2 synthetic battery (0-100 or 255 N/D); 3 flags
(bit 0 low, bit 1 logical display updates allowed, bit 2 checkpoint failure).
Then little-endian 32-bit integers at offsets 4/8/12/16: accumulated dwell
milliseconds by state; offset 20: wake count; 24: most recent host wake-to-render
ms; 28: first subsequent key dispatch processing ms; 32: clock elapsed ms from
lab start; 36: milliseconds until next deadline. Optional values are
0xffffffff (N/D). Durations saturate at 0xfffffffe; counter saturates at
0xffffffff. Host timing excludes IPC transit and frontend paint; simulated
clock jumps are not part of wake/render timing. All data reset with the process.
