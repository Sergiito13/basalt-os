# Recuperación de arranque seguro

BasaltOS conserva un marcador de progreso de 8 bytes en memoria RTC
(`RTC_NOINIT_ATTR`, ESP-IDF). No guarda contadores de arranque en NVS.
El marcador consiste en dos palabras complementarias; un valor incorrecto
o incompleto no se considera prueba de un arranque fallido.

En el dispositivo se entra automáticamente en modo seguro únicamente
cuando el reset informado por ESP-IDF fue una excepción o watchdog y el
marcador anterior sigue indicando arranque en curso. Un reset por software,
apagado, arranque en frío, brownout o causa desconocida no activa esta
detección. El marcador se limpia tras 30 segundos de sesión, contados desde
la primera pintura correcta, con las consultas de teclado y LCD sin fallo
y el acceso local no bloqueado por un error de almacenamiento.

Si la memoria RTC no se conserva, no se puede detectar el intento previo.
No es un contador persistente, diagnóstico eléctrico ni mecanismo de
reparación de hardware. No detecta fallos anteriores a la ejecución del
runtime. El nuevo [watchdog de progreso de aplicación](application-watchdog.md)
conserva además la última fase de E/S y puede activar modo seguro después
de una sesión estable, únicamente con causa TASK_WDT y marcador válido. La pantalla y teclado siguen usando el reintento acotado existente;
no se fuerza un reinicio ni se elimina NVS.

## Qué hace el modo seguro

- Antes de autenticar: aplica temporalmente preferencias de brillo, acento,
  timeout, repetición de teclas, inicio de terminal y destino de desbloqueo.
  Mantiene políticas de bloqueo automático y rápido, favoritos e historial.
  La protección por PIN sigue activa. Si no está disponible el almacén de
  propietario, sigue bloqueado.
- Después de autenticar con la clave local: muestra Recuperación y el
  diagnóstico, registra la interrupción en el diario volátil y muestra una
  indicación de modo seguro.
- `OK`: Monitor de diagnóstico. `ESC` (atajo Fn de Escape en la placa): continuar
  temporalmente con los ajustes seguros. En Ajustes > Sistema,
  `F1` / `Fn+1` permite volver a Recuperación.
- `F1` / `Fn+1` en la pantalla de recuperación: vuelve a los valores
  originales ya leídos y validados, sin reescribirlos. Si no había registro,
  vuelve a los valores normales de fábrica en RAM. También se vuelven a
  aplicar las preferencias originales en un reinicio normal.
- El guardado de preferencias y favoritos está suspendido durante el modo
  seguro: la configuración temporal nunca sustituye al registro persistente.
  La recuperación por un registro de ajustes inválido o ilegible mantiene
  su mecanismo anterior, incluyendo el restablecimiento duradero explícito
  bajo confirmación; no es una recuperación automática del último registro.

No se escribe automáticamente en NVS, historial o microSD, ni se borra
ningún registro; la recuperación tampoco modifica el PIN ni relaja la
autenticación. Las operaciones que el propietario realice explícitamente
después de autenticarse siguen sujetas a las reglas normales de BasaltOS.

## Comprobaciones

`core.safe_boot` ejecuta 1.000 ciclos deterministas de marcador: reset
no cualificado, reset inesperado antes y después de sesión estable,
corrupción del complemento; comprueba el umbral exacto de 30 segundos y
acceso bloqueado. Reconstruye LockFlow sobre el mismo registro persistente,
comprueba que el PIN erróneo no desbloquea, que la configuración original
y el historial sobreviven sin escrituras, y verifica la navegación y
restauración. Las pruebas de proyección y render comprueban el pie de
Recuperación en teclado físico y simulador.

En el simulador las causas de reset físico no se presentan como medidas:
las pruebas inyectan explícitamente la condición. La retención efectiva de
RTC con las distintas causas de reset y el margen real del firmware ESP-IDF
deben validarse en la placa y en CI antes de publicar o flashear.
