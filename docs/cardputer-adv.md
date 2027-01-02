# Cardputer ADV integration

BasaltOS `develop` targets the 8 MB Cardputer ADV (K132-Adv). Interactive is the default. All three ESP-IDF 5.5.7 modes produce **basalt_cardputer_adv.bin** in separate build directories. Never identify a smoke image by filename alone.

**Firmware builds are not board validation.** The SDK baseline merged at `fc197645026edf2d71843c027772d8423d496150` passed Windows/Linux, instrumented host and all three ESP-IDF profiles (8/8 CI checks). Interactive app 1,392,320 B, free factory 1,229,120 B, linked DIRAM margin 163,625 B; diagnostics 1,404,416 B / 1,217,024 B / 163,385 B; smoke 338,272 B / 2,283,168 B / 267,629 B. These are historical CI measurements, not live heap, stack or current. Confirm the exact candidate build and its hash before a separately approved bench session. No board has been tested or flashed.

## HW-004 · First owner

On the ADV keyboard press Fn+1 at the create prompt. Enter a unique 12–19 character passphrase twice, pressing Enter after each. Use printable ASCII without spaces, at least one letter, a digit or punctuation, and six distinct characters. Fn+grave cancels setup. A mismatch restarts entry. The lock shows only dots. After setup enter the passphrase once more to unlock. Escape from the launcher or run lock in the terminal to relock. No serial enrollment, recovery password or automatic unlock is provided.

Only a missing **basalt_owner** namespace at boot permits enrollment. An existing namespace without an intact owner blob blocks access, including an interrupted first write. The single device task checks absence again, commits and reads back before accepting the record. Initialization, read, version, length, checksum, derivation and commit failures fail closed. There is no erase-on-error or reset shortcut. Keyboard desynchronization or display failure discards the session and pending entry. The retry timer survives these retries. Reboot clears the RAM-only delay and requires fresh authentication.

Version 1 stores a byte version, 16 random salt bytes, a 32-byte PBKDF2-HMAC-SHA256 verifier over UTF-16LE and a 32-byte SHA-256 checksum of the preceding bytes. The fixed 20,000 iterations are a provisional device cost. Measure latency and watchdog margin before deployment. Failed checks delay entry by 1, 2, 4, 8, 16 then 32 seconds, capped until success. Comparisons use mbedtls_ct_memcmp and entry buffers and scratch records are wiped. The temporary entropy source requires exclusive ADC use. See the HW-008 exclusion rule below.

This is a **UI lock**. The checksum detects damage and supplies no authenticity. Physical access may allow offline guessing, record replacement or complete erasure indistinguishable from first use. Neither the SD nor flash contents are protected by this feature. No secure boot, encrypted storage, tamper resistance or persistent rate limit is assumed. The desktop preview retains its separate credential implementation.

