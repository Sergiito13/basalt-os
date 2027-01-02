# Basalt OS

Basalt OS is a pocket system project inspired by the volcanic basalt of the
Canary Islands. Its mascot is Peren, a Canarian gecko. Its visual identity draws
on basalt black, volcanic orange, and the landscapes of Teide.

The initial hardware target is the ESP32-S3-based M5Stack Cardputer ADV.
The [firmware and bench guide](docs/cardputer-adv.md) covers ESP-IDF 5.5.7,
FreeRTOS, offline builds and recovery. Hardware validation is pending.
  The [safe boot recovery guide](docs/safe-boot-recovery.md) explains the temporary
  recovery profile and its warm-reset boundary.
  The [session manager guide](docs/session-manager.md) documents Fn+8/F8 and
  the bounded work/application contexts.
[Official M5Stack Cardputer ADV documentation](https://docs.m5stack.com/en/core/Cardputer-Adv).

## Current scope

The C++17 desktop build includes a portable core and a console simulator
that prints the system name and version. The root `CMakeLists.txt` supplies
the version.
With pixel UI enabled, the [Studio bridge](docs/studio-bridge.md) and native
Windows preview exercise the shared session and renderer. See the
[architecture](docs/architecture.md) and [contribution guide](CONTRIBUTING.md).

The ADV firmware defaults to an interactive local lock and read-only SD access.
Calibrated millivolts and simulated interface diagnostics are opt-in. The
[Wi-Fi Inspector](docs/wifi-inspector.md) offers passive 2.4 GHz scans,
coverage readings and a channel view from Apps → Red. The inspector also offers an explicit, temporary WPA2/WPA3-Personal, open or OWE connection (including manual SSID) (see its limits and pending physical validation). The [Bluetooth BLE Inspector](docs/ble-inspector.md) offers a single explicit passive scan from Apps / Red (F3), with temporary advertisement details, no pairing or connections, and physical validation pending. [Safe display standby](docs/adv-standby.md) adds explicit lock-and-display-standby and bounded idle polling; physical validation is pending. SSH on the device, actual ESP light/deep sleep and unrestricted physical SD mutations remain unavailable. The [controlled microSD writer](docs/sd-safe-write.md) supports a single explicitly authorized new folder, empty file, note, editor copy or support report; physical validation is pending.

## Build and test

Run these commands from the repository root with CMake and CTest 3.21 or
later, Ninja, and a working C++17 compiler available on PATH. For MSVC,
use a Developer PowerShell session. If CMake needs an explicit compiler
selection, add a flag such as `-DCMAKE_CXX_COMPILER=clang++` on first configure.

### Windows (PowerShell)

```powershell
cmake --preset desktop-debug
cmake --build --preset desktop-debug
ctest --preset desktop-debug
.\build\desktop-debug\simulator\basalt_simulator.exe
```

### Linux

```sh
cmake --preset desktop-debug
cmake --build --preset desktop-debug
ctest --preset desktop-debug
./build/desktop-debug/simulator/basalt_simulator
```

See the [architecture](docs/architecture.md) and [roadmap](ROADMAP.md).
The [REF results](docs/architecture/refactoring-results.md) compare host
measurements and identify the firmware and board checks still pending.

## Basalt Shell v0.1.0

Open Terminal with Enter in the launcher. Type a lowercase command and press Enter.
The display keeps the most recent result and accepts up to 56 printable ASCII
characters per line. Left, Right and Backspace edit at the cursor. Long commands
scroll horizontally without changing the layout. PgUp/PgDn/End (Fn+4/5/6
on Cardputer ADV) browse previous output and return to the bottom. In the live view,
End moves to the end of the line. Up/Down
still recall commands. See the [Shell 2.0 roadmap](docs/shell-v2-roadmap.md).

Each Terminal session opens with the Teide in volcanic orange under a blue
ASCII sky. The right panel shows the BasaltOS wordmark, target hardware and
storage status; unavailable Wi-Fi or microSD information is shown as `--`.
The interactive prompt stays below the artwork, across the full width. Editing and
blank submissions keep the artwork visible; a suggestion menu only covers it
temporarily. The first command, including
`clear` or `limpiar`, replaces it. Exit and reopen Terminal to see it again.
On the device, the idle cursor toggles every 500 ms. Only the eight prompt
rows refresh, keeping the artwork static. Input restores the visible cursor.

Run the Windows preview with either command, unlock it and press Enter
on Terminal. The optional switch selects Peren for that preview process.

~~~powershell
.\build\desktop-debug\simulator\basalt_preview.exe
.\build\desktop-debug\simulator\basalt_preview.exe --peren
~~~

Both designs use the shared 240×135 renderer and its 5×7 monospace glyphs.
The preview displays #EF8B32 for the artwork. The device uses its RGB565
equivalent (0xEC46). Firmware defaults to Teide.

- Run net diag or red diagnostico for a passive local IPv4 snapshot: Wi-Fi link, IP, gateway and DNS. It sends no packets and does not check internet access. On Cardputer without a network provider all rows show No disponible.

- Mix [English and Spanish commands](docs/shell-bilingual-commands.md) in one
  session, e.g. `listar -l /sd`, `cd /sd`, then `teide`.
- `help`, `ayuda`, F1 and F2 list all 33 pairs. Press Enter on an empty
  line for the next page. Try `ayuda mv` or `help mover` for details.
- Tab keeps exact names and inserts a unique match. For ambiguous input, it
  shows up to four suggestions without changing the line. Tab can extend a
  safe common prefix; use Up/Down (Fn+arrows on Cardputer ADV) to select,
  Enter to accept without running and Esc to dismiss. Completion works with
  supported flags and quoted paths and keeps the text after the edited token.
- `history` lists recent commands; press Up to reach older entries.
- `pwd` prints the current directory. `cd PATH` changes it.
- `ls` lists the current directory. `ls PATH` lists another directory.
- `cat PATH` reads a text file. Names are case-sensitive.
- Up/Down recall up to 16 previous commands without consecutive duplicates.
  Down past the newest restores your draft. Ctrl+R (Fn+R on Cardputer ADV)
  searches the history; Enter takes a match without running it and Esc cancels.
- Home/End and Ctrl+Left/Right move in a line. Ctrl+Backspace/Delete remove
  words. On Cardputer, Fn+Shift+arrows and Fn+Backspace/Fn+Shift+Backspace
  provide those edits.
- `history off` disables recall and clears it; `history clear` erases it.
  The Windows preview supports an explicit `history save` for a narrow list
  of exact, harmless commands. It is off by default and stores no arguments.
- `clear` or F3 clears the display and input, keeping the directory and history.
- `exit` or Esc returns to the same launcher selection and resets the session.

Try these commands in order, starting at the virtual root `/`.

```text
ls
cd /sd
pwd
ls docs
cat readme.txt
cd docs
cat ./nota.txt
cat ../largo.txt
cat /sd/grande.txt
```

The Windows simulator initializes an in-memory card from the test files in
`core/src/card.cpp`. The shell only sees `/` and the card mounted at `/sd`.
It has no access to host paths, credentials, physical storage, networking or
command execution. Use `Shell{Card{false}}` in tests to simulate an absent card.

Repeated slashes and `.` are accepted. Each `..` moves up one directory and
stops at `/`. The card API limits paths to 48 bytes and names to 34 bytes.
The shell shows six rows of up to 34 characters. Longer results reserve the
last row for `... Salida truncada`, as in `largo.txt`. Files over 256 bytes
produce `Archivo demasiado grande` without displaying a prefix (`grande.txt`).

Use `ls -l` for sizes, `head` for a preview, `more` + Enter to page through a
text file and `df` for storage space. See [read-only microSD](docs/shell-read-only-sd.md)
and [Cardputer ADV](docs/cardputer-adv.md) for device enrollment and limitations. The Windows preview
can also use [file commands](docs/shell-file-operations.md) on its simulated card.
See [system controls](docs/shell-system-controls.md) for brightness, status,
the Archivos browser, locking and shutdown.
See [notes and search](docs/shell-notes-and-search.md) for literal search,
recursive filename lookup, the notes file and the Teide system card.
See [text tools](docs/shell-text-tools.md) for tail, the text editor and
removing empty directories.


#### Utilidades (Basalt Shell 2.0)

`tree/arbol`, `stat/detalle`, `du/tamano`, `rename/renombrar`,
`echo/mostrar`, `date/fecha`, `uptime/actividad`, `sleep/esperar`,
`sort/ordenar`, `uniq/unicos`, `diff/comparar`, `calc/calcular`,
`checksum/huella`, `version` y `reboot/reiniciar`.

`help/ayuda comando` y Tab describen los dos nombres. Enter avanza página,
Esc cancela operaciones activas. `checksum` es CRC32, no criptográfico;
`diff` compara por posición y `rename` no permite sobrescribir. Reinicio
requiere confirmación y solo se ofrece si la plataforma lo admite.
Consulta los tamaños, cuotas y fuentes de reloj en
[la hoja de ruta de la Shell](docs/shell-v2-roadmap.md#fase-4-utilidades-de-archivos-y-sistema).


#### Editor de texto 2.0

`edit/editar ruta` abre archivos UTF-8 de hasta 1.536 B. F1 (Fn+1 en ADV)
muestra los atajos. El editor incluye selección, portapapeles de sesión,
deshacer y rehacer, búsqueda y reemplazo confirmado, y resaltado básico
para TXT, LOG, JSON, INI, CSV y Markdown. F2 (Fn+2) propone guardar; Enter
confirma. En Cardputer los cambios viven en RAM por defecto. La [confirmación de una sola escritura](docs/sd-safe-write.md) permite guardar una copia nueva sin sustituir el original. Consulta los [controles y límites](docs/shell-v2-roadmap.md#fase-5-editor-de-texto-20).


#### Monitor del sistema

`monitor/recursos` abre cuatro páginas con memoria, actividad, almacenamiento y
estado disponible de los periféricos. Flechas cambia de página y Esc
vuelve a la terminal (con Fn en ADV). Se actualiza solo mientras está
abierto. El simulador distingue métricas del anfitrión de su microSD demo;
una métrica sin fuente fiable se muestra como «No disponible».
[Fuentes y límites](docs/shell-v2-roadmap.md#fase-6-monitor-de-recursos). [Presupuestos de recursos](docs/resource-budgets.md). La cuarta página muestra el informe de [diagnósticos del sistema](docs/verbose-boot.md), incluida la reserva de la partición de firmware y los resultados observados durante el arranque.


#### Identidad canaria y temas

`peren`, `teide`, `basalto`, `magma`, `caldera`, `aliseo`,
`tabaiba`, `tajinaste`, `gofio` y `chacho`. Elige estilo con
`tajinaste aliseo` o cambia la bienvenida con `tajinaste arte peren`.
Basalto sigue de fábrica. Usa `alias nombre comando` para atajos de
lectura o `set nombre valor` y `echo $nombre` para texto literal.
[Controles y persistencia](docs/shell-v2-roadmap.md#fase-7-identidad-canaria-y-personalización).

## Buscador global

Desde el escritorio desbloqueado, pulsa Tab para buscar aplicaciones, ajustes y ayuda de comandos. Las flechas arriba/abajo desplazan la selección, OK abre la aplicación o destaca el ajuste correspondiente, y Esc vuelve al escritorio. Los comandos muestran solamente su ayuda: no se ejecutan. El buscador es bilingüe, no consulta archivos ni historial, no conserva la consulta y no abre sesiones aparcadas. El acceso a Inspector Wi-Fi depende del proveedor disponible; en su ausencia, busca Red.

## Ajustes

Consulta los [controles de Ajustes](docs/settings.md): brillo, acento e información del equipo.

## Reloj del sistema

Consulta el [reloj civil](docs/system-clock.md): fecha, hora local, zona y ajuste manual confirmado. El estado no acredita tiempo verificado para TLS.
