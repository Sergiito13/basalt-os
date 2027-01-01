# Bluetooth BLE — Phase A

The **Red** application, F3 (physical Fn+3), opens a BLE observer. Nothing scans on boot or when entering the screen. OK requests a single five-second passive legacy BLE discovery. The screen identifies the scan as passive (or SIMULADO on desktop) and displays up to eight advertising reports: optional announced local name (ASCII display, sanitized and bounded), RSSI in dBm when available, and up to three explicitly advertised service UUIDs. F1 / Fn+1 opens the advertised UUID detail; arrows navigate the list or UUIDs. Escape cancels a scan, closes details, or returns to Red. It is not a list of unique devices: the controller applies temporary duplicate filtering and advertisers may change addresses. No distance estimates, device identification guesses, tracking, GATT or characteristic enumeration are provided. Extended-only devices and names available only in scan responses may not appear. A missing UUID means not announced in this packet, not that the service does not exist.

## Safety and memory

- Observer-only NimBLE configuration, no central/peripheral/broadcaster, pairing security, application logging, bonding database, or scan requests. Explicit finite legacy GAP discovery with passive set.
- The parser accepts well-formed 16/32/128-bit advertised service lists and the UUID prefix of Service Data fields (never their data payload), rejects malformed fields, and discards all other bytes. It stores neither addresses nor raw packets; report limits are fixed. No files, NVS records, shell/event logs, network transmission, or history contain scan data.
- Cancel, back, lock, recovery, poweroff and session teardown discard report data. Lock returns to Red after unlock; there is no scan resume. The SDK worker cancels any in-flight discovery and stops/deinitializes the controller/host; it refuses new radio ownership until cleanup finishes. Failure to stop/deinit blocks both local radio providers until reboot.
- A conservative internal-heap guard is checked before BLE admission, and the Wi-Fi provider will not start/connect while the BLE worker is active or draining. BLE refuses admission if Wi-Fi is active/owned. There is no concurrent Wi-Fi/BLE activity in this phase.
- All scan state is external to LockFlow. The Wi-Fi configured provider pointer moves into the existing external inspector; LockFlow reuses the slot for the BLE inspector pointer. The renderer projects either inspector pointer without expanding UiState.
- Windows preview uses three fixed synthetic reports without any radio API. The firmware SD smoke profile excludes the BLE dependency and disables Bluetooth.

## Verification

Host regression tests cover malformed length/UUID boundaries, name sanitation, 16/32/128-bit formatting, result count and UUID caps, explicit start, cancellation, timeout, lock privacy, existing Wi-Fi navigation, and actual RGB565 rendering. Firmware builds use the pinned ESP-IDF 5.5.4 CI image. Hardware validation (Cardputer ADV: nearby passive legacy advertisements, no scan-request traffic, result/cancellation/lock teardown, heap before and after repeated scans, RF/Wi-Fi mutual exclusion) remains pending until a physical device is available. The admission thresholds are conservative guards, not measurements of runtime BLE heap.

Official SDK references:
- https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/api-reference/bluetooth/nimble/index.html
- https://github.com/espressif/esp-idf/blob/v5.5.4/components/bt/host/nimble/Kconfig.in
- https://github.com/espressif/esp-idf/blob/v5.5.4/examples/bluetooth/nimble/blecent/main/main.c
