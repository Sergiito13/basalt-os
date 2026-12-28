# Estrategia de pruebas

Antes de mover lógica registra entradas y salidas observables en la API o
ejecutable real. Si falta un caso, añade una prueba que pase sobre la versión
anterior. Ejecuta el mismo caso después y revisa efectos secundarios, número
de llamadas y orden de liberación. Usa proveedores locales deterministas,
sin tiempos de espera arbitrarios ni credenciales o archivos personales.

| Cambio | Oráculo y regresión mínima |
| --- | --- |
| Flujo, eventos y apps | `core.lock_flow`, `core.app_lifecycle`, teclado ADV, reanudación, vuelta, cancelación, fallo de reloj y sesión cerrada |
| Pantalla y simulador | `ui.render_equivalence`, `ui.boot_trace`, `device.runtime_snapshot`, `simulator.preview_flow` en Windows y `simulator.studio_bridge` sobre BSF1. Verificar también los estados de entrada y redibujos parciales |
| Shell, rutas y editor | Catálogo y casos por comando, paginación, límites de rutas, lectura parcial, guardado rechazado y retirada durante bloqueo. Distinguir memoria simulada de SD física de solo lectura |
| Ajustes y acceso | `core.settings_integrity`, `core.settings_recovery`, propietario, estado tras fallo de escritura, versiones anteriores, reinicio y acceso denegado |
| Recursos y adaptadores | `core.stability_*`, `device.peripheral_recovery`, `ui.resource_monitor`, sondeo ausente, agotamiento simulado y limpieza fallida |

## Host

Desde la raíz, con CMake ≥ 3.21, Ninja y compilador C++17 en PATH. Los comandos
sirven para shells POSIX y PowerShell. En LLVM-MinGW se puede añadir
`-DCMAKE_CXX_COMPILER=clang++` a ambas configuraciones iniciales.

~~~sh
cmake --preset desktop-debug
cmake --build --preset desktop-debug --parallel 2
ctest --preset desktop-debug -j 2
cmake -S . -B build/desktop-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DBASALT_BUILD_PIXEL_UI=ON
cmake --build build/desktop-release --parallel 2
ctest --test-dir build/desktop-release --output-on-failure --no-tests=error -j 2
~~~

Para iterar, filtra CTest con `-R` y confirma que se ejecuta el caso buscado.
Repite la suite aplicable antes de entregar. La consola del [README](../README.md)
verifica identidad. El [puente Studio](studio-bridge.md) verifica el protocolo
local y el preview Win32 tiene sus propios adaptadores. Documenta por separado
cualquier inspección visual manual y las plataformas que no se ejecutaron.

## Manifiestos y proyecciones

- `build.source_manifest` funciona con y sin UI. Para la variante mínima
  configura otro directorio con `-DBASALT_BUILD_PIXEL_UI=OFF` y conserva
  `-DBUILD_TESTING=ON`. Este control comprueba el registro de fuentes de
  ADV en host. Sigue siendo obligatorio comprobar los tres enlaces IDF.
- `ui.session_projection` recorre las 21 pantallas mediante teclado y APIs
  públicas de sesión. Contrasta los dos adaptadores con los modelos vivos,
  incluyendo reintento de acceso, ahorro de batería, encabezado, brillo,
  tarjeta presente y ausente, recuperación sin reloj y datos de demostración.
  Mantener las [diferencias intencionadas](adr/0002-session-projection.md).
  Para el perfil ASan/UBSan de [calidad](quality-gates.md), añade el destino
  `basalt_ui_projection_test` y el filtro `ui[.]session_projection` al comando
  de CTest junto a los demás casos.
- `ui.render_equivalence` protege los píxeles del renderizador. Si cambia
  una proyección, comparar también los frames de las mismas secuencias en
  ambas revisiones, por adaptador. Para cada muestra recorrer las 135 filas
  con `render_row` y comparar los 240 valores RGB565 de cada una. Evitar
  comparar directamente bytes de estructuras con punteros y padding.

