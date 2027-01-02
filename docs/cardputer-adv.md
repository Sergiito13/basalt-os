# Cardputer ADV integration

Branch **feature/cardputer-hardware-integration** targets the 8 MB Cardputer ADV. Interactive is the default. All three ESP-IDF 5.5.7 modes produce **basalt_cardputer_adv.bin** in separate build directories. Never identify a smoke image by filename alone.

**Previous final build stale.** The previous Windows and Linux test results and three offline IDF builds predate the repeat and redraw changes. Treat sizes, partition margins and final verification as pending until the root reruns the full checks on this exact source tree, including uncommitted files.

## HW-004 · First owner

On the ADV keyboard press Fn+1 at the create prompt. Enter a unique 12–19 character passphrase twice, pressing Enter after each. Use printable ASCII without spaces, at least one letter, a digit or punctuation, and six distinct characters. Fn+grave cancels setup. A mismatch restarts entry. The lock shows only dots. After setup enter the passphrase once more to unlock. Escape from the launcher or run lock in the terminal to relock. No serial enrollment, recovery password or automatic unlock is provided.

Only a missing **basalt_owner** namespace at boot permits enrollment. An existing namespace without an intact owner blob blocks access, including an interrupted first write. The single device task checks absence again, commits and reads back before accepting the record. Initialization, read, version, length, checksum, derivation and commit failures fail closed. There is no erase-on-error or reset shortcut. Keyboard desynchronization or display failure discards the session and pending entry. The retry timer survives these retries. Reboot clears the RAM-only delay and requires fresh authentication.

Version 1 stores a byte version, 16 random salt bytes, a 32-byte PBKDF2-HMAC-SHA256 verifier over UTF-16LE and a 32-byte SHA-256 checksum of the preceding bytes. The fixed 20,000 iterations are a provisional device cost. Measure latency and watchdog margin before deployment. Failed checks delay entry by 1, 2, 4, 8, 16 then 32 seconds, capped until success. Comparisons use mbedtls_ct_memcmp and entry buffers and scratch records are wiped. The temporary entropy source requires exclusive ADC use. See the HW-008 exclusion rule below.

This is a **UI lock**. The checksum detects damage and supplies no authenticity. Physical access may allow offline guessing, record replacement or complete erasure indistinguishable from first use. Neither the SD nor flash contents are protected by this feature. No secure boot, encrypted storage, tamper resistance or persistent rate limit is assumed. The desktop preview retains its separate credential implementation.

