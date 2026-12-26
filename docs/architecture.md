# Architecture

## Dependency rules and entry points

| Module | May consume | Responsibility |
| --- | --- | --- |
| core | Portable C++17 and its own headers | Session and input policy, apps, shell, files, service contracts and state |
| ui | Public core, private render helpers, generated Teide asset | Borrowed presentation state and RGB565 rows |
| simulator | Public core/UI and host APIs | Console, in-memory card, [Studio bridge](studio-bridge.md) and Windows preview |
| firmware | Public core/UI and ESP-IDF | Board resources, scheduling, physical input and transfers |
| tests | Subjects under test and synthetic providers | Observable behavior, including host-testable device logic |

Keep the platform adapters independent. Public headers must not expose private
implementation headers. Production does not depend on tests. Providers must
outlive their consumers, and borrowed UI state is valid only while its owners
are alive. See [ADR 0001](adr/0001-portable-core.md), the
[quality gates](quality-gates.md), [REF baseline](architecture/refactoring-baseline.md)
and [measured results](architecture/refactoring-results.md).

The [session projection](adr/0002-session-projection.md) borrows models
from `LockFlow`. Session expiry and quick lock precede the screen handlers
for settings, workspace and navigation. See [ADR 0003](adr/0003-text-and-dispatch.md)
for event ownership, text layout boundaries and resource measurements.

The root `CMakeLists.txt` supplies the desktop version. The console prints
`basalt::system_identity()` using static-lifetime views. Enabling pixel UI
adds the local bridge and, on Windows, the native preview. Each adapter maps
platform events to shared logic and decorates its own snapshots.
[ADR 0004](adr/0004-local-commands-and-input.md) describes local file
commands, text previews, keyboard batches and platform polling order.

The [source manifest and projection decision](adr/0002-session-projection.md)
describes the shared core inputs, profile order and model lifetimes.
`basalt/session_ui.hpp` projects the session into a borrowed `UiState`.
`simulator/src/preview_state.hpp` and the ADV adapter supply the remaining
platform behavior. The renderer still consumes the same public row API.

## Device build

