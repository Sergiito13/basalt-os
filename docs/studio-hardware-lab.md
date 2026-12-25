# Studio hardware laboratory protocol

Opt-in --hardware-check on the desktop bridge selects BSF3. BSF1
(no args) and BSF2 (--diagnostics) retain their original packet shapes.
BSF3 uses the same framebuffer and 168-byte BSF2 diagnostic trailer,
then five bytes: ResourceMonitor HardwareStep (0-8), pixel ManualResult
(0-3), keyboard ManualResult (0-3), observed direction mask (0-15),
and whether the native Monitor page 4 is open (0/1).

The genuine host ResourceMonitor handles the same key protocol as the
existing simulator. The bridge labels its source simulated, never
supplies battery or hardware measurements, and no new hardware/data
capabilities are added. Its existing RAM-only card and fault injection
remain isolated. Native RGB/keyboard transitions are validated through
the bridge CTest. Merge the companion before Studio's BSST-013.
BSF2 filters the journal to the original event codes 0-30; BSF3
additionally carries codes 31-34 (step overrun, cancel requested,
app finished, app failed) from the real supervisor. No events are
fabricated by the protocol.