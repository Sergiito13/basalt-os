# Pruebas de reloj y temporizadores

Rama de caracterización: no cambia el comportamiento de producto. El reloj
civil UTC y el reloj monotónico son proveedores independientes. En ADV el
runtime usa esp_timer_get_time()/1000 y actualmente no registra un proveedor
UTC; en el preview de Windows usa GetTickCount64 y un reloj civil del host.
El simulador Studio tiene también un reloj virtual. No se toca ninguno de
estos proveedores.

## Ficha de alcance y aceptación

- Se reutilizan LockFlow, Apps, PowerManager, ResourceMonitor, HeaderNotices y
  AppLifecycle reales. No se duplica su lógica. El ensayo usa dos callbacks
  de reloj sintético y un almacén de ajustes en RAM que cuenta escrituras.
- Ya existen casos básicos date/uptime/sleep en shell_commands_test.cpp,
  cronómetro en apps_launcher_test.cpp, suspensión/fallo de proveedor en
  app_lifecycle_test.cpp, y resistencia integrada cruzando 2^32 en
  integrated_stability_test.cpp. Se añaden casos de frontera y concurrencia
  temporal en lugar de repetir el mismo endurance.
- No se añaden dependencias externas, propietario de estado, migraciones,
  cambios de política o asignaciones en el firmware. El impacto directo en
  flash, RAM de producto, energía y E/S física es nulo porque el destino
  nuevo es exclusivamente un ejecutable CTest de host.
- Aceptación: todos los casos de esta tabla y la suite de host deben pasar.
  Las pruebas no esperan tiempo real, cambian el reloj de Windows ni usan
  periféricos. Un PIN sintético, ningún proveedor físico ni acceso a datos
  personales; se comprueba que no hay escrituras de ajustes ni reinicios.

| Escenario | Evidencia esperada |
|---|---|
| wall-clock | date sigue UTC, incluso fuera de rango; uptime y sleep no dependen de saltos UTC; termina una sola vez en el límite exacto. |
| stopwatch | Tres intervalos suman 3.000 ms incluyendo fracciones de segundo; excluir pausas, cruzar 2^32, impedir reset mientras corre y limpiar al salir. |
| rollback | Rebasa plazo tras retroceso artificial sin underflow; descarta aviso obsoleto; sleep cancelable; supervisor ignora intervalo negativo y respeta 50/51 ms; deadline sin overflow al llegar al límite de uint64. |
| monitor-wrap | Muestreo de 2.000 ms antes y después del wrap uint32; no repite muestra ni trabaja al cerrar; aviso monotónico expira al límite incluso al cruzar 2^32. |
| coincident-deadlines | 59 ticks activos con inhibidor serial; al cumplir 60 s el bloqueo gana a Enter y al tick; no se consulta el reloj para actualizar app bloqueada; el primer evento de wake solo despierta; autenticación y reanudación a 120 s. |
| wait-lock | 128 polls acotados del temporizador; bloqueo precede al vencimiento simultáneo; no hay poll de shell bloqueada; termina solo al autenticar; Escape cancela y la terminal continúa disponible. |

## Reproducción

    cmake --preset desktop-debug
    cmake --build --preset desktop-debug --parallel 1
    ctest --preset desktop-debug -R "^core[.]clock_" -V

Repetir con desktop-release para comprobar la build optimizada. Los escenarios
se registran en la suite y siguen el timeout habitual de CTest (30 s).
Es una prueba sin reloj real ni sleeps; no una medición de latencia física.

## Límites

El retroceso del reloj monotónico se inyecta deliberadamente fuera del contrato
normal del proveedor. Se comprueban las defensas existentes, no una política
de reconstrucción de tiempo transcurrido tras reinicio. El cronómetro depende
de una fuente monotónica válida: un retroceso entre el instante inicial y el
último tick puede reducir el tiempo mostrado; no se afirma tolerancia completa
a este caso de proveedor inválido. Tampoco se verifica un RTC ni la deriva,
suspensión real de ESP32, precisión de alarmas o consumo eléctrico. No existe
una app de alarma instalada en el catálogo actual. El Cardputer ADV queda
pendiente de validación física.

## Resultado de validación local

Windows x86-64, Clang 23.1.7 (LLVM-MinGW), CMake 4.5.1 y Ninja. Build
secuencial de un único job. Baseline 156 casos; con esta ampliación, 162.
Debug: 162/162; Release: 162/162. Seis nuevas pruebas Debug aisladas en
0,15 s (tiempo de ejecución host CTest, no precisión de un dispositivo).
Los controles de métricas C++ (2/2), arquitectura (6/6) y grafo de
dependencias finalizaron correctamente. Sin código de firmware modificado;
la CI remota y la validación en placa requieren revisión posterior.