References for review are [NVS](https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32s3/api-reference/storage/nvs_flash.html), [RNG entropy sources](https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32s3/api-reference/system/random.html) and [Mbed TLS PKCS5](https://github.com/Mbed-TLS/mbedtls/blob/mbedtls-3.6.4/include/mbedtls/pkcs5.h).

## HW-005/006/008 · Device boundaries

- In the unlocked terminal use brightness 10 through brightness 100. LEDC timer 0 and channel 0 use 5 kHz and 10 bits. GPIO38 starts low until a completed frame, then defaults to full duty. The device skips preview pixel dimming. Dimming also pulses RGB power. RGB data is unused. Check flicker, RGB behavior and supply stability on a board. See [LEDC](https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32s3/api-reference/peripherals/ledc.html).
- Battery voltage sensing defaults off; validated percentage and charge state remain unavailable. Manual civil clock, local Wi-Fi inspector/connection, passive BLE, test audio, IMU and display safe standby are implemented in interactive/diagnostics; physical poweroff, ESP light/deep sleep, SSH and external services remain unavailable. See the feature boundaries below.
- Open Archivos or type edit /sd/NOTES.TXT for an existing UTF-8 text file up to 1536 bytes. Navigate with Fn+punctuation, insert with normal keys and Enter, delete with Backspace. Changes stay in RAM by default. Fn+2 requests Save; confirmation grants a single new numbered copy (original preserved), unless storage was detached or unavailable. See the [controlled SD writer](sd-safe-write.md). Fn+grave twice discards dirty text. Unrestricted physical mutation and in-place replacement remain denied.
- Only unlocked interactive sessions attempt to mount SD. Check status and capacity every five seconds, unmount on failure and retry on the next interval. Relocking or losing the session requests unmount. Reopen files after a media change. Read-only by default, with a one-shot explicit permission only for supported new objects/copies. No formatting, arbitrary mutation, replacement or deletion. The FAT VFS is not a hardware write blocker; before any physical write test use separately approved expendable media.
- CONFIG_BASALT_SD_SMOKE=y selects only a one-shot mount, metadata check and unmount. Application serial output reports success/failure only. No shell, listing, enrollment or LCD. Use only in a lab.
- The fixed ADV ST7789 configuration takes precedence over uncertain SIO dummy-bit readback. RDDID mismatch or read error is advisory. Initialization and transfer errors still fail the session. A callback releases each strip. Timeout requires IO teardown before reuse. Check [ESP LCD](https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32s3/api-reference/peripherals/lcd/index.html).


## Hardware references and translation

- [ADV pinmap](https://docs.m5stack.com/en/core/Cardputer-Adv#pinmap) assigns the LCD reset, DC, data, clock, CS and backlight to GPIO33–38 respectively. SPI2 remains dedicated to SD CS12, MOSI14, clock40 and MISO39.
- [M5GFX ADV detection](https://github.com/m5stack/M5GFX/blob/0.2.19/src/M5GFX.cpp#L1552-L1646) selects the inverted ST7789 with native 135 × 240, origin 52/40 and rotation 1. [Rotation math](https://github.com/m5stack/M5GFX/blob/0.2.17/src/lgfx/v1/panel/Panel_LCD.cpp#L120-L156) swaps axes and reflects the second offset, giving 40 and 240 − 135 − 52 = 53. [Panel defaults](https://github.com/m5stack/M5GFX/blob/master/src/lgfx/v1/Panel.hpp), [MADCTL bits](https://github.com/m5stack/M5GFX/blob/master/src/lgfx/v1/panel/Panel_LCD.hpp) and [LCMCTRL](https://github.com/m5stack/M5GFX/blob/master/src/lgfx/v1/panel/Panel_ST7789.hpp) give MV, MX, MH, BGR and LCMCTRL 0x0c. RGB565 words are sent high byte first. One 3840-byte DMA strip is reused after each completion notification.
- [ADV reader](https://github.com/m5stack/M5Cardputer/blob/master/src/utility/Keyboard/KeyboardReader/TCA8418.cpp) and [physical key table](https://github.com/m5stack/M5Cardputer/blob/master/src/utility/Keyboard/Keyboard.h) define the 7 × 8 to 4 × 14 remap. Poll 0x34 on SDA8/SCL9. INT11 is unused. [TI register definitions](https://www.ti.com/lit/ds/symlink/tca8418.pdf) specify overflow bit 3 and a ten-event FIFO. Duplicate presses are ignored until release. Invalid batches, overflow and I/O loss discard held state.
- The adapter maps Fn+grave to Escape, Fn+1/2/3 to help, commands and clear, and Fn+semicolon/comma/period/slash to up/left/down/right. Unsupported chords are suppressed. These mappings do not grant access to locked applications.
- Hold Fn and one accepted arrow for 400 ms, then repeat at most once per empty poll with at least 100 ms between repeats. Missed intervals are skipped. Release, another key, a screen change, rejected movement or a lost batch ends the hold. Text, Enter, Escape, Tab, Backspace and function actions remain single press.
- First paint, screen transitions and changed content use full frames. Static views including lock notices send no idle strips. A blinking lock field refreshes only rows 88–96 every 500 ms, in strips of eight rows and one row. A new session starts with a full paint after an error.

## Offline checks

From the repository root in PowerShell with LLVM-MinGW, Ninja and CMake on PATH, run the following. The IPv4 loopback test is deliberately excluded. The device tests use the shared LockFlow, in-memory media, a fake clock and deterministic backend. They exercise state and error handling without testing actual NVS or cryptographic implementations.

```powershell
foreach ($mode in 'Debug','Release') {
    $dir = "build/desktop-$($mode.ToLower())"
    cmake -S . -B $dir -G Ninja -DCMAKE_CXX_COMPILER=clang++ "-DCMAKE_BUILD_TYPE=$mode" -DBUILD_TESTING=ON
    cmake --build $dir -j 4
    ctest --test-dir $dir --output-on-failure -E windows_ipv4_loopback
}
```

## HW-007 · Local radio and interface diagnostics

- **Wi-Fi:** Apps > Red > Fn+2; passive 2.4 GHz scans only, bounded 24 results. Explicit Fn+1 station association permits WPA2/WPA3/transition with WPA3 required, OWE and open with warnings; hidden/manual SSID via Fn+3. 20-second association/DHCP bound, RAM-only credentials, no automatic association or downgrade. IPv4 assigned is not Internet or portal authorization. Enterprise, WEP/WPA-TKIP, WPS, DPP, captive portals, remote services and SSH are outside this phase. See [Wi-Fi inspector and connection](wifi-inspector.md).
- **BLE:** Apps > Red > Fn+3, OK starts a single five-second passive legacy advertising scan (no connections, pairing, active requests or persistent addresses). Up to 8 reports and 3 advertised UUIDs per report; simulated on host. See [BLE inspector](ble-inspector.md).
- Both radios are disabled at boot and mutually exclusive. Cancel, leaving the view, lock and recovery discard session data and require verified shutdown; a second bounded cleanup pass is allowed, persistent uncertainty blocks both radios and quiescent standby until explicit restart. No automatic reboot. The provider has conservative heap admission guards, not board measurements.
- `CONFIG_BASALT_MOCK_NETWORK=y` in diagnostics supplies only simulated interface status (`ifconfig`, `ifconfig -a`, `ifconfig if1`, documentation address 192.0.2.1/24). Ping always fails. This is separate from the explicit Wi-Fi connection screen, which may actually associate on ADV. No automatic Internet probes. Any RF or connection test requires a separately approved owned network.

## Local peripherals and civil time

- **Audio:** unlocked desktop > Fn+2 > Sonido. Explicit Enter plays an original 750 Hz, 120 ms tone, default 10%, limited 0–30%; zero does not initialize codec. ES8311 shares keyboard I2C; I2S TX only, no microphone, recording, automatic sound or general player. Failures latch unavailable; shared bus teardown remains ordered. The host provider is synthetic. [Audio detail](adv-audio-driver.md).
- **BMI270:** Monitor > diagnostics hardware page > Fn+3. OK starts/stops a bounded 30-second six-axis measurement; pitch/roll approximate gravity only. No compass, calibration, persistence or background sampling. Verify identity before configuration and cleanup on shared I2C; unresolved stop remains unavailable. [Sensor manager](sensor-manager.md).
- **Clock:** unlocked terminal `date`, `date status`, `date zone canarias|madrid|utc` and `date set YYYY-MM-DD HH:MM:SS confirm`; date/time manual UTC, RAM-only, not host or SDK wall-clock modification. No persistent RTC assumption, automatic NTP or trusted time for TLS. Reboot loses manual time; monotonic deadlines are separate. [System clock](system-clock.md).
- **Safe standby:** Settings > Battery, save idle timeout with Fn+2; select Reposo seguro, OK or Fn+3. Screen off and lock; wake consumes first key (including repeats/modifiers), then normal authentication. Reduced idle polling only when all peripherals are confirmed inactive. No ESP light/deep sleep, physical poweroff or measured battery saving. [Standby](adv-standby.md).
- **microSD:** Monitor > second page > Fn+2, one action-specific permission, 30 s maximum, bound to observed mount and normalized path. New directory/empty file or numbered note/support/editor copy only; never overwrite. Path and permission checked at commit; failures, lock or media change revoke, no automatic retries; bounded traversal/time are cooperative between SDK calls. Original preservation and uncertain or orphaned outputs are handled explicitly, not guaranteed atomic against power loss. [Controlled SD writer](sd-safe-write.md).

## HW-008 · Voltage only

CONFIG_BASALT_BATTERY_MV=y enables a fresh sample on unlocked status. [M5Unified 0.2.21](https://github.com/m5stack/M5Unified/blob/0.2.21/src/utility/Power_Class.cpp#L534-L542) specifies GPIO10, ADC1 and ×2. IDF 5.5.7 maps this to [channel 9](https://github.com/espressif/esp-idf/blob/v5.5.7/components/soc/esp32s3/include/soc/adc_channel.h). Use [oneshot](https://github.com/espressif/esp-idf/blob/v5.5.7/components/esp_adc/include/esp_adc/adc_oneshot.h) at 12 dB with [curve fitting](https://github.com/espressif/esp-idf/blob/v5.5.7/components/esp_adc/include/esp_adc/adc_cali_scheme.h) and [calibrated mV](https://github.com/espressif/esp-idf/blob/v5.5.7/components/esp_adc/include/esp_adc/adc_cali.h). Double only the calibrated pin voltage. No percentage, charging inference, raw fallback, sleep or wake.

Only app_main calls these paths. Enrollment enables temporary entropy, fills the salt and disables entropy synchronously before unlock. No ADC handle exists then. The process-wide phase guard rejects nested access and permanently bars entropy before the first ADC allocation, across relocks and peripheral retries. Each sample releases calibration and unit handles. Initialization, saturation, read, conversion or teardown failure latches unavailable until reboot. The guard is single-task state, not a mutex. Keep this option off if adding another consumer, RF or another task until exclusion is re-established. See the [S3 implementation](https://github.com/espressif/esp-idf/blob/v5.5.7/components/bootloader_support/src/bootloader_random_esp32s3.c) and RNG requirements above.

## HW-009 · Reproducible build checks

From the repository root with the exact release image already cached, run in Bash. CI pulls the verified immutable [SDK index digest](sdk-security-baseline.md) before isolation. The local image must already be cached; this command neither pulls nor flashes.

```sh
image="$(python3 tools/read-sdk-pin.py)" || exit 1
for variant in interactive smoke diagnostics; do
  docker run --rm --pull=never --network none -v "$PWD:/src:ro" -w /src \
    "$image" bash tools/check-cardputer.sh "$variant" || exit 1
done
```

With a preinstalled offline SDK, run `bash tools/check-cardputer.sh <variant>` separately for each mode. The script prints a fresh `/tmp/basalt-adv.XXXXXXXX/` directory containing `sdkconfig`, `variant.defaults` and `build/`. Native temporary files last until cleanup. Docker removes them with the container. The script disables the component manager and checks ESP32-S3, both 8 MB flash settings, the 16384-byte main stack and effective options, including the generated stack protection and DNS cap. main.cpp checks the exact SDK version and security policy. CI prints build, size and application byte count. Candidate artifacts are described in [candidate bundle](#candidate-bundle-for-review); no caches, source/config dumps, flash dumps, serial logs or credentials are uploaded.

## HW-010 · Inventory and recovery

I = interactive, D = diagnostics, S = smoke. The last cited SDK CI compiled all three profiles; the rows below describe enabled components, not successful on-device tests. All physical status remains pending.

| Feature | ADV implementation | Simulator or host evidence | Profile | Physical status |
| --- | --- | --- | --- | --- |
| LCD / keyboard | ST7789 strip DMA / TCA8418 validated FIFO | RGB565, fake bus, repeat, transfer fault | I/D | Pending |
| Owner / launcher / terminal | NVS verifier, local session | Synthetic store and UI policy | I/D | Pending |
| Files / safe SD write | Read-only default; one-shot new copies only | RAM provider and fault injection | I/D | Pending |
| SD smoke | Single metadata probe, no UI | Build check | S | Pending |
| Battery | Optional calibrated mV, no percentage | Mock conversion and exclusion | D | Pending |
| Simulated network diagnostic | Mock ifconfig labels | Mock provider | D | Pending |
| Wi-Fi / BLE | Explicit STA / passive observer, exclusive teardown | Synthetic SDK calls and parser | I/D | Pending |
| Audio / sensors | Test TX tone / BMI270 six axes | Synthetic bus and transport | I/D | Pending |
| Clock / standby | Volatile civil time / panel off, authenticated wake | Deterministic clock and BSF1 | I/D | Pending |
| SSH, Enterprise, portal, deep sleep, poweroff | Not implemented | No live provider | Excluded | Blocked |

Before any separately authorized bench session identify the K132-Adv board and revision, USB data cable, stable supply, isolated test owner, suitable meter and optional write-blocked expendable FAT media. Remove personal media. Keep the official [Cardputer-Adv M5Burner factory restoration guide](https://docs.m5stack.com/en/guide/cardputer_adv/restore_factory) available. Verify the ADV image and port before recovery. Restoration may destroy owner data and requires separate approval. Stop on model mismatch, uncertain port or repeated resets. No automatic erase or recovery.

### Flash from source only after separate bench authorization

Rehearse the build with the board disconnected in a native Bash shell with the pinned IDF 5.5.7 environment active. Start at the repository root. Confirm the branch, reviewed source including local changes and approved mode. Replace the placeholders. Use a fresh persistent output directory outside the checkout for each build. This example selects interactive for first boot.

```bash
set -euo pipefail
git rev-parse --verify HEAD # compare with the separately approved review commit
git status --short
idf.py --version
export IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0
out='<absolute-new-build-directory>'
mkdir "$out"
cd firmware/cardputer-adv
idf=(idf.py -B "$out/build" -DSDKCONFIG="$out/sdkconfig" -DSDKCONFIG_DEFAULTS="$PWD/sdkconfig.defaults")
"${idf[@]}" build size
grep -Fx 'CONFIG_IDF_TARGET="esp32s3"' "$out/sdkconfig"
python "$IDF_PATH/components/partition_table/gen_esp32part.py" \
    "$out/build/partition_table/partition-table.bin" "$out/partitions.csv"
python ../../tools/check-app-budget.py "$out/partitions.csv" \
    "$out/build/basalt_cardputer_adv.bin" "$out/sdkconfig"
python ../../tools/check-sdk-security.py "$out/sdkconfig"
if grep -E '^CONFIG_BASALT_(SD_SMOKE|MOCK_NETWORK|BATTERY_MV)=y$' "$out/sdkconfig"; then exit 1; fi
sha256sum "$out/build/basalt_cardputer_adv.bin"
```

Stop here for an offline rehearsal. Flashing replaces firmware and can affect stored data. Proceed only with explicit authorization for that board and build, after verifying K132-Adv markings, revision, ESP32-S3, 8 MB flash, stable power, no SD and the unique USB serial port. Stop on uncertainty. In the same shell use IDF's generated bootloader, partition table and application offsets. Never write the app alone at offset zero.

```bash
port='<verified-serial-port>'
"${idf[@]}" -p "$port" flash
"${idf[@]}" -p "$port" monitor
```

Exit the monitor with Ctrl+]. Check for a stable lock or first-owner prompt before any separately approved enrollment. Do not erase NVS or retry a failing boot automatically.

## HW-011 · Physical checklist (all pending)

- [ ] Record model/revision, approved candidate review commit, SDK digest, profile, each segment hash and size, flash slot headroom and physical stack high-water mark. Confirm the source and artifact identity independently. Never record secrets or personal identifiers.
- [ ] Start without SD. Check cold boot, all LCD corners, red/blue order, inversion, flicker, RGB power and brightness limits; key mapping, repeats, FIFO overflow, peripheral loss and return to lock.
- [ ] On a disposable unit, check enrollment mismatch, cancel, retry deadlines, reboot, interrupted enrollment, damaged records and watchdog margin. Stop if access opens unexpectedly.
- [ ] Compare diagnostic mV with independent meter; default percentage unavailable. Confirm diagnostic mock interface label and no automatic radio activity.
- [ ] On separately approved owned 2.4 GHz network: passive survey; WPA2, WPA3, OWE and open warnings; reject wrong key or unavailable DHCP, cancel/lock and repeated close; measure free heap/stack and verify no automatic connection or fallback. Do not expose keys or AP identifiers in reports.
- [ ] On separately approved BLE test emitter: passive five-second discovery, announced UUIDs, cancellation/lock, Wi-Fi exclusion, bounded cleanup, baseline and post-test heap. No pairing or tracking.
- [ ] Audio: explicit low-volume tone, zero silence, headphone cutover and keyboard shared I2C; stop on unexpected continuous audio or heat.
- [ ] IMU: idle no measurement, six axes, approximate tilt, 30 s stop and shared bus behavior. Compare stationary orientation; no calibration claim.
- [ ] Clock: unset, manual UTC/zones, monotonic deadlines unchanged, reboot loses manual time; no TLS authority.
- [ ] Safe standby: 30 wake cycles, first key consumed, normal unlock; check panel order, FIFO/latency and current at controlled brightness/radio conditions, no deep-sleep claim.
- [ ] SD: without media and with separately approved expendable backed-up FAT card; read-only first, mount/remove/reinsert/lock; physical writes only after separately approved bounded one-shot copy/new directory tests, original file comparison, full-card/error/power interruption recovery. No destructive tests on personal media.
- [ ] Record pass, fail or blocked for each item with sanitized observations. Stop for unexpected writes, unstable power, overheating, unexpected radio state or loss of lock. No automatic reset/erase/retry.

## Candidate bundle for review

The Cardputer ADV CI stages a candidate only after successful build, generated configuration and flash-budget checks. Each profile archive `basalt-adv-candidate-<variant>-<checkout-commit>` contains the three validated factory-layout segments, `manifest.json` and the BMI270 redistribution notice. For the initial readiness PR, only a same-repository `feature/adv-board-readiness` PR may produce a candidate automatically; other PRs use normal merge-checkout build gates without artifacts. Pushes to develop and explicit workflow dispatch may also export. The ADV candidate workflow checks out the exact approved PR head (or push/dispatch commit), verifies `git rev-parse HEAD` against that expected SHA and uses it in the manifest and artifact name. Host CI retains its normal PR merge-checkout policy; do not confuse that synthetic merge SHA with the candidate. Confirm the candidate SHA against the workflow and approved review. No OTA data is expected in the current factory-only layout, and unexpected offsets, files, partitions or image hashes block export.

The manifest records the pinned SDK version/index/platform digests, chip, flash mode/frequency, flash capacity, factory capacity, and every segment filename, byte count, SHA-256 and offset. These are build provenance and integrity claims, not a signature, physical board identification or flashing authorization. The bundle is NOT a merged whole-flash image. Existing NVS and PHY data are not included. Candidate retention is seven days; no release or hardware actions are performed by CI. Use Studio's read-only candidate validation before any separately authorized physical test.

### Barra de estado y ahorro manual

Los iconos de Wi‑Fi, Bluetooth y batería comparten la esquina derecha. En el
simulador el nivel es de demostración. En la placa, cuando no hay un proveedor
de porcentaje verificado, se muestra `?`: el voltaje de Diagnóstico no confirma
ni el porcentaje ni que esté cargando. No se enciende ninguna radio solo para
actualizar la barra.

En **Ajustes → Batería**, **OK** o las flechas cambian el modo; **Fn+2** guarda y
**Fn+`** vuelve sin aplicar el cambio pendiente. En modo manual el brillo no
supera el 35% y la pantalla se apaga a los 30 s de inactividad. Un brillo
preferido inferior sigue respetándose. No se altera el brillo guardado, se
duerme la CPU ni se detiene Wi‑Fi. Al desactivar el ahorro vuelven los ajustes
habituales. El color de ahorro toma el acento del sistema.

### Isla de avisos

El centro de la barra muestra durante dos segundos «Ahorro activo»,
«Sin ahorro» o «Guardado» tras guardar. No mueve los iconos y desaparece sin
alterar pantalla, PIN ni entrada de teclado. El borde usa el acento activo.

Para incorporar avisos de apps, añade un evento a `HeaderNotice`, asígnale una
etiqueta corta en el renderizador y emítelo desde el controlador con
`LockFlow::post_header_notice`. No pases texto dinámico: solo se muestran
etiquetas predefinidas. El último aviso reemplaza al anterior; no hay cola.
No se conservan avisos al bloquear o apagar.

### Battery saver

In Settings → Battery, use Left/Right or OK to cycle between automatic at
20% (factory default), 40%, 60%, Manual, and Off. Save with Fn+2; going back
without saving discards the change. When active, saver caps the backlight at
35% and screen idle timeout at 30 seconds; existing lower settings are kept.

Automatic mode turns on at or below the selected threshold and turns off at
five percentage points above it. A missing reading cannot trigger automatic
saver. The Cardputer ADV build does not provide a validated percentage yet:
a calibrated voltage reading is not itself a percentage. Manual mode works
without any reading. Tests inject validated percentages into the shared
controller and verify transitions, persistence, and notices without assuming
physical battery behavior.
