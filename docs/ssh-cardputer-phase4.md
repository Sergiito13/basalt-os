# SSH en Cardputer ADV: fase 4

La fase 3 valida la sesión integrada en Windows con OpenSSH y ConPTY. Ninguno
de los dos se traslada al ESP32-S3. El firmware actual es un diagnóstico por
serie de la microSD: no tiene teclado/pantalla integrados ni red operativa.

## Orden de integración

1. Compilar la base actual con un ESP-IDF fijado antes de cambiar el firmware.
   Conservar el diagnóstico de la microSD como control de regresión.
2. Integrar entrada/pantalla y Wi-Fi en modo estación. Wi-Fi apagado al
   arrancar, conexión iniciada localmente, estado visible y desconexión que
   libere recursos. Durante las primeras pruebas, usar configuración de
   sesión en RAM y no grabar credenciales en SD ni firmware.
3. Probar una biblioteca cliente SSH mantenida con un programa pequeño y
   medir tamaños antes de incorporarla. Requisitos: huella de servidor
   preconfigurada, Ed25519, una única sesión, PTY 38 × 12 y credenciales que
   no salgan del dispositivo. No llevar a firmware las pruebas o dependencias
   de Windows. No aceptar una huella nueva para habilitar una conexión.
4. Alimentar el mismo modelo de terminal desde el proveedor de dispositivo,
   con entrada y salida acotadas. El backend debe notificar desconexiones sin
   bloquear la interfaz y limpiar datos locales al cerrar la sesión.
5. Conservar como no verificado todo lo que dependa de la radio, pantalla,
   teclado, memoria, estabilidad o batería hasta probarlo físicamente.

## Compilación sin hardware

En PowerShell 7, desde la raíz del proyecto:

    docker pull espressif/idf:v5.5.4
    .\tools\build-cardputer.ps1
    .\tools\build-cardputer.ps1 -WifiPrototype -BuildDirectory "$PWD\build\cardputer-esp32s3-wifi"

La imagen es de Espressif. La compilación va sin acceso de red y monta el
repositorio en solo lectura. Las salidas quedan en build/; no hay flasheo.
El script comprueba que existe el binario y muestra tamaño y SHA-256.

La variante Wi-Fi añade un backend WPA2/3 personal con configuración en RAM,
sin contraseña en el binario, logs ni SD. Se mantiene apagado si no se invoca
start. El programa actual solo informa del estado local de la radio por serie;
todavía no tiene pantalla de conexión ni arranca un cliente SSH en el ESP32.

Validación de software: 18 pruebas CTest en Windows, incluida la prueba
de tamaños límite y rechazo de datos Wi-Fi inválidos. Esto no comprueba
asociación Wi-Fi, DHCP, teclado, pantalla ni funcionamiento físico.
Referencia: [Wi-Fi del ESP32-S3](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/wifi-driver/station-scenarios.html).
\n
## Resultado de compilacion (2026-12-14)

ESP-IDF v5.5.4, ESP32-S3. Ambas variantes compilaron sin flashear.
Hashes de los binarios locales de esta ejecucion, no de un build reproducido
desde el commit publicado (ESP-IDF incorpora metadatos de compilacion).

| Variante | Binario (bytes) | DIRAM estatica (bytes) | SHA-256 |
| --- | ---: | ---: | --- |
| baseline | 343936 | 69451 | 4fdbe07ecd680d58bd1c099ed36660d43b1d628f1e873e4ab6c22730086d50c4 |
| wifi | 346784 | 70087 | f51b2f27f13e42e8060d9947544b936bcfaeab371836e16028875913ac16e644 |
