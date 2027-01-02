# Inspector Wi-Fi (Cardputer ADV)

Desde **Apps → Red**, pulsa **Fn+2 (Wi-Fi)**. En el simulador de Windows
usa **F2**: los datos de esa vista son ficticios y se marcan como **DEMO**.
El escaneo y el diagnóstico IP/DNS siguen siendo independientes. Solo el Gestor Wi-Fi, abierto manualmente, permite iniciar una asociación.

- **Redes:** usa las flechas verticales para elegir un punto de acceso. **OK**
  mide la señal de ese punto; **Fn+2** abre Canales. El barrido es pasivo,
  de 2,4 GHz y está sujeto a los canales permitidos por el controlador.
  Se conservan en memoria hasta 24 resultados y se muestra el tipo de
  seguridad anunciado.
- **Cobertura:** se vuelve a escanear solo el canal del punto seleccionado
  con una pausa de dos segundos entre escaneos. No es una lectura
  continua. No mezcla repetidores con el mismo nombre: sigue su BSSID.
  Si el punto deja de aparecer, muestra **Sin señal** y se interrumpe la
  curva. **OK** pausa/reanuda; **Fn+2** reinicia las últimas 32 lecturas.
- **Canales:** abre en el canal de la red elegida. Con **Fn+← / Fn+→** en
  Cardputer (flechas en el simulador) puedes recorrer la gráfica;
  **OK** hace otro barrido. Las barras son un índice relativo calculado
  de los canales vecinos y la potencia de los puntos visibles. No
  representan porcentaje de tiempo ocupado, ni saturación, ni miden
  fuentes no Wi-Fi. Un canal sin barra no se garantiza libre.
- **Ocupación:** si el punto seleccionado anuncia el campo BSS Load en
  una baliza, el porcentaje es la fracción de tiempo que **ese punto**
  detecta ocupado su canal. Si no anuncia el dato, o estás mirando otro
  canal, se muestra **No disponible**. No se calcula un porcentaje a partir
  de RSSI, ni se usa el porcentaje de un canal para rellenar otro.
- **Volver:** **Fn+`** vuelve a la lista, y desde allí al diagnóstico.
  No cambia el canal de tu router ni guarda datos en SD.

El firmware no inicia Wi-Fi al arrancar. La radio se utiliza en un trabajo
acotado fuera del bucle de teclado y se apaga al acabar el escaneo. Al salir,
se descarta el resultado pendiente y no se programan nuevos barridos. No
registra tramas ni analiza tráfico; solo lee el dato público opcional de
las balizas y usa el escaneo estándar del SDK. El inspector pasivo no ofrece inyección, ataques ni pruebas de Internet.

## Prueba física pendiente

En un ADV con dos puntos propios de 2,4 GHz (idealmente con el mismo SSID),
verifica selección, nombres, canal y RSSI. Aléjate, pausa, vuelve y confirma
que el teclado sigue respondiendo. Prueba un punto que anuncie BSS Load y otro
que no; compara con el dato de ese punto y cambia de canal sin arrastrar su
porcentaje. Repite abrir/salir del inspector y comprueba la memoria libre
desde el Monitor del sistema. No se requiere clave para medir ni se flashea desde esta función.

## Gestor de conexión: fase A (sesión local)

Selecciona una red autorizada de 2,4 GHz de la lista pasiva y pulsa **Fn+1**
(o **Tab**; en Windows **F1**). En redes personales introduce una clave de
8–63 caracteres ASCII imprimibles. Se muestra únicamente una máscara de
asteriscos. **OK** inicia una asociación explícita. No se admiten claves PSK
hexadecimales crudas de 64 caracteres ni contraseñas SAE cortas en esta fase.

Modalidades de fase A:

- **WPA2-Personal:** clave; si la baliza indica WPA/WPA2, umbral mínimo WPA2,
  nunca WPA antiguo.
- **WPA3-Personal / WPA2-WPA3 mixto:** clave, umbral WPA3, PMF obligatorio,
  SAE H2E y Hunting-and-Pecking soportados por el SDK, transición deshabilitada
  cuando la red lo indica. No se intenta WPA2 como alternativa a WPA3.
- **Abierta:** sin clave y con confirmación de advertencia de ausencia de cifrado.
- **OWE (Enhanced Open):** sin clave, confirmación de cifrado sin autenticación
  del AP; umbral OWE y PMF obligatorio. No cambia a red abierta si falla. En
  despliegues de transición OWE hay que seleccionar la entrada OWE real; no se
  sigue automáticamente el alias abierto.
- **Oculta/manual:** **Fn+3** (Windows **F3**) abre entrada de SSID exacto (1–32
  caracteres ASCII) y selector WPA2/WPA3/mixto/OWE/abierta. No hace un nuevo
  barrido de aplicación; al confirmar, el SDK puede buscar el SSID durante
  asociación. En modo oculto no conocemos BSSID/canal antes de conectar;
  verificamos el SSID y clase de seguridad observada antes de anunciar IPv4.

Las redes WEP, WPA-TKIP solo, Enterprise y modos desconocidos se muestran pero
no tienen acción de conexión automática. La selección de un AP visible fija
BSSID, SSID, canal y clase anunciada; no se usa un nombre que haya sido sustituido
para mostrar en ASCII. La comprobación de la clase observada no equivale a una
inspección criptográfica del método finalmente negociado por el controlador;
se aplica además el umbral mínimo del SDK, sin reintento con otro método.

**IP asignada** significa que existe IPv4 local, no que Internet esté disponible
ni que un portal cautivo haya sido autorizado. **OK** con IP desconecta;
**Esc/Fn+`** cancela primero y vuelve a la lista después. Tiempo límite de
asociación más DHCP: 20 segundos. Los fallos, pérdidas de enlace y errores de
cierre no se confunden con una IP asignada.

