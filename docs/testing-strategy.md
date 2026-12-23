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

## Firmware

Mantén las tres variantes de [CI](../.github/workflows/cardputer-adv.yml).
Usa el [procedimiento ADV](cardputer-adv.md) con SDK disponible y configuración
separada por perfil. Conserva el log de tamaños y aplica los
[presupuestos](resource-budgets.md). En placa registra revisión, imagen,
alimentación, secuencia reproducible, mínimos de heap y pila, mayor bloque,
respuesta de pantalla y recuperación. Sin placa, identifica explícitamente
esta parte como pendiente. No flashees ni manipules medios del usuario sin
autorización.
