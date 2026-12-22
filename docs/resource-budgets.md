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

Los tres perfiles ESP32-S3 de CI comprueban que el binario deja como mínimo
32 KiB de reserva en la partición de aplicación factory efectivamente generada
por ESP-IDF. El resultado imprime tamaños y porcentaje; el trabajo falla si
no se puede determinar la capacidad o no queda la reserva. No es el tamaño de
flash total (8 MB), ni SRAM. No se modifica la tabla de particiones ni se
flashea ningún dispositivo.

Referencia anterior (PR #42, perfil interactivo): 985904 / 1048576 bytes,
62672 bytes de margen (5.98%). Es evidencia histórica, no la medida de esta
rama. Revisar la línea de presupuesto de CI del commit probado y medir la
pila y el heap reales al abrir/cerrar aplicaciones en el dispositivo antes de
imponer límites de ejecución. No hay terminaciones automáticas.