## Composición de texto y despacho

Antes de modificar los [contratos de pantalla y sesión](adr/0003-text-and-dispatch.md),
ejecuta en la revisión de partida y tras el cambio los mismos casos con el
mismo compilador y configuración. Ejemplo para Windows tras compilar Debug.

~~~powershell
ctest --preset desktop-debug -R 'ui[.](text_surfaces|render_equivalence|session_projection)|core[.](lock_dispatch|lock_flow|app_lifecycle|settings_|stability_)' --no-tests=error -j 2
./build/desktop-debug/tests/basalt_text_surfaces_test.exe build/antes.bin
# Tras recompilar la otra revisión con los mismos casos
./build/desktop-debug/tests/basalt_text_surfaces_test.exe build/despues.bin
py -3 -B -c "from pathlib import Path; assert Path('build/antes.bin').read_bytes() == Path('build/despues.bin').read_bytes()"
~~~

- `ui.text_surfaces` usa modelos activos, seis temas, dos teclados, ambas
  fuentes de lectura, historial, paleta, sugerencias, desplazamiento,
  selección, búsqueda UTF-8 y confirmación. Comprueba las regiones de
  parpadeo y el cursor fijo del Visor. La captura opcional intercala por
  fila cursor apagado y encendido en RGB565 nativo. En Windows x86_64,
  `7f91300` y el resultado de REF-005 coinciden en 528 fotogramas
  (34214400 bytes). SHA-256 de la captura
  `a354a1d951468e0ffb6d3a704302d2ef7d314fec9607849ce1ec3742e9b0df81`.
- Se mantienen los 504 casos de `ui.render_equivalence` y las referencias
  originales. La comparación local adicional de REF-003 con ambos
  adaptadores volvió a coincidir para 56 fotogramas (3628800 bytes).
  SHA-256 de esa secuencia
  `ed1278ba090fc20f8c5cba7d4359cbeb484d855a2c1037dfbd16ba00b5b6d74e`.
- `core.lock_dispatch` funciona también sin UI. Observa el estado durante
  la escritura, el rechazo, el reintento, la publicación de favoritos y
  el aviso de guardado. Cubre la prioridad del vencimiento al salir de
  una app o guardar, el bloqueo rápido en la prueba de teclado y la vuelta
  a un borrador con confirmación abierta.
- Añade `basalt_text_surfaces_test` y `basalt_lock_dispatch_test` a los
  destinos del perfil con sanitizadores y selecciona sus casos en CTest.

## Comandos locales y adaptadores

- `shell.local_documents` y `shell.utility_limits` verifican las diferencias
  [de lectura y rutas](adr/0004-local-commands-and-input.md), también sin UI.
  Mantén el catálogo bilingüe, historial y autocompletado en la selección.
- `device.cardputer_input` inyecta pérdida de eventos y fallos en la
  confirmación final del lote. Ejecuta también `device.peripheral_recovery`,
  `device.cardputer_owner` y `simulator.studio_bridge`. El último ejecuta el
  binario contra solicitudes BSF1 durante y después del arranque.
- `simulator.windows_input` prueba la traducción de teclas cuando se compila
  el preview Win32. La pérdida de foco y los tiempos reales requieren una
  sesión interactiva aparte.

## Reinicios y fallos de lectura

- `ui.file_viewer` cierra durante una página pendiente. `shell.local_documents`
  alterna búsquedas con líneas y recuentos, reinicia tras errores y vuelve
  a abrir Archivos. Ver [costes y límites de host](resource-budgets.md).
- `core.card_stream` usa un proveedor sintético que puede comunicar un fallo
  parcial, longitud superior al destino o falta de progreso. `Card::read_block`
  devuelve cero bytes en error y conserva la causa original. Si el proveedor
  comunica éxito con una longitud excesiva, devuelve error de E/S. Una
  lectura sin progreso sigue dependiendo del contexto de cada consumidor.
  Descartar siempre el destino en error. El proveedor debe respetar la
  capacidad al escribir, antes de devolver su recuento.
