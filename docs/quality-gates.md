# Controles de calidad

## Controles de integración

- En una PR o push a develop, [CI de host](../.github/workflows/basalt-shell-ci.yml)
  compila y ejecuta CTest en Windows/Linux Debug y Release sin aceptar una
  suite vacía. CTest coteja el catálogo compilado y sus pruebas. CMake
  valida el tamaño de Teide. [CI ADV](../.github/workflows/cardputer-adv.yml) prueba el guardián
  de flash y exige configuración e imagen válidas y el mínimo de
  [reserva factory](resource-budgets.md) en cada variante.
- Ubuntu Debug ejecuta además estos tres comandos. Desde la raíz con Git y
  Python ≥ 3.9 (en Windows sustituye `python3` por `py -3`), añade primero
  al índice los nuevos archivos que deban entrar en la revisión.

~~~sh
python3 -B tools/test-cpp-metrics.py
python3 -B tools/test-architecture.py
python3 -B tools/check_architecture.py
~~~

El último falla por módulos ausentes, ciclos, inclusiones no literales,
dirección prohibida, acceso privado o dependencias externas no revisadas en
core/UI. Consulta el [ADR](adr/0001-portable-core.md) antes de ampliar
`PORTABLE`. El script sigue directivas textuales incluso en ramas inactivas,
busca en el directorio de origen, los dos include públicos y la raíz. Examina
rutas indexadas de las extensiones declaradas en `tools/cpp_sources.py`.
No reproduce el preprocesador, literales crudos, todas las rutas del compilador
ni el linker. Las cabeceras externas o no resueltas de adaptadores aparecen
en el informe y requieren revisión. Los tests pueden incluir detalles de
plataforma. Las [métricas](architecture/refactoring-baseline.md) son
informativas y no bloquean por tamaño.

## Perfiles de host y casos compilados

En CI de host, `BASALT_REVIEW_WARNINGS=ON` aplica a targets propios de
producto y pruebas: GNU/Clang `-Wall -Wextra -Wshadow -Wformat=2 -Wswitch`,
errores selectivos de retorno y formato; MSVC `/W4 /we4715 /we4477`.
El componente propio ADV exige formato y retorno correctos, sin imponer
`-Werror` global a ESP-IDF. El perfil normal conserva sus flags. Ubuntu
Debug configura además sin UI y prueba catálogo, documentos y manifiesto.
`basalt_shell_commands_test --list` permite a CTest descubrir las claves ya
compiladas sin interpretar líneas de C++. `shell.catalogue` compara el
conjunto de pares de nombres con la paleta sin filtro. Cada caso debe
aparecer una sola vez. Se comprueba el rechazo de una omisión, una
traducción incorrecta y un duplicado. Ejecuta CTest después
de compilar el destino. Para generadores multiconfiguración indica también
`-C Debug` o `-C Release`. La detección requiere ejecutar un binario del
host. El contraste de contenido se hace en pruebas, no al configurar.
`build.source_manifest` contrasta las propiedades reales de core y UI
con el orden esperado y los tres registros simulados de ADV.

## Revisión antes de integrar

Compara resultados con la base del cambio, usando igual compilador, versión,
perfil y conjunto de archivos. Justifica y corrige diagnósticos nuevos antes
de integrar. No apliques `-Werror` global al SDK ni suprimas avisos para pasar.
Registra tamaño, DIRAM y margen de los perfiles afectados. No conviertas
umbrales de Monitor en garantías de hardware. Mantén el estado de pruebas
y verificaciones manuales según la [estrategia](testing-strategy.md).

## Evaluación REF-001 y perfiles opcionales

Windows x86_64, LLVM-MinGW Clang 23.1.7. Estas pruebas permiten decidir qué
activar. No son requisitos de las builds de producción.

- `clang-format --dry-run --Werror` pasa en `core/src/system_identity.cpp`,
  detecta divergencias en `core/src/shell.cpp`. Revisar fragmentos modificados.
  Para clang-tidy configura Debug con `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON`
  y ejecuta `clang-tidy -p build/desktop-debug core/src/system_identity.cpp --checks=-*,bugprone-*`
  (entrecomilla el último argumento en la shell). En esa unidad no hubo
  diagnósticos propios, 24 de terceros filtrados. Cppcheck no disponible.