The M5Stack Cardputer ADV uses an ESP32-S3FN8 in its Stamp-S3A module.
[Official M5Stack Cardputer ADV documentation](https://docs.m5stack.com/en/core/Cardputer-Adv).

The ESP-IDF project has its own entry point and registers the
shared core sources as an ESP-IDF component. The interactive runtime
reads its version from the ESP-IDF application descriptor. Device-specific code and FreeRTOS
belong to the device build. The desktop entry point uses the host
toolchain and the core stays free of ESP-IDF and FreeRTOS dependencies.

The ESP32-S3's physical internal SRAM capacity and the application's
available heap are separate figures. Static instruction and data
allocations consume some of that SRAM. Measure free heap on the device
with the actual firmware configuration.
[Espressif ESP32-S3 memory types](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/memory-types.html).

## Shared pixel renderer (architecture phase 1)

The public interface remains `basalt/pixel_ui.hpp`: each call renders one
240-pixel RGB565 row, with the existing brightness scaling and screen dispatch.
The private renderer files separate responsibilities:

- `pixel_ui.cpp`: public row dispatch and final brightness scaling.
- `render_primitives.cpp`: glyphs, text, outline and key hints.
- `render_chrome.cpp`: lock screen, menu, common header and footer.
- `render_terminal.cpp` composes Terminal and resolves shared text colors.
- `render_text.hpp` declares private text helpers and key hints.
- `render_welcome.cpp` draws the two welcome variants.
- `render_documents.cpp` renders Editor and Viewer.
- `render_system.cpp`: settings, file browser, monitor and recovery presentation.
- `render_apps.cpp`: application cards and utility presentation.

The shared source manifest `ui/render_sources.cmake` is used by the desktop
and the non-smoke ESP-IDF build. Private helpers remain outside the public UI
header. No new framebuffer, allocation, hardware operation or runtime behavior
was introduced.

On Cardputer ADV, the session loop and its cleanup ordering remain in
`runtime.cpp`. The keyboard bus controller is in `keyboard_controller.hpp`;
the read-only projection of session state into a display snapshot is in
`runtime_snapshot.cpp`. It can be exercised on the host without ESP-IDF.

`ui.render_equivalence` verifies 21 screens, four system accents, desktop and physical
keyboard presentation, and three deterministic state variants (504 frames) by
per-screen RGB565 digests based on the renderer at
`771d8ee` and subsequent reviewed visual changes. Each row also checks
its surrounding buffer sentinels.
`device.runtime_snapshot` verifies the device display state mapping for a
synthetic locked session. Existing screen and lifecycle tests remain in place.
This is simulator/host evidence, not physical hardware validation.

## Ciclo de vida de aplicaciones incluidas (fase 1)

`AppLifecycle` mantiene un propietario único en el núcleo compartido C++17:
reposo, primer plano, suspendida por bloqueo o recuperación. El estado no
persiste, no crea procesos ni carga binarios. Abrir establece el propietario;
cerrar libera la sesión una sola vez (vuelta al catálogo, fallo de arranque,
fallo de reloj o apagado). La selección, el orden y las favoritas permanecen
separados de los datos transitorios de calculadora, cronómetro, conversor y
subredes. Estos datos se limpian al finalizar. Monitor cierra y descarta su
muestra; Red libera su inspector y la instantánea temporal. Los buffers de
capacidad fija se reutilizan, no se afirma liberar SRAM estática ni aislar
fallos de memoria nativa.

El bloqueo suspende la sesión mientras conserva pantalla y estado; el PIN
correcto la reanuda. No se sondean apps en segundo plano. El cronómetro
monotónico conserva el tiempo transcurrido; un reloj ausente abre la vista
existente de recuperación y cierra su sesión. Un fallo inicial del inspector
lleva a recuperación de su subvista, sin destruir la sesión Red; Esc vuelve
a Red y permite intentarlo otra vez de forma explícita. No se cambia la
política de radio, la cancelación existente ni las credenciales/SD. Los
monitores abiertos desde terminal o ajustes mantienen su flujo anterior.

`core.app_lifecycle` prueba transiciones, 32 ciclos de apertura/bloqueo/cierre,
fallo y recuperación de reloj, monitor, y cancelación/recuperación del
inspector mediante proveedor sintético; no hay validación en placa aún.

## Registro de eventos (RAM)

`EventLog` mantiene un búfer circular de 32 observaciones tipadas del sistema,
con segundos monotónicos desde el arranque en ADV o desde el inicio de la
sesión del simulador. `I` indica información, `W` aviso y `E` error. Al llenarse
se descarta el evento más antiguo y aumenta el contador de perdidos.

- Monitor: página 5, últimas seis entradas, coloreadas por nivel.
- Terminal: `events` / `eventos`; `events 2` a `events 7` permite leer
  páginas anteriores de cinco entradas si existen, empezando por la más reciente.
- ADV: inicio, causa de reinicio si se conoce, problemas NVS, diagnósticos de
  RAM/flash/ajustes, cambios de estado microSD y fallos reales de periféricos.
  Los cambios de margen RAM durante Monitor aprovechan su lectura existente.
- Windows/Studio: inicio SIM; no se inventan mediciones ni fallos físicos.

El registro es volátil: se pierde en un reinicio físico o al cerrar el
simulador. Sobrevive a la reconstrucción de la sesión ADV tras un fallo de
periférico. No guarda PIN, comandos, rutas, direcciones ni contenido privado;
no escribe en flash/microSD ni realiza E/S propia. Ver [ADR 0006](adr/0006-volatile-event-log.md).

## Modo degradado

El estado degradado separa microSD no disponible o con E/S fallida, margen
crítico de RAM interna y fallo observado de un proveedor Wi-Fi ya solicitado.
El aviso persistente aparece en las cabeceras compatibles y Monitor (página 1)
muestra las causas activas. El registro RAM añade cada entrada/recuperación.
No hay reinicios, borrados, modificación del PIN ni sondeos de radio nuevos.

Las nuevas sesiones de Archivos, Editor y Visor se limitan mientras SD o RAM
estén degradadas; el trabajo abierto no se descarta por margen de RAM.
La recuperación de SD utiliza el resultado existente de metadatos. La RAM
usa el bloque contiguo actual: entrada <=16 KiB, salida >=32 KiB.
Wi-Fi solo cambia ante resultado confirmado del proveedor existente; no se
confunde desconexión intencional o ausencia de redes con un fallo. La siguiente
lectura satisfactoria puede recuperar el estado, sin iniciar acciones de radio
automáticamente. No constituye una garantía de ejecución ni validación física.
Ver [ADR 0007](adr/0007-degraded-mode.md).

El [gestor de capacidades](hardware-capabilities.md) proyecta evidencias del runtime y reutiliza el guardián de documentos sin iniciar E/S nueva.
