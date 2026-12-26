# Storage laboratory (BSF5)

This mode is host-only and opt-in: run the existing `basalt_studio_bridge`
with `--storage-lab`. The bridge keeps the same isolated RAM card, genuine
LockFlow, Monitor, StorageManager, boot trace and RGB565 LCD renderer. It
does not open a disk, card reader, serial port, network, NVS or physical
device. Default BSF1/2/3/4 behavior and frame lengths remain unchanged.

## Simulation

- Default 8 GiB; choose 8, 32 or 64 GiB. Capacity changes the quota only, not
  memory allocation. The fixed RAM demo files determine occupied bytes.
- Remove/insert exercises the same storage-change invalidation as other
  host modes; an intentionally ejected card stays unmounted on reinsertion
  until explicit reconnect through the native manager.
- File-read failure returns a real provider I/O error with zero bytes.
  Metadata failure returns I/O and clears the actual manager measurement.
- Cleanup failure retains a simulated pending state; reconnect refuses it.
  Clear the fault and press OK to retry, not to bypass the pending state.
- Only native Monitor poll samples advance by its normal interval per lab
  request, to observe metadata immediately. Session/lock/event clocks
  remain host monotonic; there is no claimed physical timing.
- Real hardware teardown, SPI, FAT and latency are still unverified.

## Wire contract

One control byte yields exactly one 64,996-byte reply (8-byte BSF5 header,
64,800 RGB565 bytes, existing 168-byte diagnostics, 20-byte storage trailer).
The trailer carries provider state (byte 0), flags (1: present, read fault,
metadata fault, cleanup fault, native manager active, confirmation,
permission, actual measurement valid in bits 0..7), manager state (2),
last native Card::Error (3), total (4..11) and free (12..19) as unsigned
64-bit little-endian bytes. When manager is inactive state/result are zero;
when measurement is invalid both quantities are zero and the valid flag is
clear. A genuine zero free reading is distinct from N/D.

Commands 148/149/150 select 8/32/64 GiB; 151/152 remove/insert;
153/154 fail/restore reads; 155/156 fail/restore metadata; 157/158
fail/restore cleanup. Commands are rejected by older modes and discarded
during the normal boot trace. Normal key commands are unchanged.
There are no automatic eject/reconnect commands: navigate Monitor page 2,
press Fn+2/F2, then interact with the real manager using OK/Esc.

Run `ctest --test-dir build/desktop-debug -R "simulator.studio_(bridge|energy_lab|storage_lab)|ui.storage_manager" --output-on-failure`.
The actual bridge test covers capacity, metadata failure, pending cleanup,
failed retry, explicit eject/reinsert/reconnect, unexpected removal,
and version isolation. The provider test covers actual read errors and
restoration. No firmware source or partition change.