La sesión queda acotada al gestor: salir, bloquear (manual/automático), apagar,
entrar en recuperación o cancelar corta el enlace y borra la clave de la UI.
No se ofrece aún conectividad persistente para el resto de aplicaciones. Nunca
se conecta automáticamente o reintenta sin confirmación y, en redes personales,
una nueva entrada de la clave.

El proveedor ADV usa ESP-IDF 5.5.7 STA, `nvs_enable = 0`, `WIFI_STORAGE_RAM`,
un único `esp_wifi_connect()`, umbral de seguridad según modo y cero reintentos.
Antes de iniciar la pila se exige una reserva conservadora de heap interno de
96 KiB y un bloque máximo de 24 KiB; no son mediciones de consumo de la placa.
La clave de la aplicación y la copia de configuración en pila se borran
explícitamente. El SDK puede mantener credenciales en su RAM mientras dura la
sesión; no prometemos borrado forense del SDK. No se instala ningún cliente de
red, DNS activo, ping, SSH, telemetría ni prueba de Internet. No se inicia un
nuevo barrido activo desde la aplicación; la asociación solicitada por el
usuario puede generar tramas de búsqueda/autenticación del propio driver y
DHCP/ARP normales. La interfaz se retira y se desinicializa Wi-Fi al cerrar.
LwIP global puede quedar inicializado (el SDK no admite desinicialización);
sin STA no representa una conexión activa. Si el cierre devuelve error, se
muestra necesidad de reinicio y no se permiten nuevas asociaciones.

## Fases posteriores (no implementadas)

- **B:** reloj UTC confiable previo a asociación (la placa actualmente ofrece
  solo reloj monotónico), perfiles explícitos de CA y dominio servidor, validación
  de tiempo y nombre siempre habilitada; WPA2/WPA3 Enterprise PEAP/TTLS, identidad
  y usuario/clave efímeros, selección documentada de método e inner method. Sin
  omitir validación de certificados ni fallback inseguro.
- **C:** EAP-TLS con importación explícita de certificados CA/cliente y clave
  privada cifrada de almacenamiento autorizado. Búferes de tamaño acotado y
  limpieza de credenciales propias y estado EAP del SDK. No incorporar certificados
  secretos al repositorio, informes, logs o NVS. Validar rechazos TLS y margen
  real de heap/pila/partición. Suite-B 192 y EAP-FAST/PAC requieren configuración
  y validación específica; EAP-FAST puede requerir otro backend TLS del SDK.
