# Studio diagnostics protocol (host-only)

The standalone desktop bridge keeps the original BSF1 RGB565 stream when
launched without arguments. Explicitly launching with `--diagnostics` selects
BSF2; it never accesses a real device, host volume, credentials or network.

BSF2 has the same 8-byte header except version byte 3 is ASCII `2`, the same
64800-byte LCD frame and a fixed 168-byte diagnostic trailer:

| Offset | Meaning |
| --- | --- |
| 0 | Visible boot trace steps, zero when session is ready |
| 1 | RAM-only fault flags: SD=1, keyboard=2, LCD=4 |
| 2 | Actual core degraded-mode mask: SD=1, RAM=2, Wi-Fi=4 |
| 3 | Event count, 0–32 |
| 4–7 | Overwritten event count, unsigned little endian |
| 8–167 | Up to 32 fixed records: EventCode byte + elapsed seconds (uint32 LE); newest first |

Request bytes 135–140 remove/restore the simulated SD, keyboard and LCD
respectively (alternating). They are accepted only in BSF2; boot ignores them.
SD exercises the actual core storage invalidation and degradation policy.
LCD and keyboard model failure at the desktop boundary; these are not
hardware driver or electrical recovery tests. Restart resets all RAM-only
state. Resource monitor ESP32 measurements are not available in the host
bridge, and no synthetic memory/flash values are sent.

Run the existing CTest `simulator.studio_bridge` to validate BSF1, BSF2, faults,
journal and recovery. No firmware changes are required.