References for review are [NVS](https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32s3/api-reference/storage/nvs_flash.html), [RNG entropy sources](https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32s3/api-reference/system/random.html) and [Mbed TLS PKCS5](https://github.com/Mbed-TLS/mbedtls/blob/mbedtls-3.6.4/include/mbedtls/pkcs5.h).

## HW-005/006/008 · Device boundaries

- In the unlocked terminal use brightness 10 through brightness 100. LEDC timer 0 and channel 0 use 5 kHz and 10 bits. GPIO38 starts low until a completed frame, then defaults to full duty. The device skips preview pixel dimming. Dimming also pulses RGB power. RGB data is unused. Check flicker, RGB behavior and supply stability on a board. See [LEDC](https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32s3/api-reference/peripherals/ledc.html).
- Battery sensing defaults off. Wall clock and sleep support are unavailable. Device poweroff is disabled. There is no verified wake source. No Wi-Fi, SSH or external service is enabled. Desktop SSH constraints are unchanged.
- Open Archivos or type edit /sd/NOTES.TXT for an existing ASCII file up to 512 bytes. Navigate with Fn+punctuation, insert with normal keys and Enter, delete with Backspace. Changes stay in RAM by default. Fn+2 requests Save; confirmation grants a single new numbered copy (original preserved), unless storage was detached or unavailable. See the [controlled SD writer](sd-safe-write.md). Fn+grave twice discards dirty text. Unrestricted physical mutation and in-place replacement remain denied.
- Only unlocked interactive sessions attempt to mount SD. Check status and capacity every five seconds, unmount on failure and retry on the next interval. Relocking or losing the session requests unmount. Reopen files after a media change. No formatting, writable file opens or test mounts. The IDF FAT VFS itself is not a hardware write blocker. Keep writes disabled pending expendable-card validation.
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

## HW-007 · Offline interface diagnostics

Review of feature/basalt-cardputer-ssh-client at d9b7c7f found a station prototype. Its example only queries state. Calling start configures a RAM profile and initiates association. It lacks an integrated owner-only credential flow, verified lifecycle teardown and coordination with the entropy source. It is excluded. No credentials in defaults, source, shell, logs or SD. No scanning, association, sockets, real ping or SSH. Device SSH remains blocked pending a pinned authenticated backend, enforced host-key verification and protected credential handling.

CONFIG_BASALT_MOCK_NETWORK=y supplies the existing NetworkDiagnostics interface after unlock. Try ifconfig, ifconfig -a and ifconfig if1 in the terminal. Expect SIMULACION and the documentation address 192.0.2.1/24. Ping always fails. The normal image has a null provider. Any future live validation requires a separately approved owned network.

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

With a preinstalled offline SDK, run `bash tools/check-cardputer.sh <variant>` separately for each mode. The script prints a fresh `/tmp/basalt-adv.XXXXXXXX/` directory containing `sdkconfig`, `variant.defaults` and `build/`. Native temporary files last until cleanup. Docker removes them with the container. The script disables the component manager and checks ESP32-S3, both 8 MB flash settings, the 16384-byte main stack and effective options, including the generated stack protection and DNS cap. main.cpp checks the exact SDK version and security policy. CI prints build, size and application byte count. No artifacts, caches, flash dumps or serial captures are uploaded.

## HW-010 · Inventory and recovery

The compile column records the previous IDF pass only. I means interactive, D diagnostics and S smoke. Every current device build awaits a rerun.

| Feature | ADV implementation | Simulator or host mock evidence | Previously compiled | Physical status |
| --- | --- | --- | --- | --- |
| LCD | ST7789, strip DMA, idle suppression, cursor band | Pixel rows and mock transfers including failure | I/D before redraw change | Pending orientation, color, idle traffic and timing |
| Keyboard | TCA8418 mapping, FIFO validation, arrow holds | Fake bus, duplicate presses, wrap and cancellation | I/D before repeat change | Pending matrix, cadence and overflow |
| Owner | Enrollment, NVS verifier and retry delay | Deterministic store and clock, separate desktop credentials | I/D | Pending NVS, entropy, latency and reboot |
| Launcher and terminal | Shared navigation and shell | Desktop preview and core tests | I/D | Pending on-device input and rendering |
| Files and editor | Read-only SD, RAM edits | In-memory media and editor tests | I/D | Pending protected media, removal and relock |
| SD smoke | Single metadata probe | Build check only for hardware path | S | Pending absent and protected media |
| Brightness | LEDC backlight | Duty arithmetic, desktop pixel dimming | I/D | Pending PWM and RGB supply checks |
| Battery | Optional calibrated mV | Mock conversion and exclusion guard | D | Pending meter comparison |
| Interface status | Optional simulated ifconfig | Mock provider | D | Pending device display of simulation label |
| Live radio and SSH | Disabled | Simulation supplies no live transport | Excluded | Blocked |
| SD writes | One-shot authorized new files/folders; versioned copies; no overwrite | Controlled RAM provider and fault-injected publish protocol | Current CI pending | Physical validation pending |
| Clock and power | No wall clock, sleep, wake or shutdown | Desktop behavior separate | Disabled | Blocked |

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

- [ ] Record revision, source snapshot, SDK digest, variant, image hash, app bytes, partition headroom and stack high-water mark. Keep secrets and personal identifiers out of results.
- [ ] Start without SD. Check cold boot, all LCD corners, red/blue order, inversion, flicker, RGB power and brightness limits. Check key mapping, repeats, FIFO overflow, peripheral loss and return to lock.
- [ ] On a disposable unit check enrollment mismatch, cancel, retry deadlines, reboot, interrupted enrollment, damaged records and watchdog margin. Stop if access opens unexpectedly.
- [ ] Compare default unavailable status with diagnostic mV against an independent meter at verified safe test points. Record supply condition and deviation. Repeat after relock. Check simulated interface label and absence of radio activity.
- [ ] Check smoke failure without media. Only with verified write blocking and expendable media, check metadata, read, removal, reinsertion and relock unmount. Confirm unchanged media independently. Exercise mutation denials in mocks only.
- [ ] Record pass, fail or blocked per check with sanitized observations. Stop on unexpected writes, unstable power, overheating or loss of lock.

## Future writable-media gate (not enabled)

The shared Card interface already exposes explicit mutation and replace-text
operations. Simulator tests exercise them; the physical SdCard provider does
not override the read-only denials. None of the three firmware build profiles
bypasses this safeguard. This is not a hardware write blocker.

Keep a writable adapter as a separate review after the read-only bench passes.
Use expendable, backed-up FAT media. Require explicit enablement, reset to
read-only on remount or restart, and retain confirmation for deletion and
overwrite. Confine operations to the mounted card and invalidate writes after
removal, relock or any I/O failure. Check both device errors and original-file
preservation. For editor Save, write a temporary sibling and replace only
after successful write, flush and close, with rollback/recovery defined for
the FAT rename sequence. Do not promise atomicity across power loss.
Bench the adapter separately with interrupted writes, removed/reinserted cards,
full media, existing destinations, media errors and reboot. Compare contents
and directory integrity independently before considering enabling any writes.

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
