# REF-000 · Auditoría inicial y secuencia de cambios

Base inmutable `bc3db3be2210a7d7db45a7de7dad08d2107f3138`, merge de #48.
`git rev-parse HEAD^{tree} HEAD^2^{tree}` en esa base da dos veces
`998ddf286b81456617a388718f71a1ca73146224`. Por ello se puede reutilizar la
CI del segundo padre `e2f2099809a7d0fb08d66177359a781a521dd4e3`
para caracterizar el producto. Las herramientas posteriores necesitan sus propias pruebas.

## Inventario reproducible

Desde la raíz limpia, `git ls-tree -r --name-only bc3db3b` enumera los 177 archivos
originales. Tras REF-001, `python3 -B tools/cpp_metrics.py --details` enumera
el inventario actual, las definiciones candidatas (líneas, CC, profundidad,
parámetros, ubicación) y todas las repeticiones. Sin el flag resume máximos.
`python3 -B tools/check_architecture.py` reproduce el grafo. En Windows usar
`py -3 -B`. Ambos leen del disco las rutas de `git ls-files`. Comparar con
índice y árbol de trabajo limpios. REF-000/001 añaden herramientas y documentación
sin cambiar las entradas C++ de las mediciones. No hay código de terceros
vendorizado en estos directorios en la base. SDK, biblioteca estándar, binarios,
objetos de build y cabecera Teide generada quedan fuera. Revisar la selección
si cambia la política de vendorización.

| Área | Versionados | .cpp / líneas | .hpp / líneas | Mayor fuente / cabecera (líneas) |
| --- | ---: | ---: | ---: | --- |
| core | 39 | 13 / 5977 | 25 / 1945 | shell 2295 / lock_flow 263 |
| ui | 11 | 6 / 2127 | 2 / 326 | render_terminal 620 / pixel_ui 215 |
| firmware | 26 | 7 / 836 | 15 / 953 | wifi_survey 212 / owner 186 |
| simulator | 18 | 8 / 1630 | 9 / 395 | windows_preview 693 / preview_state 155 |
| Producto | 94 | 34 / 10570 | 51 / 3619 | 85 archivos C++, 14189 líneas |
| tests | 45 | 41 / 7615 | 0 | lock_flow_test 870 |

Cada línea física cuenta, incluidos blancos y comentarios. Los restantes
38 archivos son 8 de raíz (configuración, README y roadmap), 23 documentos,
2 workflows, 4 herramientas (presupuesto, prueba, build ADV y soporte Windows)
y 1 recurso de 16232 bytes validado por `ui/teide.cmake`. Las pruebas incluyen
también CMake, smoke de consola, protocolo Studio y un script PowerShell
independiente que no forma parte del recuento CTest.

| Revisión de producto | Candidatos sobre el extremo alto | Máximos |
| --- | ---: | --- |
| Fuente 300–400 | 6/34 | shell, lock_flow, windows_preview, render_terminal, text_editor (618), render_chrome (413) |
| Cabecera 150–250 | 1/51 | lock_flow, shell (244) |
| Clase/struct 200–300 | 1/104 | Preview (555), LockFlow (212), Shell (211) |
| Función 30–50 | 37/815 | LockFlow::press (705), Shell::execute (457), Shell::complete (214) |
| CC estimada 10 | 135/815 | las mismas tres (330, 259, 162), Keyboard::apply (94) |
| Anidamiento 3–4 | 4/815 | las tres anteriores de core y terminal_screen llegan a 5 |
| Parámetros 4–5 | 9/815 | key_hint (8), text, add y drain (7) |

Son señales de revisión. La estimación léxica conserva ubicaciones, ignora
comentarios y literales ordinarios, reconoce firmas y empareja llaves. CC
suma 1 y cada `if/for/while/case/catch/&&/||/?` del cuerpo. Profundidad es
el máximo de llaves interiores y parámetros usa comas. Cuenta inicializadores
y lambdas interiores, puede omitir operadores, constructores, macros o firmas
complejas y confundir plantillas, literales crudos y ramas del preprocesador.
La talla de la clase mide la definición, sin métodos implementados fuera.
Revisar el código antes de separar responsabilidades. Un switch de glifos
tiene un coste de mantenimiento distinto al de una transición con escritura.