- `device.peripheral_recovery` comprueba la cadencia antes, durante y después
  de la vuelta del contador, invalidación de la caché, desmontaje único,
  reintento y recuperación ante metadatos incoherentes. Completar con
  `core.settings_integrity`, `core.settings_recovery` y los casos de
  estabilidad para cubrir formatos, escrituras rechazadas y retirada de
  medios durante una sesión bloqueada.

## Resistencia integrada

Ejecutar tras compilar el preset correspondiente:

~~~sh
ctest --preset desktop-debug -R '^core[.]integrated_endurance$' -V
ctest --preset desktop-release -R '^core[.]integrated_endurance$' -V
~~~

El caso complementa (sin sustituir) los 256 ciclos de estabilidad, las
1.000 alternancias de sesiones, los 128 ciclos sleep/draft y los 1.000
reintentos acotados de periféricos. Usa el mismo `Rig` con `LockFlow`,
`PreviewPower` y `SimCard`, una sola sesión y reloj virtual determinista.
A diferencia de las alternancias de propietarios aparcados, completa el
cierre y reapertura de aplicaciones y documentos en cada vuelta:

- 384 ciclos; cierre de Calculadora, borrador descartado explícitamente,
  nueva búsqueda incremental cancelada mediante bloqueo y nueva muestra
  de Monitor. Se comprueba que no sobrevivan dueños ni tareas activos.
- 384 wakes, intentos de PIN incorrecto y reincorporación autenticada;
  128 inhibiciones dobles (build/serial), liberadas por separado sin
  bloquear el auto-lock ni permitir apagado solicitado mientras haya hold.
- 96 retiradas/reemplazos de microSD sintética mientras está bloqueado,
  combinadas con presión de RAM y fallo Wi-Fi simulados. El borrador
  anterior permanece en RAM, no puede sobrescribir el medio nuevo y el
  contenido nuevo se abre en el siguiente ciclo.
- Contabilidad de los estados energéticos en el reloj virtual, cruzando
  el límite de 32 bits de los ticks de Monitor; 384 muestras y 384
  cancelaciones, buffer circular acotado y lectura por bloques.
- Cero escrituras realizadas por la aplicación (ni en ajustes ni
  checkpoint ni SD), ni consultas al medio durante las fases bloqueadas.
  Las sustituciones del fixture modifican únicamente el proveedor RAM.

El caso usa la misma infraestructura CTest y se ejecuta en el host
instrumentado por ASan/UBSan. No introduce dependencias ni cambia código
de producción, particiones, RAM o tiempos de firmware. El tamaño de los
objetos impreso es el del host, no una medición de memoria libre ni
fragmentación real del ADV. El consumo, los tiempos físicos, los mínimos
de heap/pila, las fugas en drivers, el teclado/LCD, la microSD real y las
reconexiones eléctricas deben medirse en la placa; no se validan aquí.

## Firmware

Mantén las tres variantes de [CI](../.github/workflows/cardputer-adv.yml).
Usa el [procedimiento ADV](cardputer-adv.md) con SDK disponible y configuración
separada por perfil. Conserva el log de tamaños y aplica los
[presupuestos](resource-budgets.md). En placa registra revisión, imagen,
alimentación, secuencia reproducible, mínimos de heap y pila, mayor bloque,
respuesta de pantalla y recuperación. Sin placa, identifica explícitamente
esta parte como pendiente. No flashees ni manipules medios del usuario sin
autorización.

## Informe de soporte

La prueba core.integrated_support-report comprueba el informe RAM-only desde Terminal/Monitor, sus límites de texto y píxeles, privacidad, bloqueo y ausencia de nuevas operaciones de E/S. Ver [informe de soporte](support-report.md).