- Con el preset configurado, la muestra siguiente emitió 129 avisos (62
  missing-braces, 64 sign-conversion, 2 shadow, 1 unused-parameter), incluyendo
  cabeceras transitivas, sin deduplicar. No extrapolar al repositorio ni
  mezclar con logs CI. Priorizar conversiones en límites y formatos.

~~~sh
clang++ -std=c++17 -Icore/include -Iui/include -Ibuild/desktop-debug/ui/generated -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Wformat=2 -fsyntax-only core/src/shell.cpp core/src/lock_flow.cpp ui/src/render_chrome.cpp
~~~

- ASan y UBSan juntos pasaron los siete casos siguientes en el host, con el
  directorio bin de LLVM en PATH para los runtimes. LSan independiente fue
  rechazado por el target. No asumir cobertura de fugas ni aplicar estas
  opciones a IDF. Antes de automatizar, validar también el runner previsto.

~~~sh
cmake -S . -B build/sanitized -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON "-DCMAKE_CXX_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer"
cmake --build build/sanitized --parallel 2 --target basalt_system_stability_test basalt_settings_persistence_test basalt_runtime_snapshot_test basalt_render_equivalence_test basalt_studio_bridge
ctest --test-dir build/sanitized --no-tests=error --output-on-failure -R "^(core[.](stability_|settings_)|device[.]runtime_snapshot|ui[.]render_equivalence|simulator[.]studio_bridge)"
~~~

## Cobertura comparable de dos muestras

Desde la raíz, con Clang y sus herramientas LLVM de la misma versión,
Ninja y Python 3.9 o posterior. Utiliza un directorio independiente por
revisión. Ejecuta la versión de `tools/measure-coverage.py` de REF-010
también contra el directorio compilado de la referencia si esta no
contiene el script.

~~~sh
cmake -S . -B build/coverage -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON -DBASALT_BUILD_PIXEL_UI=ON "-DCMAKE_CXX_FLAGS=-fprofile-instr-generate -fcoverage-mapping"
cmake --build build/coverage --parallel 2 --target basalt_shell_commands_test basalt_render_equivalence_test
python3 -B tools/measure-coverage.py build/coverage > build/coverage/report.json
~~~

El script usa los comandos de CTest de un generador de configuración única.
Cada ejecución escribe un perfil nuevo. Se descarta el perfil del descubrimiento.
Se combinan con `llvm-profdata` únicamente perfiles del mismo ejecutable.
`llvm-cov export` informa por archivo bajo core para `shell.command.*` y bajo
ui para `ui.render_equivalence`. Solo se cuentan archivos mapeados de esos
módulos. Quedan fuera pruebas, SDK, generados en build y los otros módulos.
Si falta instrumentación, una muestra está vacía o hay archivos repetidos,
la medición falla. Comparar primero las listas `tests` de ambos JSON. Para cada
métrica dividir la suma de elementos cubiertos por la suma de elementos
mapeados. Registrar ambos enteros junto al porcentaje. No extrapolar estas
muestras a toda la suite ni imponer un umbral sin una serie comparable.

## QA automatizado (candidato a integración)

