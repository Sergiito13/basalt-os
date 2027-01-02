# ADV: watchdog de progreso de la aplicación

El runtime interactivo/diagnóstico suscribe **solo su propia tarea principal**
al Task Watchdog Timer (TWDT) de ESP-IDF 5.5.7 antes de inicializar NVS.
`esp_task_wdt_add(nullptr)`, `esp_task_wdt_reset()` y `esp_task_wdt_delete(nullptr)`
comprueban el resultado; si no se puede suscribir, no se abre almacenamiento.
El perfil smoke conserva su ensayo único sin suscribir la tarea de aplicación.
El watchdog de interrupciones y ambas tareas idle siguen habilitados.

El TWDT tiene configuración **global compartida**: 30 s por ventana (antes,
5 s por defecto sin pánico), incluidas las tareas idle; pánico y reinicio del
SDK habilitados explícitamente. Se acepta esta ventana conservadora para los
presupuestos de E/S, derivación de claves, arranque y cierre normales. No es
una garantía de plazo exacto por tarea ni de latencia física. Las guardas de
compilación y `check-cardputer.sh` comprueban el sdkconfig generado de los tres
perfiles. No se toca el reloj de pared ni se deshabilita el IWDT.

Se alimenta el watchdog **solo tras el retorno del trabajo de la tarea**, al
completar fases de inicio/sesión, un paso completo del bucle de entrada/render
o una pausa deliberada. El backoff periférico existente (hasta 60 s) se divide
en intervalos de hasta 1 s tras completar las llamadas de cierre. No se añade
un alimentador en otro hilo, no se alimenta mientras una llamada FAT/NVS está
bloqueada, no se elimina una tarea ajena y no se cambia el mecanismo de las
radios: sus workers asíncronos no están suscritos a este watchdog y un bloqueo
solo en ellos puede no ser detectado; sus guardas de propietario y cierre
incertidumbre permanecen intactas. Si el reset del TWDT devuelve error, se sale
por el cierre normal del runtime; no se ordena un reinicio a ciegas.

## Recuperación después de un reset observado

Un segundo marcador RTC_NOINIT de 8 B (dos palabras complementarias) conserva
la última fase de la tarea: runtime, inicialización/lectura/escritura NVS,
lectura/montaje/cierre SD o escritura SD. La fase de escritura se conserva
durante consultas anidadas; la cuarentena confirmada permanece en el marcador
si se produce otro TASK_WDT antes del reinicio deliberado. No guarda datos, nombres, rutas, credenciales ni
contadores en flash. Solo `ESP_RST_TASK_WDT` y el marcador completo permiten
usar esta indicación: no demuestra cuál de las tareas suscritas disparó el
reset. Un marcador ilegible, reset de software, arranque en frío, brownout,
IWDT u otra causa no justifican una cuarentena nueva de almacenamiento.

El evento `reset_watchdog` original conserva la causa del SDK; se registra
`boot_interrupted` y la fase previa mediante una etiqueta fija en serie, sin
cambiar el vocabulario de BSF. Una indicación válida abre el modo seguro aun
si el marcador de arranque anterior estaba estable (30 s). No se relaja PIN,
no se borra NVS ni se rearma microSD. Si la fase era NVS, se bloquea todo el
almacén durante ese arranque, sin volver a inicializarlo, y el dueño permanece
bloqueado. Para SD se bloquean montaje y reconexión hasta reinicio deliberado
(se presenta como medio expulsado para impedir reintentos de sondeo). Se
registran las incidencias existentes `nvs_failed`/`sd_unavailable`. El usuario
debe conservar la tarjeta e investigar antes de volver a montar. Un segundo
TWDT durante ese arranque de recuperación detiene el runtime antes de E/S,
con diagnóstico fijo por serie y necesidad de reinicio manual; no inicia un
nuevo ciclo automático de aplicación. No se garantiza evitar resets ajenos
al TWDT de aplicación ni retención RTC en corte de energía.

## Límites cooperativos, integridad y fallos

- SD conserva los presupuestos existentes (recorridos 1500 ms/256 entradas,
  lote 3000 ms/128 llamadas, escritura nueva exclusiva verificada 3000 ms).
  La consulta de capacidad ahora comparte el presupuesto del lote y no retorna
  un resultado tardío como completo. El smoke empieza su lote tras montar.
  Las comprobaciones ocurren entre llamadas: no cancelan FAT ni SPI dentro de
  una llamada iniciada. Se mantiene el timeout específico del SDK por comando:
  `SDSPI_HOST_DEFAULT` establece `command_timeout_ms=0` y `sdmmc_send_cmd`
  usa el timeout propio del comando (o defecto); sobrescribirlo globalmente
  también alteraría los tiempos legítimos de escritura/erase y no garantizaría
  un plazo global FAT. No se añade borrado, formateo ni escritura in-place.
- NVS tiene ahora una ventana cooperativa de 10 s por operación
  inicialización/lectura/escritura: comprobar al retornar de apertura y
  lectura, y antes de empezar una mutación. Si `set`/`erase` ya empezó, se
  permite su commit si retornó correctamente y se cierra el handle aunque
  expire la ventana; se devuelve fallo/incierto y se bloquean posteriores
  operaciones NVS del arranque. No se reintenta automáticamente ni se afirma
  que el dato no haya cambiado. Si la sesión estaba desbloqueada, se cierra
  mediante su salida normal y vuelve al acceso bloqueado.
- Un reset real del watchdog puede ocurrir dentro de una operación SDK que no
  retorna, incluso durante escritura/commit. No se promete atomicidad FAT,
  preservación física absoluta ni recuperación forense. El diseño copy-only
  sigue evitando truncar/sobrescribir el original y conserva las salidas
  temporales dudosas para revisión manual. El watchdog no repara datos.

## Verificación y límites

`device.application_watchdog` modela bloqueo sin progreso, timeout, reset
cualificado/ignorado, corrupción del marcador, fase anidada, reintento de
recuperación, suscripción/feed/cierre fallidos y espera deliberada de 60 s.
`device.watchdog_nvs` ejecuta los adaptadores reales de ajustes/historial sobre
un SDK sintético: apertura tardía no modifica, un set iniciado termina commit
+close, lecturas tardías y cuarentena impiden nuevas llamadas. No usa tarjeta ni
NVS real. Los ensayos de owner, safe boot, SD copy-only y recuperación
periférica siguen siendo aplicables. No se añade código a BSF ni nuevos campos
persistentes. RAM de RTC +8 bytes, estado pequeño externo a LockFlow; el coste
SDK de flash, pila e heap requiere CI y validación física.

Fuentes oficiales de la versión fijada:
- [TWDT API y límites](https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32s3/api-reference/system/wdts.html)
- [Kconfig ESP-IDF v5.5.7](https://github.com/espressif/esp-idf/blob/v5.5.7/components/esp_system/Kconfig)
- [SDSPI inicializador y timeouts](https://github.com/espressif/esp-idf/blob/v5.5.7/components/esp_driver_sdspi/include/driver/sdspi_host.h), [sdmmc_send_cmd](https://github.com/espressif/esp-idf/blob/v5.5.7/components/sdmmc/sdmmc_cmd.c)
- [NVS API](https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32s3/api-reference/storage/nvs_flash.html)

Pendiente prueba física explícitamente autorizada con fuente estable y medio
prescindible: tiempo real del TWDT, causa reset, retención RTC, arranque
repetido, suspensión/latencia, tiempos NVS/FAT, integridad fuera del dispositivo,
heap/pila y ausencia de falsos watchdogs. No se ha conectado ni flasheado placa.
