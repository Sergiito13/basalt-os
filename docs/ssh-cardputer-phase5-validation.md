# Fase 5: aceptación física de Basalt Shell SSH

**Estado: sin ejecutar.** Requiere una Cardputer ADV y el firmware de fase 4
con SSH saliente funcional. Las pruebas de Windows y una compilación cruzada
no cuentan como evidencia física.

## Preparación

- Identificar la placa, commit, SHA-256 del binario, versión ESP-IDF, batería,
  brillo fijo, red de pruebas y distancia aproximada al router.
- Usar un servidor de pruebas propio, una cuenta sin privilegios y una clave
  de prueba dedicada. Registrar la huella obtenida desde la consola del
  servidor. No guardar claves, contraseñas, SSID ni contenido de la sesión en
  los informes. Confirmar que existe un camino de recuperación antes de
  flashear; no tocar eFuses ni activar opciones irreversibles en esta fase.
- Registrar el log serie de diagnóstico si hace falta; no usar USB conectado a
  carga para la medición de autonomía.

## Casos funcionales

| ID | Prueba | Criterio |
| --- | --- | --- |
| BOOT | 3 arranques en frío | Bloqueo visible, teclado funcional y radio apagada hasta activarla. |
| UI | Bloqueo, menú y terminal a 240 × 135 | Sin cortes ni superposición; teclado y cursor responden. |
| SD | Abrir fichero de una microSD de prueba y expulsarla sin leer | No hay escrituras ni reinicio. Si falta, se informa y la interfaz sigue operativa. |
| NET | Conectar a la red de pruebas y consultar IPv4 | DHCP válido; si los datos son incorrectos, se puede cancelar y volver al menú. |
| SSH | Entrar por clave, comando remoto, flechas, Ctrl+C, top, nano sin guardar y exit | Identidad remota distinguible; exit vuelve a Basalt sin reiniciar. |
| TRUST | Huella inesperada y clave de cliente incorrecta, en dos ensayos controlados | Se rechazan sin sustituir el registro de confianza ni degradar a contraseña remota. |
| DROP | Cortar el Wi-Fi durante una sesión y recuperarlo | La interfaz sigue respondiendo; no queda sesión abierta y una conexión nueva funciona. |
| REPEAT | 20 ciclos abrir / ejecutar / cerrar; alternar exit y Esc | 20/20 sin bloqueos, reinicios ni sesiones huérfanas en el servidor. |
| IDLE | Mantener abierta una sesión de prueba 30 minutos | Sin reinicios, congelaciones ni crecimiento sostenido de RAM. |
| POWER | Repetir dos veces tres estados: Wi-Fi apagado, conectado sin SSH y sesión SSH | Misma carga inicial, brillo, red y guion. Guardar tiempos medidos y no extrapolar desde una lectura puntual. |

## Memoria y rendimiento

Medir RAM interna libre, bloque libre contiguo más grande y mínimo de RAM
libre en arranque, antes de conectar, durante el pico de negociación y al
cerrar. Comparar el mismo estado tras el primer ciclo estable y tras el ciclo
20. El mínimo acumulado sirve para conocer el pico de uso, no para detectar
por sí solo una fuga. Guardar separado el tamaño del binario y la capacidad
de la partición de aplicación. Referencia:
[API de memoria ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/system/mem_alloc.html).

Cronometrar conexión y vuelta al prompt con un temporizador local, sin incluir
el tiempo de escribir la frase de paso. No declarar un objetivo de autonomía
hasta tener las mediciones de referencia de esta misma unidad.

## Resultado

Por cada caso: ID, fecha, commit/SHA, condiciones, repetición, medición,
resultado (PASA/FALLA/NO EJECUTADO) y una nota breve. Guardar informes y logs
fuera de Git. Se cierra la fase cuando los casos funcionales tienen evidencia
y las mediciones de memoria y batería están recogidas. Cualquier fallo de
seguridad, reinicio o pérdida sostenida de memoria bloquea el cierre.

## Ensayo previo en PC

El 14 de diciembre pasaron las 18 pruebas CTest en Windows. Además se
repitieron 20 veces seguidas, sin fallos, las suites core.ssh_client,
core.remote_terminal, core.wifi_profile y simulator.ssh_pty (80 ejecuciones).
El proceso de prueba de pseudoconsola es local: este ensayo no cuenta como
20 conexiones SSH reales ni sustituye los ciclos en la Cardputer.
