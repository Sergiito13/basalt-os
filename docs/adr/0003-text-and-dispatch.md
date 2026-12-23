# ADR 0003 · Composición de texto y despacho de teclas

Adoptado en REF-004 y REF-005. Continúa el [ADR 0002](0002-session-projection.md).
Los manifiestos pasan de 13 a 16 fuentes de core para desktop y ADV con
sesión, y de 6 a 8 fuentes del renderizador. Smoke conserva sus seis fuentes
de core. Las pruebas de manifiesto fijan el orden por perfil.

## Qué se comparte por fila

Terminal, Editor y Visor usan las primitivas existentes y el contrato
privado de `render_text.hpp` para colores, etiquetas de teclas y retorno.
La resolución de colores tiene una única definición para evitar emitirla
en cada unidad de compilación. La función de dibujo de teclas toma prestada
la fila y se consume durante esa misma llamada. Se mantienen los tokens de
tema, la escala de brillo final y la proyección prestada de la sesión.

El nombre del archivo y el avance UTF-8 hasta el cursor coinciden en ambos
documentos. Los separadores de Editor y Visor están en las filas 119 y 120
respectivamente. El primero tiene selección y cursor intermitente, el
segundo adapta las filas a la fuente y mantiene fijo el cursor de búsqueda.
En Terminal la paleta sustituye a la vista normal y el historial y las
sugerencias condicionan la bienvenida. Se conservan estas decisiones en su
pantalla. Una plantilla de disposición común necesitaría excepciones por
pantalla y duplicaría decisiones de `terminal_layout`.

## Quién consume cada evento

`LockFlow` conserva los modelos y sus proveedores. `press` da prioridad al
vencimiento de sesión. El bloqueo rápido usa la política confirmada al
entrar en ajustes. La prueba de teclado recibe esa tecla como entrada y
el equipo apagado ignora las teclas. El switch por pantalla devuelve el
resultado del manejador sin volver a despachar el evento tras una transición.

- `lock_flow.cpp` conserva la entrada de caracteres, el bloqueo y reanudación,
  la comprobación de credenciales, la persistencia y los efectos de sesión.
- `lock_settings.cpp` gestiona navegación, previsualización y confirmaciones.
  La vista previa se puede cancelar y un fallo de escritura admite reintento.
- `lock_workspace.cpp` conserva la prioridad de los modos de Terminal y
  los retornos de Archivos, Editor y Visor. Reanudar preserva el borrador y
  el diálogo que estaba abierto.
- `lock_navigation.cpp` gestiona menú, apps, utilidades y recuperación.
  `AppLifecycle` sigue determinando quién debe liberar recursos. Los
  favoritos solo se publican tras una escritura aceptada.

Los métodos privados operan sobre el mismo estado, sin tabla de callbacks,
jerarquía virtual, segundo propietario, nuevo búfer ni formato de guardado.
El despacho explícito permite revisar todos los casos del enum en un lugar.
Los grupos de teclas que solo delegan en un modelo permanecen juntos.

## Evidencia y límites

Comparación de `7871e92` con `338d839` usando
`py -3 -B tools/cpp_metrics.py --details` y el
[método de la línea base](../architecture/refactoring-baseline.md).
Cada celda da líneas, CC estimada y profundidad, en ese orden.

| Entrada | Antes | Después |
| --- | --- | --- |
| `terminal_screen` | 170 / 79 / 5 | 68 / 26 / 2 |
| `editor_screen` | 125 / 60 / 4 | 23 / 7 / 1 |
| `viewer_screen` | 68 / 22 / 2 | 19 / 2 / 0 |
| `LockFlow::press` | 705 / 330 / 5 | 38 / 30 / 1 |

`render_terminal.cpp` pasa de 620 a 384 líneas y `lock_flow.cpp` de 1165 a
476. El producto crece de 86 a 92 archivos C++ y de 14187 a 14622 líneas.
De 818 a 860 funciones detectadas, las de más de 50 líneas pasan de 35 a
37 y las de CC superior a 10 de 135 a 148. Se repartieron decisiones entre
manejadores. El recuento incluye cada case y la base de cada función. Las
profundidades superiores a cuatro bajan de cuatro a tres. Queda la rama de
iconos de `terminal_output` con profundidad cinco. Los dos inventarios dan
cero ventanas repetidas entre archivos según el umbral de la herramienta.

En Windows x86_64, Clang 23.1.7, C++17, `-Os -DNDEBUG -fstack-usage` con
los includes de core y UI, `llvm-size -t` sobre los dos objetos originales
y sus siete sucesores da text 28715 → 29037, data 5213 → 6491 y bss 0 → 0
bytes. Son objetos COFF antes del enlace, con metadatos y posibles símbolos
repetidos. `sizeof(LockFlow)` sigue en 12024 bytes y `sizeof(UiState)` en
264. Los marcos propios en los ficheros .su pasan de 648 a 56 bytes en
`press`, de 312 a 344 en Terminal, de 264 a 232 en Visor y de 568 a 568 en
Editor. Falta sumar las llamadas de cada ruta, por ejemplo `press_files`
requiere 504 bytes propios en host.

Antes de integrar, ejecutar los tres enlaces ESP-IDF y comprobar los
[presupuestos](../resource-budgets.md). En la CI histórica diagnostics
tenía solo 5920 bytes sobre la reserva de 32768. Medir también en placa
pila, heap y latencia. Los datos de host no predicen esos resultados.