## Relaciones y límites observados

- Desktop CMake 3.21+, C++17 sin extensiones, Ninja en el preset Debug.
  `basalt_core` recibe `lock_flow.cpp` desde la raíz y los otros 12 fuentes
  desde core. `basalt_pixel_ui` consume core. La consola solo usa identidad.
  El puente BSF1 usa UI y tarjeta en memoria. Win32 añade previsualización,
  credenciales, almacenamiento local, servicios de red, BCrypt, Shell/OLE,
  IP Helper, GDI y User32. `BASALT_BUILD_PIXEL_UI=OFF` cambia el conjunto
  de destinos y tests. El enlace estático es específico de Clang MinGW.
- ADV tiene su propio CMake, componentes IDF 5.5.4 y Kconfig. Smoke recorta
  a main, SD y seis fuentes de core. El perfil normal incluye los otros siete,
  el manifiesto común de UI, runtime, proyección, LCD y proveedor de radio.
  Diagnostics activa medición de batería y red simulada. IDF aporta FreeRTOS,
  FATFS/SDMMC, SPI, I2C, GPIO, LEDC, LCD, ADC, NVS, timers, heap, Wi-Fi/eventos,
  mbedTLS y metadatos de aplicación. La configuración de versión desktop
  `BASALT_VERSION` no se replica en el componente. ADV consulta la descripción
  de la aplicación mediante el proveedor del runtime. Conservar esa diferencia.
- Inclusiones literales resueltas (ocurrencias, sin expansión), 51 internas en
  core, 7 en UI, 22 en firmware y 18 en simulador. UI → core 11, firmware →
  core/UI 12/4, simulador → core/UI 10/1. Cero ciclos detectados y cero
  infracciones de la regla de REF-001. No equivale al grafo de llamadas,
  enlace o duración de callbacks. `pixel_ui.hpp` importa nueve cabeceras de
  core y `UiState` presta referencias a modelos vivos. El fan-in de `LockFlow`
  es también conceptual, pues combina entrada, sesión, navegación, ajustes,
  energía, apps y recuperación. Ambos adaptadores reconstruyen la proyección.
- ADV conserva tarjeta, stores, inspector y almacenamiento opcional de flujo
  entre sesiones. `Cleanup` y el cierre exterior ordenan la liberación. La
  vista no debe sobrevivir al flujo. `Card::Provider` es prestado. Shell y
  editor reconstruyen en sitio para evitar copias grandes en pila. Anillos,
  textos y rutas usan capacidades fijas. El proveedor Windows puede usar
  vectores y futuros. En ADV el trabajador de radio usa estado atómico y pila
  configurada de 4096. Revisar cancelación, vida del contexto y reentrada
  antes de cambiar quién destruye recursos.
- `runtime.cpp` alterna bloqueo, medio, entrada, sondeos y pintura con espera
  de ticks. `Refresh` selecciona bandas y omite transferencias con luz apagada.
  240 × 8 × 2 = 3840 bytes de píxeles DMA por tira, cola de uno y espera de
  finalización. No inferir del retardo nominal la latencia de entrada. Medir
  esperas LCD/SD, reloj de 32 bits al dar la vuelta, watchdog y ciclos de
  reposo en placa. Una lectura de heap no demuestra ausencia de fragmentación.

## Reutilización y deuda por impacto

1. **Margen de firmware.** Diagnostics solo admite otros 5920 bytes antes
   del mínimo. Evitar duplicar instancias, tablas de despacho y buffers. Ver
   los tres perfiles en cada cambio enlazado y seguir [presupuestos](../resource-budgets.md).
