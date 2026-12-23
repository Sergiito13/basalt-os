# Presupuestos de recursos — fase 1

La tercera página de Monitor muestra el mayor bloque libre contiguo del heap
interno de 8 bits (el mismo conjunto de capacidades del sondeo existente),
su margen, el margen mínimo histórico de heap y el margen mínimo histórico
de pila de la tarea de interfaz. Flechas cambian de página; no se añade un
sondeo de fondo, memoria dinámica, acceso a archivos ni actividad de radio.

| Indicador | Bajo (inclusive) | Crítico (inclusive) |
| --- | ---: | ---: |
| Mayor bloque actual / heap mínimo histórico | 32 KiB | 16 KiB |
| Pila mínima histórica de interfaz | 2 KiB | 1 KiB |

Son umbrales conservadores de revisión y no garantías de asignación, aislamiento
por aplicación ni límites físicos comprobados. Por encima del umbral se muestra
«Sin aviso», no «seguro». El mayor bloque no equivale al heap libre total. Un
valor ausente o incoherente se muestra como no disponible; cero es una lectura
crítica. Los límites de ADV no se aplican a la RAM del ordenador. Las pruebas
de host verifican estados y transiciones con muestras sintéticas. La calibración
física sigue pendiente.

Los tres perfiles ESP32-S3 de CI comprueban el binario real frente a la
partición factory generada por ESP-IDF, y fallan con menos de 32 KiB libres.
El [ADR 0005](adr/0005-flash-partition.md) documenta la tabla propia de
2,5 MiB, preservando NVS y PHY y los 8 MiB configurados de flash total.
El gate compara la tabla generada con el CSV versionado, verifica alineación,
solapes, capacidad configurada y reserva. El literal de reserva en
`core/include/basalt/boot_diagnostics.hpp` es compartido con Python: el gate
falla si no puede leerlo inequívocamente y su test exige 32 KiB. No cambia
la RAM ni flashea dispositivos. Los tamaños finales se miden en los tres
trabajos CI y la capacidad física sigue pendiente de comprobación en placa.

Referencia anterior (PR #42, perfil interactivo): 985904 / 1048576 bytes,
62672 bytes de margen (5.98%). Es evidencia histórica, no la medida de esta
rama. Revisar la línea de presupuesto de CI del commit probado y medir la
pila y el heap reales al abrir/cerrar aplicaciones en el dispositivo antes de
imponer límites de ejecución. No hay terminaciones automáticas.

## Documentos y búsquedas en host (REF-008 y REF-009)

Referencia `94aeea2` y código `ca1a70c`, tras el
[ADR 0004](adr/0004-local-commands-and-input.md). En Windows x86_64 con
Clang 23.1.7 se observó que asignar un modelo vacío creaba un temporal
del tamaño de sus datos. Se aplica el mismo patrón de reconstrucción en
sitio que en Shell y Editor. El modelo captura antes el identificador del
proveedor prestado. El almacenamiento sigue perteneciendo al propietario
del modelo. No se reserva heap. Las vistas prestadas caducan al cerrar.
Las filas se rellenan con el valor de una sola fila. Se descartó hacer lo
mismo en `FileBrowser::preview_` porque no mejoró la pila de `enter` y
añadía 128 bytes de código en esta sonda.

Para repetir en cada revisión, compilar por separado los fuentes de
`core/src` indicados abajo. Ejemplo para el Visor desde la raíz con el
directorio de salida creado y el toolchain en PATH.

~~~powershell
clang++ -std=c++17 -Os -DNDEBUG -fstack-usage -Icore/include -c core/src/file_viewer.cpp -o build/file_viewer.obj
llvm-size build/file_viewer.obj
Get-Content build/file_viewer.su
~~~

| Marco propio en bytes | Referencia | Resultado |
| --- | ---: | ---: |
| FileViewer open | 888 | 184 |
| FileViewer close | 744 | 40 |
| FileViewer poll | 648 | 312 |
| FileBrowser open | 504 | 40 |
| FileBrowser load | 264 | 56 |
| ShellSearch begin | 552 | 120 |
| ShellSearch begin_text | 616 | 280 |
| Card read_block | 136 | 136 |

Los marcos propios excluyen llamadas. Por ejemplo, el nuevo `ShellSearch::reset`
usa 40 bytes y `FileBrowser::close` 56. No sumar ahorros de rutas distintas.
Los tamaños de LockFlow, Shell, ShellSearch, FileViewer y FileBrowser se
mantienen en 12024, 6120, 432, 696 y 448 bytes respectivamente en host.

En REF-008 los objetos de file_browser, file_viewer y shell_search pasan de
9246 a 8808 bytes de text. Incluyendo además card, shell, shell_tools y
text_editor, entre la referencia y el final de REF-009 los siete objetos
COFF suman 80949 → 80467 de text, 25071 → 25043 de data y cero de bss.
Los metadatos y símbolos previos al enlace impiden interpretar estas cifras
como flash o RAM de ADV.

La prueba sintética de una línea larga transfiere 768 bytes en el primer
sondeo y ninguno en 16 sondeos tras cancelar. El reloj de medios conserva
5000 ms incluso al pasar por cero en 32 bits. Se mantienen la espera del
bucle, las tiras de pantalla, el cursor de 500 ms y la suspensión sin
transferencias de pantalla. Cambiar cadencias requeriría medir latencia y
consumo reales. Revalidar los tres perfiles IDF y el margen de diagnostics
(5920 bytes sobre el mínimo en la [CI histórica](architecture/refactoring-baseline.md)).
En placa quedan pendientes heap mínimo, mayor bloque, pila, latencia de
entrada y pintado, extracción de SD y consumo bajo la misma carga.
