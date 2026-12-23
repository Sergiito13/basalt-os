# ADR 0004 · Comandos locales y entrada por plataforma

Decisión adoptada en REF-006 y REF-007 tras el [ADR 0003](0003-text-and-dispatch.md).

## Terminal y documentos

`Shell::submit` sigue controlando catálogo, historial, privacidad, tuberías
y apertura modal. `execute` conserva el orden de resolución y delega las
operaciones de archivo, búsqueda, listado, ayuda y presentación local. Se
conservaron literalmente las primeras 168 líneas del despachador, incluidas
las ramas de red. No se han modificado los proveedores. Conservar el catálogo
en la misma unidad mantiene su comprobación de correspondencia con los casos
de CMake. `Shell::Completion` vive durante una llamada y toma vistas prestadas
de la entrada hasta aplicar el resultado. Usa las ranuras de sugerencias que
ya posee Shell. La selección de verbos de lectura es común a ambos caminos.

- `card_preview.hpp` comparte la traducción de un byte después de CR y LF.
  Las vistas previas sustituyen cada byte alto por un interrogante. El Visor
  mantiene UTF-8 y el Editor conserva su normalización de saltos de línea.
  Cada consumidor decide el ajuste de columnas y la paginación.
- `hex` y `tail -n` completan ventanas de longitud conocida. Un proveedor que
  deja de avanzar produce error. `tail` simple exige una lectura completa,
  Archivos admite una vista parcial y el sondeo incremental mantiene su cuota.
- `less` admite espacios sin comillas en la ruta. `edit` exige un argumento y
  valida el destino con `Card::mutable_file`. Unificar estos analizadores
  cambiaría entradas válidas o las restricciones de escritura.

## Entrada y sondeo

- ADV lee el lote completo antes de entregar eventos. Un error de E/S tiene
  prioridad sobre la pérdida de eventos. Se restablecen teclas y repetición
  al fallar. El mismo lote de diez bytes se limpia al salir. La rama Fn está
  separada de la activación de pantalla y caracteres. Con Clang las dos
  extracciones añadían marcos propios de 88 bytes cada una en rutas distintas.
  Se pide expansión en línea cuando está disponible. El orden de acceso a
  medios, reintentos, pintado y cierre permanece en `runtime.cpp`.
- El [puente BSF1](../studio-bridge.md) valida un único conjunto de bytes en
  arranque y sesión. Durante la traza descarta teclas y solo avanza con ticks.
  Tras el arranque sondea una vez por petición válida, incluso si la tecla
  se ignora. Una petición reservada termina el proceso con estado 2.
- `windows_input.hpp` traduce teclas virtuales. El preview conserva foco,
  AltGr, repetición, reactivación y temporizadores. Win32 puede cortocircuitar
  sondeos en un temporizador. ADV acumula cambios e intercala recuperación de
  SD. Un bucle común alteraría el orden y los efectos de esas llamadas.

## Comparación en Windows

Entre `309b53c` y `94aeea2`, con el [método léxico](../architecture/refactoring-baseline.md),
cada celda indica líneas, CC estimada y profundidad.

| Función | Antes | Después |
| --- | --- | --- |
| `Shell::execute` | 457 / 259 / 5 | 226 / 128 / 4 |
| `Shell::complete` | 214 / 162 / 5 | 49 / 33 / 3 |
| `Keyboard::apply` | 106 / 94 / 4 | 48 / 31 / 2 |
| `drain` | 32 / 23 / 2 | 15 / 11 / 1 |

El producto pasa de 92 a 94 archivos C++ y de 14622 a 14772 líneas.
`shell.cpp` crece de 2295 a 2341 y su cabecera llega a 255. Quedan 37
funciones de más de 50 líneas. Las de CC superior a diez pasan de 148 a
158, incluidas las ramas aisladas de argumentos (56) y Fn (64). La
profundidad superior a cuatro pasa de tres casos a uno. Siguen sin aparecer
ventanas repetidas entre archivos según el umbral de la herramienta.

Clang 23.1.7 x86_64, C++17, `-Os -DNDEBUG -fstack-usage`, `llvm-size`
sobre objetos COFF antes del enlace. Valores en bytes.

| Objetos | text antes → después | data antes → después | bss |
| --- | --- | --- | --- |
| shell, shell_search, file_browser | 50891 → 50989 | 19476 → 19916 | 0 |
| Sonda de drain con bus y receptor sintéticos | 2307 → 2309 | 721 → 721 | 0 |
| studio_bridge | 4546 → 4514 | 707 → 711 | 64808 |
| windows_preview | 16713 → 16713 | 4071 → 4071 | 0 |

Marco propio de `execute` 1208 → 840 y de `complete` 776 → 376. Sumar las
llamadas de cada ruta antes de estimar máximos. `drain` y `apply` conservan
152 y 120 en la sonda. La comparación local de los códigos Win32 0 a 255 con
las cuatro combinaciones Ctrl y Shift dio resultados idénticos para ambas
funciones. En las seis unidades los diagnósticos de la sonda estricta pasan
de 160 a 158, sin tipos de aviso nuevos. Los perfiles IDF y la placa siguen
pendientes. Comprobar los [presupuestos](../resource-budgets.md) antes de integrar.
