# REF-000 a REF-011 · Resultados para revisión

Base [#48](refactoring-baseline.md) `bc3db3be2210a7d7db45a7de7dad08d2107f3138`.
Último cambio de producto `ca1a70c`. Controles hasta `3f634fc`. REF-011 solo
actualiza documentación. **Queda pendiente validar el commit de entrega en CI y
en placa.** El mayor riesgo es diagnostics, con 5920 bytes por encima de la
reserva obligatoria en la base.

## Tamaño y estructura

De 177 a 211 archivos versionados. Los cuatro directorios de producto pasan
de 94 a 104, tests de 45 a 52, docs de 23 a 32, tools de 4 a 10 y raíz de
8 a 10. Se mantienen dos workflows y un recurso. Para reproducir, usar
`git ls-files`, `python3 -B tools/cpp_metrics.py --details` y
`python3 -B tools/check_architecture.py` con índice y árbol limpios.
La [línea base](refactoring-baseline.md) describe el mismo método, sus
exclusiones y el origen de la CI histórica.

| Área | .cpp / líneas antes → después | .hpp / líneas antes → después | Máximo .cpp / .hpp en líneas |
| --- | --- | --- | --- |
| core | 13/5977 → 16/6259 | 25/1945 → 26/2018 | 2295/263 → 2341/290 |
| ui | 6/2127 → 8/2290 | 2/326 → 4/472 | 620/215 → 413/215 |
| firmware | 7/836 → 7/772 | 15/953 → 15/978 | 212/186 → 212/206 |
| simulator | 8/1630 → 8/1572 | 9/395 → 10/434 | 693/155 → 635/97 |
| Producto | 34/10570 → 39/10893 | 51/3619 → 55/3902 | 2295/263 → 2341/290 |
| tests | 41/7615 → 46/8441 | 0 → 0 | 870 → 870 |

El C++ de producto pasa de 85 a 94 archivos y de 14189 a 14795 líneas
físicas (+606, con comentarios y blancos, sin SDK, generados ni pruebas).
Los siguientes recuentos son **estimaciones léxicas** sobre ese conjunto.
Cada celda indica casos sobre el umbral, total y máximo.

| Candidato | Base | Entrega |
| --- | --- | --- |
| Fuente >400 líneas | 6/34 · 2295 | 5/39 · 2341 |
| Cabecera >250 | 1/51 · 263 | 2/55 · 290 |
| Clase o struct >300 | 1/104 · 555 | 1/105 · 555 |
| Función >50 | 37/815 · 705 | 37/883 · 226 |
| Complejidad ciclomática >10 | 135/815 · 330 | 158/883 · 128 |
| Anidamiento >4 | 4/815 · 5 | 1/883 · 5 |
| Parámetros >5 | 9/815 · 8 | 9/883 · 8 |

Bajan los máximos de longitud y complejidad de función. La proporción con
CC >10 **sube del 16,56 % al 17,89 %**. Extraer manejadores redistribuye
decisiones y suma una base por función. El contador incluye cada `case` y
operador lógico. No mide coste de ejecución. Las firmas complejas y ramas
del preprocesador pueden distorsionar el recuento.

| Función | Líneas / CC base | Líneas / CC entrega |
| --- | --- | --- |
| LockFlow::press | 705/330 | 38/30 |
| Shell::execute | 457/259 | 226/128 |
| Shell::complete | 214/162 | 49/33 |
| terminal_screen | 170/79 | 68/26 |
| editor_screen | 125/60 | 23/7 |
| viewer_screen | 68/22 | 19/2 |
| Keyboard::apply | 106/94 | 48/31 |
| drain | 32/23 | 15/11 |

Quedan `shell.cpp` (2341 líneas), las cabeceras LockFlow y Shell (290 y 255),
Preview (555), el despacho Win32 (135/77), la sesión ADV (142/33),
la rama de iconos de `terminal_output` (profundidad 5) y `key_hint` (8 parámetros).
Antes de dividir más, caracterizar orden de efectos, foco y recuperación.
Las definiciones de LockFlow y Shell crecen de 212 a 239 y de 211 a 222
líneas con los manejadores privados.

## Reutilización y contratos

- Las 31 ventanas repetidas de ocho líneas entre archivos correspondían a
  un bloque solapado de 38 líneas. Quedan cero bajo ese criterio. Pueden
  persistir duplicidades semánticas. Dos adaptadores usan ahora la misma
  [proyección prestada de 21 pantallas](../adr/0002-session-projection.md).
  Conservan teclado, brillo y demo propios. Las tres listas parciales de
  core se concentran en un manifiesto ordenado. El manifiesto de UI pasa
  de seis a ocho fuentes y smoke mantiene sus seis fuentes de core.
- [Terminal, Visor y Editor](../adr/0003-text-and-dispatch.md) comparten
  primitivas y composición donde coinciden los contratos. La sesión mantiene
  prioridad de bloqueo y orden de persistencia. [Comandos y adaptadores](../adr/0004-local-commands-and-input.md)
  reutilizan previsualización y lecturas exactas acotadas. Se conservan las
  diferencias de rutas, `less` y `edit`, y el orden del sondeo.
- `Card::read_block` concentra la comprobación de longitud antes repetida
  en siete puntos. En fallo se descarta el resultado y se indican cero bytes.
  El proveedor sigue obligado a respetar la capacidad al escribir. Los casos
  sintéticos cubren lecturas parciales, exceso, retirada y recuperación.
  Sin cambios de formato, PIN, permisos de SD, capacidades de red ni recursos
  gráficos. Se conservan CRC, recuperación y arranque de la base.
- Cero ciclos y cero infracciones detectadas antes y después por el
  [control de arquitectura](../adr/0001-portable-core.md). Inclusiones
  internas resueltas en core, UI, firmware y simulador de 51/7/22/18 a
  58/11/22/19. De UI a core 11 → 12, de firmware a core/UI 12/4 → 11/5
  y de simulador a core/UI 10/1 → 10/2. Son ocurrencias literales.
  Las llamadas indirectas y la vida de los proveedores requieren revisión manual.

## Pruebas y diagnóstico

| Evidencia | Base | Entrega local en Windows x86_64 |
| --- | --- | --- |
| CTest completo, Clang 23.1.7 | 108/108 en Debug y Release | 114/114 en cada perfil sobre el producto final, 87/87 sin UI y selección ASan/UBSan 93/93 |
| REF-010 tras cambiar controles y tests | 64 casos de comandos | 67/67 afectados en Debug, Release y con sanitizadores, 66/66 sin UI. Registrados 115 con UI y 88 sin UI |
| CI | 7/7, Ubuntu 102 y Windows 108 por configuración, tres perfiles IDF | Pendiente sobre el nuevo commit |

Se reutilizan los resultados completos de REF-009. Los 115 y 88 son recuentos
de registro. REF-010 volvió a probar los destinos afectados. También pasó
la selección de 66 casos sin UI en Ninja Multi-Config Release. El preset
`desktop-debug` confirmó `shell.catalogue` y `build.source_manifest`.
Pasaron seis pruebas de arquitectura, dos de métricas y tres de presupuesto.
Los controles rechazaron omisión, duplicado y nombre bilingüe incorrecto en
el catálogo, omisiones de fuentes en core y UI, una función sin retorno y
una muestra de cobertura sin instrumentar. En una copia local del test,
sustituir `shell.palette_hit(i)` por `shell.palette_hit(i == 1 ? 0 : i)`
repite la primera fila sin cambiar el tamaño. Con `--catalogue` se aceptaba
en `fdc2c58` y se rechaza en `3f634fc`. El registro simulado de las tres
variantes IDF comprueba listas y orden. El enlace real queda para CI.

Se conservaron los 504 casos de referencia y sus valores. Las comparaciones
por bytes dieron igualdad en 528 fotogramas de texto (34214400 bytes) y
56 de proyección (3628800 bytes). Coincidieron 1024 combinaciones de
entrada Win32. Ver [pruebas y capturas](../testing-strategy.md).
Pendiente interacción visual y de foco en sesión real.

### Avisos por compilador

Con LLVM-MinGW Clang 23.1.7 los logs por defecto de ambos extremos no
mostraron avisos. El perfil [de revisión](../quality-gates.md) pasó en
Debug con y sin UI. Solo la falta de retorno se eleva a error en core/UI
para GNU y Clang con interfaz GNU. La sonda estricta independiente usa
todas las unidades de core y UI (19 → 24) y sus cabeceras transitivas.
Ejecutar por fuente sobre cada revisión configurada con UI.

~~~sh
clang++ -std=c++17 -Icore/include -Iui/include -Ibuild/desktop-debug/ui/generated -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Wformat=2 -fsyntax-only "$fuente"
~~~

| Diagnósticos | Base | Entrega |
| --- | ---: | ---: |
| Líneas de aviso brutas | 296 | 342 |
| Únicos por línea completa con ruta, posición y mensaje | 175 | 171 |
| sign-conversion únicos (brutos) | 110 (231) | 108 (279) |
| missing-braces / shadow / unused-parameter únicos | 62 / 2 / 1 | 61 / 1 / 1 |

La repetición de cabeceras en más unidades aumenta el total bruto. La sonda
inicial de tres fuentes no es comparable. Priorizar las conversiones en
límites de buffers. En la base GCC señaló posible truncamiento del porcentaje
en `render_chrome.cpp:44` (Debug) y del alias de Shell (Release, antes línea
1501, ahora 1528). Revisar ambos en Linux. Para el C4244 de MSVC en
`tests/shell_test.cpp:236` se construye la expectativa ASCII antes de ampliar
la entrada de prueba. Falta confirmar el diagnóstico en Windows MSVC.
ESP-IDF avisaba de partición casi llena en interactive y diagnostics.

### Cobertura LLVM medida sobre muestras iguales

[Método y comandos](../quality-gates.md) con Ninja Debug y Clang 23.1.7.
Se compiló también una exportación local de la base. Se cotejaron listas de
casos y se aislaron los perfiles por proceso y ejecutable. Cada fracción
expresa elementos cubiertos sobre elementos mapeados en el módulo.

| Muestra | Líneas | Ramas | Funciones | Regiones |
| --- | --- | --- | --- | --- |
| core, 64 comandos, base | 2816/6350 (44,35 %) | 2059/5922 (34,77 %) | 234/597 | 3110/7418 |
| core, entrega | 2870/6522 (44,00 %) | 2016/5804 (34,73 %) | 259/639 | 3071/7334 |
| UI, 504 frames, base | 1260/2030 (62,07 %) | 915/1716 (53,32 %) | 71/85 | 1152/2048 |
| UI, entrega | 1305/2155 (60,56 %) | 906/1704 (53,17 %) | 81/100 | 1145/2033 |

Los archivos mapeados pasan de 36 a 40 en core y de 8 a 11 en UI. Crecen
las líneas alcanzadas y baja el porcentaje en ambas muestras. Revisar ramas
pendientes por archivo antes de añadir casos. Se excluyen pruebas, SDK y
generados. La cobertura de la suite completa sigue sin medirse.

## Recursos y condiciones de integración

En host, Clang x86_64 con `-Os -DNDEBUG -fstack-usage`. Mediciones por
fase sobre las funciones afectadas, en bytes de marco propio, sin llamadas.

| Fase | Marco antes → después | Cambio de text en objetos COFF |
| --- | --- | --- |
| [004–005](../adr/0003-text-and-dispatch.md) | press 648 → 56, Terminal 312 → 344, Visor 264 → 232 | +322 entre dos objetos y sus siete sucesores, data +1278 |
| [006–007](../adr/0004-local-commands-and-input.md) | execute 1208 → 840, complete 776 → 376, drain 152 → 152 | tres objetos core +98, sonda ADV +2, Win32 0, puente BSF1 −32 |
| [008–009](../resource-budgets.md) | FileViewer open 888 → 184, close 744 → 40, poll 648 → 312, FileBrowser open 504 → 40, ShellSearch begin 552 → 120 | siete objetos core −482, data −28 |

No sumar fases con objetos solapados ni convertir tamaños previos al enlace
en flash. Por ejemplo, un manejador llamado desde press usa 504 bytes propios.
Se mantuvieron los tamaños de host comprobados en sus fases para LockFlow
(12024), UiState (264), Shell (6120) y FileViewer (696). La reconstrucción
en sitio evita temporales grandes sin añadir buffers persistentes.

El caso de línea larga leyó 768 bytes en el primer sondeo y cero en los
16 siguientes a la cancelación. Se mantiene la cadencia del cursor de
500 ms y la de medios de 5000 ms incluso al desbordar el contador. Se
conservan las tiras de 240 × 8 × 2 bytes y la omisión de transferencias
con luz apagada. Son operaciones y políticas observables. No hay comparación
física de velocidad, energía ni memoria libre.

| ESP-IDF en #48, bytes | Imagen | Libres | Sobre reserva | DIRAM enlazada | Entrega |
| --- | ---: | ---: | ---: | ---: | --- |
| interactive | 997440 | 51136 | 18368 | 143931 | pendiente |
| diagnostics | 1009888 | 38688 | **5920** | 144163 | pendiente |
| smoke | 318208 | 730368 | 697600 | 69979 | pendiente |

1. Revisar independientemente el diff desde la base, incluido el orden de
   eventos y fallos locales. Confirmar los cuatro trabajos de host y los tres
   de ADV para la revisión candidata. Verificar cada tabla, binario y
   `idf.py size`. En factory de 1048576 bytes se exigen 32768 libres
   (imagen máxima 1015808). Si cae el margen, comparar mapas por objeto y
   sección, empezando por diagnostics y la expansión de la proyección.
   Corregir la causa medida sin rebajar la reserva.
2. En el [banco ADV](../cardputer-adv.md), con misma placa, alimentación
   y carga, registrar mínimo de pila por tarea, mínimo de heap y mayor
   bloque, latencia p95 de entrada y repintado, consumo en reposo y al
   reactivar. Probar arranque, teclado, pantalla, bloqueo y extracción y
   recuperación con una tarjeta de ensayo.
3. Revisar las ramas y conversiones pendientes con casos de límite reales.
   No fijar un umbral de cobertura global a partir de estas dos muestras.

## Historial local

| REF | Commits en orden |
| --- | --- |
| 000–001 | `de62ed8 26322af` · `a1a09ad 3f1ba89 a9aacd9` |
| 002–003 | `5e2a68c 3e4833a` · `58a3715 e6e33db 7871e92` |
| 004–005 | `7f91300 44d1bf6` · `4f126f8 2b1ecca 29339fc 338d839 309b53c` |
| 006–007 | `8133b30 8630328 db00872 ef11f03` · `b4efaea c7b8a3f 94aeea2 14b257c` |
| 008–009 | `0acc30c 4689ba6` · `a106bd6 ca1a70c 5130c6c` |
| 010 | `bb43462 e3f7014 fdc2c58 3f634fc` |

El commit de este informe cierra REF-011. Consultar los 35 commits con
`git log --reverse --oneline bc3db3b..HEAD` en la revisión de entrega.

## Consolidación posterior a REF-011

CI del [PR #49](https://github.com/Sergiito13/basalt-os/pull/49), HEAD
`6b7e6017e5cd11f1cdfec7bcd659d416304c002b`: [host](https://github.com/Sergiito13/basalt-os/actions/runs/51300704426) 4/4 y [ADV](https://github.com/Sergiito13/basalt-os/actions/runs/51300704517) 3/3.
Windows 115/115 por perfil, Linux 108/108 por perfil y 3/3 controles
adicionales en Debug sin UI. Los binarios de esa revisión son:

| Perfil | Imagen (bytes) | Libres | Sobre reserva de 32768 | DIRAM enlazada |
| --- | ---: | ---: | ---: | ---: |
| interactive | 995392 | 53184 | 20416 | 143931 |
| smoke | 318208 | 730368 | 697600 | 69979 |
| diagnostics | 1007840 | 40736 | 7968 | 144163 |

Interactive y diagnostics disminuyen 2048 bytes respecto a #48 y smoke
no cambia. La DIRAM enlazada no cambia; no equivale a memoria libre física.
Quedan pendientes las mediciones de la placa.

La revisión acotada de los avisos confirmó dos diagnósticos GCC: formato
potencialmente truncado en el indicador de batería (Debug) y listado de
alias locales (Release). MSVC ya no mostró el C4244 histórico. Se acota el
valor numérico de batería y cada campo de alias sin variar las entradas
válidas; pruebas del icono y alias con límites incluidos (`cbf97a3`,
`a84fd68`). Se reutiliza además `parse_number` para brillo respetando los
límites anteriores, incluidos ceros iniciales (`9a0ee33`). Pasaron las diez
comprobaciones locales dirigidas (dos de UI, cinco de alias/catálogo y tres
de brillo), sin retocar referencias visuales. Se debe comprobar CI exacta
tras estos commits; los resultados anteriores no se atribuyen al nuevo HEAD.

La función `Shell::execute` mantiene el despacho de operaciones ya
caracterizado, y `shell.cpp` sigue concentrando el catálogo y los manejadores
locales. Dividirlo de nuevo únicamente por tamaño o trasladar las ramas
restantes sin una necesidad de reutilización demostrada no resuelve la
complejidad semántica y puede afectar al margen de flash. Las rutas de búsqueda
y herramientas no se unifican porque divergen en política de exceso y cursor;
se conserva el código común ya extraído. Las conversiones de la sonda estricta
se revisarán por riesgo y contrato al modificar esos módulos; no se deshabilita
ningún control ni se introduce un cambio masivo cosmético. El dato de cobertura
de la muestra REF-011 sigue identificado como histórico, no como una ejecución
nueva de cobertura tras esta consolidación.
