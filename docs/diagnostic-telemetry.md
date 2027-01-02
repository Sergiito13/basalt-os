# BSM1: telemetría mínima ADV por serie (diagnostics)

Solo el perfil **diagnostics** de `tools/check-cardputer.sh` (mock ifconfig y
ADC de diagnóstico habilitados) incorpora BSM1, trace facility de FreeRTOS,
USB Serial/JTAG y sensor interno de temperatura. Interactive y smoke no
incluyen el productor ni sus nuevos drivers/configuración diagnóstica.
En diagnostics la consola normal permanece UART0; la consola secundaria USB
se deshabilita para que el productor tenga un propietario exclusivo del
canal USB y no comparta FIFO con los logs del SDK. No se crea un intérprete
ni se leen comandos desde RX. Para ver los logs normales por USB se conserva
el perfil interactive anterior; BSM1 no reemplaza los logs de recuperación.

La tarea principal CPU0 instala el driver únicamente al estar desbloqueada,
en sesión normal con pantalla activa (no modo seguro, timeout NVS, apagado o
reposo) y observar enlace USB. Estar conectado no implica que el cliente esté
leyendo datos. Se exige margen interno conservador de 32 KiB libres y bloque
máximo 4 KiB para instalar; no son medidas de consumo. TX 2048 B, RX 128 B
acotados (RX nunca interpretado), línea máxima 1024 B y snapshot estático de
32 tareas. No hay un productor en segundo plano, red, fichero, NVS, escritura
SD, nueva autenticación, ni modificación de BSF. Una sola muestra cada 2 s
como máximo, sin ráfagas para recuperar huecos, y una sola línea pendiente:
`usb_serial_jtag_wait_tx_done(0)` y `usb_serial_jtag_write_bytes(...,0)` no
esperan al cliente; si no hay espacio, se descarta la muestra. En el SDK
5.5.7 la escritura intenta mutex/ringbuffer con cero ticks y retorna todo o
cero; no se usa el VFS de consola (puede hacer spin y descartar bytes).
La desconexión, bloqueo, reposo o salida cierran el driver sin esperar flush;
una última línea ya en tránsito puede llegar incompleta al cliente, que debe
rechazarla. Si falla el cierre se retiene estado y no se reclama quiescencia
ni se vuelve a adquirir. La propia placa no ejecuta nada recibido por serie.

## Contrato BSM1

`protocol/bsm1-contract.json` es un fixture de valores independiente, copiado
byte a byte en Studio. Cada registro es `BSM1 ` seguido por JSON ASCII y LF,
1024 B máximo incluyendo prefijo y LF. Claves exactas:

- `ms`: monotónico desde arranque, entero hasta 9007199254740991, no hora
  civil. El host debe distinguir un reinicio de una continuación.
- `heap`, `heapMin`: bytes de heap interno de 8 bits y mínimo observado por
  SDK (no memoria total ni memoria física externa). No se inventan números
  si la muestra es inconsistente; se descarta el registro.
- `tempDeciC`: temperatura del silicio ESP32-S3 (décimas de °C, **no ambiente**).
  Una lectura con driver oficial, rango elegido -10..80 °C, enable/get/disable
  una vez por muestra solo en sesión diagnóstica apta. Fuera de rango, fallo
  o medición tardía son `null`; si una llamada retorna después de 50 ms de
  presupuesto cooperativo se deshabilita el sensor para el resto del arranque.
  No es un plazo duro de SDK dentro de una llamada; WDT supervisa el runtime.
  Handle se libera al salir/bloquear; un cierre incierto bloquea nueva lectura
  y mantiene estado no quiescente. No se calibra a temperatura ambiente.
- `batteryMv`: último mV válido de la lectura **ya solicitada** por Monitor o
  terminal con ADC de diagnóstico y ambas radios inactivas. Caduca a los 4 s,
  se invalida con radio activa, bloqueo/reposo o fallo. No se dispara lectura
  ADC desde telemetría, no se infiere carga ni porcentaje. `null` si N/D.
- `wifi`, `ble`: estado local discreto `idle`, `busy`, `scanning`, `connected`,
  `fault`, `unavailable`; BLE no implementa conexiones. Sin SSID/BSSID/MAC,
  IP, nombres, RSSI, UUID, claves, paquetes o datos de terceros.
- `tasks`: hasta 8 registros `[id,nombre,stackFreeBytes]` de una instantánea
  RTOS de hasta 32. Se usa `xTaskNumber` real copiado y la marca de agua de
  pila del SDK, en bytes comprobados para Xtensa (`sizeof(StackType_t)==1`),
  no palabras, no pila actual. Se identifica `app_main` solo por coincidencia
  con el handle actual; otros nombres son `task-<id>` derivados de ese número,
  nunca se accede a `pcTaskName` ni se dereferencia un TCB/handle tras salir
  de `uxTaskGetSystemState`. IDs/nombres únicos; `tasksComplete` solo true
  cuando se incluyeron todas las filas válidas de la instantánea. Si supera
  32, cambia durante la captura, falta evidencia, hay truncamiento >8 o
  IDs ambiguos, false; puede haber lista vacía. La captura se limita al modo
  diagnóstico; API de depuración puede retener scheduler internamente.
  Si tarda >20 ms en retornar, se desactiva el muestreo de tareas por el resto
  del arranque, sin afirmar plazo duro ni rendimiento físico medido.
- `reset`: causa fija SDK (power_on/software/task_wdt/int_wdt/watchdog/panic/
  brownout/other). No se exportan etiquetas libres o detalles de credenciales.

No se guarda telemetría en el dispositivo. Studio decide si conserva una
sesión local con consentimiento. La actividad USB/sensor/trace diagnóstica
puede cambiar RAM, pila, corriente y latencia; no es una medida de consumo
sin esa instrumentación. Interactive y smoke conservan su propio propósito.

## Validación

`device.bsm1_formatter` comprueba campos, capacidad, cadencia, nombres y
cache; `device.diagnostic_telemetry` ejecuta el adaptador de producción con
SDK sintético (cable cerrado, sesión no apta, backpressure, temperatura válida/
fallo/retorno tardío y cierre, snapshot truncado/lento, puntero de nombre inválido
no accedido, salida con causa fija y cero ticks). El test Python
`tools/test-bsm1-contract.py <basalt_bsm1_test>` compara dos líneas nativas
byte a byte y 18 casos inválidos del fixture. El manifiesto de fuentes verifica
que no se agregaron los drivers a otros perfiles. Compilación ADV real y
mediciones de pila/flash/DIRAM requieren CI; USB, temp, tiempos y estabilidad
físicos requieren una sesión con tarjeta explícitamente autorizada. No se ha
flasheado, conectado ni activado hardware en estas pruebas.

Fuentes oficiales ESP-IDF 5.5.7: [USB Serial/JTAG API](https://github.com/espressif/esp-idf/blob/v5.5.7/components/esp_driver_usb_serial_jtag/include/driver/usb_serial_jtag.h),
[implementación write/wait](https://github.com/espressif/esp-idf/blob/v5.5.7/components/esp_driver_usb_serial_jtag/src/usb_serial_jtag.c),
[sensor interno](https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32s3/api-reference/peripherals/temp_sensor.html),
[FreeRTOS TaskStatus](https://github.com/espressif/esp-idf/blob/v5.5.7/components/freertos/FreeRTOS-Kernel/include/freertos/task.h),
[stack type Xtensa](https://github.com/espressif/esp-idf/blob/v5.5.7/components/freertos/FreeRTOS-Kernel/portable/xtensa/include/freertos/portmacro.h).
