# Power management — simulator first

The portable `PowerManager` is a deterministic state machine driven by monotonic milliseconds; it does not call ESP-IDF or sleep the host. The Windows preview owns the platform adapter and persistent record. No firmware sleep mode, pin configuration, flash partition, existing settings format or credential has been changed.

| State | Entry | Display | Exit |
| --- | --- | --- | --- |
| Active | Boot or input | Configured brightness; normal updates | Inactivity deadline |
| Short idle | 30 s from last input | At most 20%; one dimming repaint, then no periodic app/clock display updates | Input, delivered normally |
| Long idle (simulated light sleep) | 120 s total inactivity | Off; no periodic app/clock timers | First key wakes without dispatching |
| Off (simulated deep sleep) | Explicit F10 or critical battery, only after successful checkpoint | Off | First key wakes; critical battery must recover |

The existing display timeout may impose an earlier long-idle deadline. Existing battery-saver caps and authentication remain authoritative. The preview waits in the Windows message loop and schedules an absolute inactivity deadline; active applications retain their existing timers. A Windows exposure repaint is not a hardware transfer. Auto-lock is checked before waking or dispatching input; sleep is never an authentication bypass. An in-memory session remains available after simulated sleep, subject to normal lock rules. The two declared critical-work gates (build and serial) are independent; ordinary apps do not hold them, and releasing the last restarts the idle interval. The native preview has no active build or serial provider; real providers must acquire/release their own gate explicitly.

## Settings and manual acceptance

In the simulator, open Ajustes → Bateria. Up/down selects a row; left/right or Enter changes the selection; F2 saves the selected energy settings, Escape discards pending changes. Existing battery saving remains on row 1. Choices: short 15/30/60 s, long 120/180/300/600 s, idle brightness 10/20/30/40%. Defaults are 30/120/20; invalid or non-monotonic settings are rejected. The independent 25-byte CRC32 checkpoint uses the preview's local simulated NVS storage (`preview-power.bin`). It is not a release/version change. No credential, PIN, document text or command buffer is serialized. Cold restart loads only energy preferences; the saved coarse navigation hint is not an authenticated session and never auto-unlocks. Simulated deep sleep retains RAM by design; real deep sleep does not.

1. Open a terminal (or an offline application), wait 30 s and verify the dim state; wait 120 s total and verify black display. The title marks SIM states. Press a key to wake, verify the next key operates normally and the previous session remains (or the configured lock requires authentication).
2. Press F10 to request logical off; wake with a key. The host PC stays awake, and the window remains open.
3. Shift+F11 cycles synthetic readings N/D → 80 → 15 → 5 → 30 → N/D. At 15%, a warning and minimum brightness; at 5%, checkpoint before off. Recovery requires a valid sample above the critical threshold. The low warning clears at 20%. Missing readings do not assert new low/critical conditions. Failure to save stays active at the safe brightness with a visible error; no unbounded retry loop. The synthetic input is not the laptop battery or Cardputer telemetry.
4. Saved settings should survive a preview restart; no authenticated state should survive that restart. Unit tests cover corruption and unsuccessful writes without changing real credentials.

## Reposo seguro ADV

El nuevo [gestor de reposo de pantalla](adv-standby.md) habilita bloqueo explícito, apagado del panel y reactivación; no habilita los modos de sueño del chip.

## Board calibration (pending physical ADV)

No current, wake-pin capability, LCD power draw or battery health has been measured on the board. The simulator reports monotonic dwell time per logical state, wake count, last wake-to-paint and first subsequently dispatched key latency. The title exposes the last two host measurements; these are not device latency or energy estimates.

Before enabling any physical sleep mode:

- Verify the actual ADV schematic/revision and ESP32-S3 wake-source restrictions; confirm the TCA8418 interrupt, retained power, interrupt clearing and FIFO processing outside the ISR. Establish separately whether keyboard and button can wake light sleep and deep sleep. Verify LCD/backlight/bus reinitialization and input debounce.
- Review physical runtime polling (currently 10 ms) separately. Replace with an interrupt/task notification and the next required deadline only after wake sources and bounded critical-work cancellation are proven on the board. Do not enable sleep merely because the desktop policy passes.
- For real shutdown, commit verified NVS state before requesting sleep, handle commit errors; verify recovery from a torn write and secure resume after authentication. Deep sleep resets the CPU/RAM; restoring editor drafts and app sessions across it needs explicit safe serialization and recovery semantics, not an in-RAM pointer or an unlock token. Do not enable deep sleep before validating that contract.
- On actual ADV, use suitable current measurement at the battery supply or an inline USB meter (state whether battery/USB/charging and peripherals are connected; USB can change the result). Establish active baseline at fixed brightness/connection state. Sample short-idle, light-sleep and deep-sleep plus wake for at least 60 seconds per steady state; record mean, peak and measurement resolution, not estimated values. Repeat with Wi-Fi off/on only once first-boot hardware checks pass.
- Instrument timestamps at wake interrupt/input acquisition, display restored and first delivered key. Measure at least 30 cycles per state; report median/p95/max wake and first-key latency, missed/duplicated keys, app/session and lock correctness. Verify critical gates, low-battery ADC calibration/hysteresis, failed checkpoint and recovery. No real sleep or flashing until reviewed.
