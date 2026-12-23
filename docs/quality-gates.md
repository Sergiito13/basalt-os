# Controles de calidad

## Controles de integración

- En una PR a develop, [CI de host](../.github/workflows/basalt-shell-ci.yml)
  compila y ejecuta CTest en Windows/Linux Debug y Release sin aceptar una
  suite vacía. CMake coteja el catálogo y sus pruebas, y valida el tamaño de
  Teide. [CI ADV](../.github/workflows/cardputer-adv.yml) prueba el guardián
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

- `-fprofile-instr-generate -fcoverage-mapping`, `llvm-profdata merge` y
  `llvm-cov report` funcionaron con `system_identity_test.cpp` enlazado a
  `system_identity.cpp`. Para REF-010, separar perfiles por proceso y
  ejecutable, combinar objetos sin doble conteo y filtrar tests, SDK y
  generados antes de fijar una referencia de cobertura global.