La matriz previa de siete trabajos se conserva y se ejecuta en PR y push a
develop. La concurrencia distingue workflow, evento y ref: no cancela un
push a develop por una PR distinta. Cancela ejecuciones obsoletas de la
misma ref y evento. Se mantienen permisos de lectura, checkout y subida de
artefactos fijados por SHA; se conserva Docker offline. El workflow fija el digest de ESP-IDF v5.5.4 verificado en los tres perfiles de la [CI del PR #50](https://github.com/Sergiito13/basalt-os/actions/runs/51335990243), y ejecuta sin repull ni red. Cualquier cambio de digest exige revisión y validación de los tres perfiles.

**Obligatorios:** builds y CTest de la matriz, guardas de arquitectura,
manifiesto, catálogo y presupuesto de flash; errores de retorno y formato
en compilaciones propias; suite completa GNU ASan+UBSan (errores no
recuperables), integridad de cobertura y límite de no regresión por módulo.
Cada test tiene etiqueta de subsistema y 30 s de timeout, salvo los plazos
más estrictos preexistentes y el test PowerShell Windows (60 s, claves
sintéticas, sin conexiones externas). El test Windows requiere PowerShell 7
y OpenSSH incluidos en el entorno de CI.

**Informativos para revisión:** restantes avisos GNU/Clang/MSVC/IDF,
clang-tidy 18 sobre core/UI (analizadores core y C++, tres checks bugprone
seleccionados) y diff de clang-format 18 limitado a líneas C++ añadidas o
modificadas; errores de ejecución de herramientas no se ignoran. Los
avisos históricos no justifican desactivar checks. No se convierte toda
la familia de shadow, conversiones, inicializadores o switch en error:
el perfil estricto REF mostró deuda heterogénea, con falsos positivos y
duplicación por cabeceras, y la revisión ampliada deberá establecer una
baseline real. Cppcheck no se incorpora antes de demostrar señal adicional
frente a clang-tidy. El formato no reescribe fuentes y permite promover
`--strict` tras acordar excepciones concretas. No cambiar goldens para
obtener verde.

### Suite completa, cobertura y baseline

El preset `desktop-instrumented` se ejecuta en Linux con GCC 13, gcov 13
y gcovr 8.6 en entorno aislado (dependencia de herramientas de CI, no del
producto). Se compila una vez con ASan, UBSan y cobertura; se ejecuta
CTest completo. La cobertura se exporta por fuente y módulo (core, UI,
simulador y adaptadores firmware compilados en host). No es cobertura
de placa, ni mide RAM o latencia físicas. Se conservan las muestras LLVM
históricas; el agregado multibinario LLVM produjo advertencias de
funciones con datos incompatibles en Windows y no se toma como resultado
válido ni como baseline. No se extrapola.

~~~sh
cmake --preset desktop-instrumented -DCMAKE_CXX_COMPILER=g++-13
cmake --build --preset desktop-instrumented
ASAN_OPTIONS=halt_on_error=1:detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 \
  python3 -B tools/measure-coverage.py build/desktop-instrumented --suite --gcov gcov-13 > cobertura.json
~~~

El script exige build fresco sin contadores previos, suite no vacía, fuentes
únicas y contadores válidos. El descubrimiento del catálogo forma parte
del procedimiento para ambas revisiones. El baseline inicial se genera en
CI desde el commit anterior a QA, `0f94a484ed1e5ba114d2c782c7bac82782281685`,
con los mismos flags, herramientas y selección Linux. El resultado resumido
debe conservarse en `tools/coverage-baseline.json` después de su revisión,
para no recompilar la base en futuras ejecuciones. No se inventan umbrales
absolutos ni se usa el porcentaje gcov anterior como dato equivalente.
Respecto al baseline se permite hasta 1 punto porcentual en líneas y 2 en
funciones y ramas por módulo, y no se permite perder casos CTest existentes.
Cambiar herramientas o scope exige nueva baseline revisada; no reducirla
para pasar. Los JSON con factores numerador/denominador, diagnósticos y
formato se publican como artefactos de CI durante 14 días. Se validan los
casos sintéticos de pérdida, alcance incompatible, duplicidad y tolerancias
con `python3 -B tools/test-coverage.py`.

Local: `desktop-debug`, `desktop-release`, `desktop-review` y
`desktop-instrumented` tienen configure/build/test presets. Arquitectura,
manifiesto y guardas de presupuesto siguen siendo independientes. Usa el
perfil apropiado, no repitas builds sin cambios. En Windows, ASan/UBSan y
cobertura completa quedan fuera de la garantía del job Linux; las herramientas
instaladas y el compilador deben permitir el perfil seleccionado.

La evidencia final de CI y la baseline fijada deberán constar en el PR antes
de integrar. Validación física ADV sigue pendiente.