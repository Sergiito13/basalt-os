# Studio performance laboratory (BSF7)

The optional native bridge switch --performance-lab (BSF7) uses the isolated
RAM-only demo and existing menu. No new firmware code, hardware drivers,
external process inspection or host storage access.

The BSF7 header is followed by the same 64,800-byte RGB565 image and 168-byte
extended diagnostics trailer used by newer labs, then 12 additional bytes
(little-endian unsigned 32-bit integers):

| Offset | Unit | Description |
| --- | --- | --- |
| 0 | microseconds | Native framebuffer and diagnostics encoding |
| 4 | microseconds | Input dispatch and session/task polling |
| 8 | KiB | Bridge process peak working set (Windows) / peak RSS (POSIX) |

Durations use steady_clock and are saturated below UINT32_MAX; memory uses
UINT32_MAX when unavailable. The POSIX path normalizes macOS bytes and Linux
KiB. Boot frames are not benchmark samples. The render interval excludes the
memory query and pipe output. None of these observations certify the ESP32
physical keyboard, GPU/webview, display, battery or firmware memory.

BSF1–6 keep their existing frame lengths and request alphabets. Fault
injections are not enabled in the performance mode. The extension measures
the input roundtrip with the existing pipe and fixed workload, not by guessing
device frame rate or applying a platform calibration.

Run the studio_performance_bridge and existing studio bridge tests using
CTest; the test validates the real executable's frame size, BSF7 header,
timing field and rejection of unsupported fault commands. No timing threshold
depends on a particular CI machine.
