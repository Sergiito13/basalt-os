# Arranque y recuperación de periféricos - fase 4

El perfil interactivo del Cardputer ADV trata las pérdidas o fallos de
inicialización del teclado y LCD como fallos de sesión, no como órdenes de
reiniciar el ESP32-S3. Después de cerrar la sesión, el controlador vuelve a
intentar inicializar con esperas de 3, 6, 12, 24, 48 y 60 segundos como
máximo. Un intento breve no reinicia el contador; solo una sesión con
al menos 30 s tras el primer dibujo correcto vuelve al intervalo inicial.
Se registra la causa y si quedan recursos pendientes, sin PIN ni datos
de usuario. No hay un contador persistente ni reinicio automático.

Al perder el teclado o fallar una transferencia LCD, la sesión termina,
se invalidan las entradas pendientes, el LCD se apaga durante la
liberación y la siguiente sesión requiere la autenticación normal.
El estado del propietario y el plazo de reintento de la clave se
conservan. Los borradores que existían solo en RAM **pueden perderse**
si un fallo obliga a cerrar la sesión; no se escriben de forma
automática. No se toca el PIN, los ajustes guardados ni el historial.

El teclado (I2C) y la microSD (SPI2) conservan por separado la propiedad
del bus y del dispositivo hasta que su liberación termine correctamente.
Si falla el cierre del hijo, no se libera su bus; si falla el bus, no se
vuelve a cerrar el hijo. No se solicita un segundo bus mientras haya
recursos pendientes. La microSD deja de estar disponible lógicamente
en cuanto se solicita su desmontaje, aunque el controlador devuelva error;
el siguiente intento de montaje vuelve a intentar limpiar los recursos
antes de montarla de nuevo. El sondeo se desactiva mientras está bloqueado
y utiliza su intervalo de 5 s al intentar recuperarse desbloqueado.
La tarjeta sigue siendo de solo lectura y nunca se formatea.

El LCD conserva las referencias cuando su liberación falla y no reutiliza
el buffer DMA hasta cerrar el IO. Si NVS no se inicializa, el propietario
permanece bloqueado y se registra el error: no se borra NVS ni se permite
alta o acceso alternativos.

La prueba `device.peripheral_recovery` usa las mismas clases de propiedad
y espera que el firmware, junto con MediaPoll: inicialización parcial,
fallo de liberación de hijo y padre, reintento sin doble liberación,
desmontaje lógico aun con fallo, ausencia de sondeo bloqueado,
reconexión acotada y 1.000 fallos consecutivos sin desbordamiento.
Los tests de host existentes de teclado/FIFO, envío de frames y
autenticación siguen siendo obligatorios.

**Pendiente:** comprobar I2C, SPI, DMA, NVS y arranque con fallos físicos
reales en la Cardputer ADV, incluyendo alimentación y revisiones. Estos
tests son de lógica/recursos simulados, no demuestran recuperación
eléctrica ni sustituyen la validación en el dispositivo.