2. **Transiciones con efectos.** `lock_flow.cpp:459`, `shell.cpp:1838` y
   `runtime.cpp:38` agrupan transiciones y trabajo de dispositivos. Una
   extracción puede alterar el bloqueo, la escritura o la cancelación.
   Conservar el orden con trazas por evento, reintento y fallo. En core,
   `AppLifecycle` ya gestiona un propietario (#42). No introducir otro.
3. **Proyección divergente.** Hay 31 ventanas distintas de ocho líneas
   coincidentes entre archivos, todas solapadas en `runtime_snapshot.cpp:7`
   y `preview_state.hpp:60` (38 líneas consecutivas). Se recortan extremos,
   se omiten blancos y líneas que empiezan por `//` o `#`. No detecta
   renombres ni repeticiones dentro del mismo archivo. La correspondencia
   entre `LockScreen` y `Screen` también es casi común. Preservar reloj,
   teclado, aviso de bloqueo, datos demo y recuperación de cada destino.
   `device.runtime_snapshot` cubre inicialmente bloqueo. Los 504 frames de
   render no prueban todas las transiciones ni ambas proyecciones.
4. **Equivalencias parciales.** `shell_search.cpp:119` y `shell_tools.cpp:256`
   unen rutas acotadas con distintas políticas ante exceso (saltar o fallar).
   `card.cpp` y `sim_card.cpp` derivan padres con contratos de raíz distintos
   a comprobar. `Card::locate` y `utf8.hpp` ya centralizan parte del trabajo.
   Visor, editor, comandos y buscador distinguen binarios, CRLF y caracteres
   de forma distinta. Separar lectura acotada de política y mensajes. No
   fusionar automáticamente scroll por píxeles, líneas y ventanas de archivo.
5. **Configuración y mantenimiento.** Tres listas parciales de core frente a
   un manifiesto de render compartido. El catálogo de shell se extrae por
   formato de línea en `tests/CMakeLists.txt`, por lo que un reformateo puede
   cambiar qué se verifica. README y ROADMAP describen hitos históricos.
   Diferenciar la consola del preview y Studio. No se demostró código muerto
   por ausencia de llamadas textuales. Mantener compatibilidad de lectores,
   variantes opcionales, callbacks y scripts independientes hasta validarlos.

## Evidencia de ejecución

[Host #48](https://github.com/Sergiito13/basalt-os/actions/runs/51277397391)
pasó Ubuntu 24.04 (102/102) y Windows 2025 (108/108) en Debug y Release.
CTest genera 64 casos del catálogo, además de casos de integración y regresión.
Hay tres ubicaciones de aviso en los cuatro logs. GCC señala truncamiento
potencial de porcentaje (Debug, `render_chrome.cpp:44`) y alias (Release,
`shell.cpp:1501`). MSVC C4244 corresponde a `tests/shell_test.cpp:236`
en ambas configuraciones. Verificar límites y conversiones antes de corregir.
Windows local, CMake 4.5.1, Ninja y LLVM-MinGW Clang 23.1.7, compiló ambos
perfiles, 108/108 en cada uno, sin líneas `warning:` con flags por defecto.
La consola imprimió `Basalt OS 0.0.1` en ambos. Las distintas toolchains y
flags no constituyen una reducción de avisos.

[ADV #48](https://github.com/Sergiito13/basalt-os/actions/runs/51277397405)
pasó los tres perfiles. Fuente de datos por trabajo, línea `Factory app` de
`tools/check-app-budget.py` sobre el binario y tabla generada, y fila DIRAM
de `idf.py size`. Capacidad factory 1048576, reserva obligatoria 32768 bytes.

| Trabajo | .bin | Libres | Sobre mínimo | DIRAM usada según enlace |
| --- | ---: | ---: | ---: | ---: |
| interactive 158396455202 | 997440 | 51136 | 18368 | 143931 |
| smoke 158396455625 | 318208 | 730368 | 697600 | 69979 |
| diagnostics 158396455722 | 1009888 | 38688 | 5920 | 144163 |

IDF avisa de partición casi llena en interactive y diagnostics. DIRAM es
contabilidad de enlace. Pila principal configurada 16384, flash física
configurada 8 MB. Sin mediciones físicas de RAM disponible, mínimos de pila,
fragmentación, rendimiento, batería, latencia ni recuperación eléctrica.
Sin cobertura global inicial. Linux e IDF no se ejecutaron localmente.
CI de PR a develop y despacho manual de ADV, sin despliegue físico.

Conservar las garantías existentes de [render por módulos](../architecture.md)
(#41), monitor y reserva (#43), [puente Studio](../studio-bridge.md) (#44),
[256 ciclos y retirada de medio](../system-stability.md) (#45),
[BSET v12, CRC y lectura v1–11](../persistence-recovery.md) (#46),
[liberación y reintento](../peripheral-recovery.md) (#47) y
[diagnóstico de arranque y Monitor](../verbose-boot.md) (#48). El fallo NVS
mantiene el bloqueo, la SD real sigue en solo lectura y puede perderse un
borrador en RAM al terminar la sesión por fallo físico.

## Plan de ejecución sujeto a revisión por bloque

Antes de cada extracción, fijar los casos observables que falten en un commit
independiente. Comparar después los mismos estímulos, builds y presupuestos.
Si divergen, aislar o revertir la extracción antes de continuar. No actualizar
referencias visuales para encubrir cambios.

| Fase | Primer cambio y responsabilidad | Evidencia para aceptar |
| --- | --- | --- |
| REF-001 | Instrucciones, ADR y control de inclusiones en CI | Probar ejemplos válidos, dependencias inversas, ciclos y árbol real |
| REF-002 | Tras revisión, cotejar manifiestos desktop/ADV y clasificar comunes y exclusivos de smoke. Devolver a core el registro de sus fuentes sin mover lógica | Comparar conjuntos por variante y versión suministrada, builds con/sin UI, tres imágenes y cero aristas prohibidas |
| REF-003 | Caracterizar ambas proyecciones por pantalla y extraer en UI los campos comunes prestados. Mantener decoraciones en adaptadores. Evaluar aparte unión de rutas | Comparar los 21 estados y excepciones demo/ADV, centinelas, rutas raíz y límite ±1. Recontar ventanas |
| REF-004 | Con las proyecciones estables, separar composición de terminal, editor y visor. Revisar teclas, foco, diálogos, avisos, tipografía y bandas sucias con primitivas existentes | Digests, variantes de tema y teclado, navegación de retorno, repetición y redraw simultáneo |
| REF-005 | Separar en `LockFlow::press` transiciones por estado empezando por ajustes. Explicitar quién conserva sesión y cuándo se confirma o descarta | Trazas de bloqueo, PIN, cambio de ajustes fallido, pausa, cancelación, reanudación, apagado y soak |
| REF-006 | Desacoplar resolución y ejecución de comandos de presentación. Aplicar contratos de rutas y lectura ya probados al explorador, editor y shell por separado | Correspondencia catálogo/casos, historial, autocompletar, CRLF, UTF-8, sin medio, retirada y borrador intacto |
| REF-007 | Separar entrada y sondeo de plataforma del orden de sesión sin duplicar la política. Documentar diferencias Win32, BSF1 y ADV | Repetir eventos sintéticos y fallos de apertura/cierre, limpieza única y quiescencia tras cancelación. Banco aparte |
| REF-008 | Medir antes de optimizar tiras, copias, buffers, espera y temporizadores. Revisar presión de heap, pila y energía | Registrar por perfil imagen, DIRAM, mínimos, mayor bloque, latencias y consumo con igual carga y placa. Dejar pendientes los no observados |
| REF-009 | Revalidar contratos de error, datos truncados, restauración, privacidad de registros y cierre durante fallos. Mantener denegación por defecto y formatos | Inyección local de fallos, versiones antiguas, guardados rechazados, reintentos y reinicio sin borrado automático |
| REF-010 | Consolidar pruebas y automatizar solo perfiles de análisis reproducibles. Verificar catálogo, variantes y exclusiones de cobertura | CI completa, controles negativos, avisos por toolchain, cobertura por módulo sobre el mismo conjunto |
| REF-011 | Reconciliar arquitectura, guías e hitos y encargar revisión independiente del diff y decisiones | Repetir inventario, tamaño, CC estimada, repeticiones, ciclos, avisos, pruebas, cobertura, recursos y CI. Registrar componentes reutilizados, commits, deuda y pendientes físicos |
