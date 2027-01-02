# Local Studio desktop bridge (BSF1)

Build the optional host target after configuring the existing desktop-debug
preset:

```sh
cmake --preset desktop-debug
cmake --build --preset desktop-debug --target basalt_studio_bridge
```

This console executable is separate from the native Windows preview and
ordinary console target. It links the real BasaltOS core, shared RGB565 renderer
and bounded in-memory demo Card. The first screen is the shared boot trace. Nine clock ticks reveal the remaining lines and then the actual simulated menu; keys during boot are discarded.
If the demo is locked, its public demo key is `studio`; it is not a real PIN.
No host credential, history, file, network, SSH or hardware provider is loaded.
All simulated data disappear when the process exits.

Protocol: stdin is **one byte per request**; stdout is one 64808-byte frame on
startup and exactly one frame for each valid request. No listening socket,
configuration, path, command string or log channel. Binary stdout is used on
Windows. Frames have 8-byte magic/dimension header (ASCII BSF1, width 240 and
height 135 as unsigned little-endian 16-bit integers), then 64800 bytes of RGB565
in row-major little-endian order. Send the next request only after receiving a
complete frame. EOF ends the process. Reserved input terminates status 2.

Requests: 1 clock tick, 8 backspace, 9 tab, 13 enter, 27 escape, 32–126 printable
ASCII, 128 left, 129 right, 130 up, 131 down, 132 help, 133 command palette,
134 quick lock. No arbitrary terminal, host process or remote-session messages.
Input belongs only to the simulated UI; unavailable providers remain unavailable.

The extension owns process lifetime and sends bounded periodic ticks only while
running. The genuine rendered frame is the source of truth; no physical
validation is implied. CTest validates framing, navigation and invalid input.

## BSST-016 recovery laboratory

Host switches: `--recovery-interrupted`, `--recovery-corrupt`, and
`--recovery-stable`. All use the existing BSF2 event and RGB565 frame; no new
wire fields. A fresh RAM-only SettingsStore with a valid synthetic record
(or one flipped CRC-covered byte) and an actual BootProgress marker supply
the native LockFlow. A modeled qualified watchdog before stability enters
safe boot; after the stable condition clears the marker it does not.
Each scenario starts locked and discards input during the usual trace.
The public demo key is required. Native recovery actions affect only RAM.
Restart starts a fresh process. No firmware, host storage, credential,
RTC hardware, NVS or electrical behavior is tested.

### BSF6 capability laboratory (BSST-017)

Opt-in --capabilities-lab retains BSF2 diagnostics and the extended event vocabulary, followed by seven capability-state bytes (display, keyboard, storage, battery, Wi-Fi, Bluetooth, audio). Values 0–6 match the native capability enumeration. On boot completion it opens Monitor → Diagnostics → Fn+2; existing failure/restore commands 135–140 exercise the RAM-only adapters. The trailer reports last observations made by the real core, not physical measurements. Outside Monitor, evidence may be stale until the next sample. No new hardware access or writes.

## Shared values-only wire fixture

`protocol/bsf-contract.json` records BSF1–7 header, geometry, byte lengths,
diagnostic/event limits and legal request ranges. Studio keeps an identical
fixture; this is a versioned regression contract, not executable configuration.
After building the bridge, run `python3 tools/test-bsf-contract.py <bridge>`.
The test uses the real local child, checks every legal byte during boot, boot
completion, frame lengths, header and observed journal bounds, and rejects
reserved boundary bytes. It does not assert deterministic pixel/timing hashes,
physical behavior, or live transport. The existing per-lab tests cover richer
state transitions. CI executes the contract independently on native Linux.
