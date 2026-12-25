# Autocomprobación local (Cardputer ADV)

Desde Apps → Monitor (o comando `monitor`), avanza a **Diagnósticos del sistema** y pulsa Fn+1 (F1 en Windows). El asistente usa las observaciones que el Monitor ya recibe cada dos segundos; no abre archivos, monta medios por sí mismo, activa radios, escribe ajustes, hace pruebas destructivas ni diagnostica la salud de la batería.

- LCD transf.: resultado observado de las transferencias del controlador, no una inspección óptica.
- Teclado init.: inicialización del controlador, no prueba de todas las teclas.
- microSD: estado de metadatos de solo lectura (no implica que todos los sectores o archivos sean correctos). Sin tarjeta/montaje no listo no equivale a daño.
- Batería (mV): lectura que proporciona el driver cuando está disponible; no mide capacidad, autonomía ni salud.
- OK inicia cinco patrones de color. En cada cuadro, OK confirma visualmente el color, Fn+2 registra fallo y Fn+1 omite. No pueden declararse resultados positivos para colores omitidos.
- En la prueba de teclado, pulsa los cuatro controles de dirección (con Fn según la distribución ADV); OK solo confirma tras recibir los cuatro. Fn+2 registra un fallo y Fn+1 omite.
- ESC (Fn+`) cancela el asistente y vuelve al mismo Monitor; ESC nuevamente vuelve a la pantalla anterior. Bloquear o apagar cancela los resultados; no se guardan en memoria persistente. El modo de arranque seguro y los ajustes dañados conservan su propio diagnóstico de recuperación y no permiten iniciar el asistente.
- El simulador identifica expresamente las observaciones y resultados manuales como simulados. Las pruebas host no certifican el hardware ADV real. Si la pantalla o el teclado no arrancan, el asistente no puede ejecutarse: actúan los mecanismos de recuperación ya existentes.

Para validar físicamente: abrir el Monitor y comprobar las cuatro lecturas, comprobar los cinco rectángulos y detectar píxeles/líneas anómalos si se aprecian, pulsar las cuatro direcciones reales, verificar salida/lock. Repetir con microSD ausente si se desea, sin formatear ni escribir archivos. Queda pendiente hasta disponer de la placa.