- **D:** portal cautivo, posterior a DHCP e independiente de WPA/Enterprise.
  No abrir URL ni enviar credenciales automáticamente; una futura interfaz
  manual limitada necesita TLS verificable y consentimiento. Portales con JS,
  SSO, MFA o términos de uso arbitrarios pueden no ser viables en la pantalla.
  Distinguir acceso local, portal y acceso autorizado. Nada de probes a Internet
  sin autorización. WPS/DPP (aprovisionamiento) y WAPI quedan fuera de esta fase.
  No se habilita WEP/WPA-TKIP; no se promete 5/6 GHz en ESP32-S3.

Fuentes oficiales de la versión fijada: [Wi-Fi Security ESP32-S3 5.5.7](https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32s3/api-guides/wifi-security.html),
[Wi-Fi API](https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32s3/api-reference/network/esp_wifi.html),
[ESP-NETIF](https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32s3/api-reference/network/esp_netif.html),
[Kconfig del SDK](https://github.com/espressif/esp-idf/blob/v5.5.7/components/esp_wifi/Kconfig)
y [gestión de interfaces](https://github.com/espressif/esp-idf/blob/v5.5.7/components/esp_wifi/src/wifi_default.c).
Las APIs del SDK no implican que las modalidades pendientes estén implementadas
ni probadas en nuestra placa. No se agregan bibliotecas externas; revisar notices
SDK antes de distribuir firmware con componentes adicionales.

En Windows la función es siempre sintética: usa `demo-key`, nunca claves reales
ni adaptadores/perfiles del host; la IPv4 de ejemplo 192.0.2.42 pertenece a TEST-NET-1.
Pruebas automatizadas validan selección, máscara (sin acceso render al texto),
confirmación explícita Open/OWE, clase de seguridad, SSID manual, clave mínima,
borrado, cancelación, timeout, desconexión, fallo y pérdida del vínculo. Sigue
pendiente compilar firmware en CI ESP-IDF y la prueba física en ADV de cada modo,
incluidas autenticación fallida, AP desaparecido, ausencia de DHCP, salida,
bloqueo, presupuesto del binario y heap/pila de inicio y cierre. No se ha
encendido la radio de ninguna placa ni se ha flasheado desde esta entrega.

## Cierre seguro de radio

El worker de escaneo conserva la propiedad del controlador hasta confirmar,
en orden, la desactivacion del modo promiscuo, la retirada de su callback,
la parada y desinicializacion de Wi-Fi y la retirada del bucle de eventos
solo si lo creo el worker. La desconexion explicita confirma primero la
parada de la estacion, retira su handler, desacopla y libera su netif,
desinicializa Wi-Fi y retira su propio bucle. No se destruyen objetos
dependientes si una etapa anterior devuelve error.

Cada cierre permite una segunda pasada acotada; las etapas ya confirmadas
no se repiten. Si el SDK sigue devolviendo error, se conserva un estado de
fallo hasta un reinicio explicito: no hay nuevos trabajos Wi-Fi/BLE, no hay
resultado exitoso ni reposo quiescente. La interfaz indica "Reinicio Wi-Fi
requerido". Salir, cancelar, bloquear o volver a entrar no borra el fallo.
El worker deja de aceptar datos de balizas cuando se descarta la solicitud.
No hay reinicio automatico, escritura de claves ni intento incesante.
Si el driver no confirma que la radio esta sin inicializar al admitir una
operacion (o despues de un init fallido), se conserva el fallo sin asumir
propiedad de un recurso ajeno. Todo intento de start exige confirmar stop
aunque start devuelva error. El estado degrada la salud Wi-Fi incluso si
el cierre de fondo termina despues de salir o bloquear.

Prueba de host: el adaptador Wi-Fi real se enlaza con llamadas ESP-IDF
sinteticas para inyectar fallo transitorio y persistente por etapa y verificar
orden, dos intentos maximos, cancelacion, bloqueo de otra operacion,
cierre de conexion y el requisito de radio inactiva para reposo. Este
resultado no demuestra que la radio fisica se haya apagado ni el tiempo
real de cada llamada. El ensayo con tarjeta ADV y el consumo siguen pendientes.
