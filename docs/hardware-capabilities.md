# Gestor de capacidades del hardware

## Contrato y alcance
El núcleo posee un catálogo de siete estados en SystemControls, sin heap ni
E/S propia. Se distingue **Observado**, **Simulado**, **Pendiente**,
**Fallo observado**, **No disponible**, **Sin medición** y
**Sin controlador**. No garantiza compatibilidad física. No prueba radios,
no escanea redes y no realiza lecturas adicionales. Bluetooth no tiene controlador de aplicación conectado; no se afirma ausencia física.
Audio se registra como pendiente con el proveedor de prueba; sólo el simulador
indica Simulado tras una prueba explícita. Los comandos de placa no demuestran
sonido físico, que queda pendiente; un fallo marca Fallo observado. Véase
[prueba de audio ADV](adv-audio-driver.md).
Wi-Fi pasa de sin controlador a pendiente al registrar su proveedor ya
existente; solo una observación explícita de ese proveedor cambia el estado.

Se reutilizan BootDiagnostics, MediaDiagnostic, ResourceMonitor y
DegradedMode. Una muestra desconocida no borra evidencia previa. Una retirada
microSD invalida inmediatamente la admisión de nuevos documentos; la conexión
vuelve a pendiente, y el diagnóstico real recupera el estado. El límite de
RAM crítico de DegradedMode sigue vigente. El mismo guardián se usa en menú,
terminal y estacionamiento de sesiones; no se termina ninguna aplicación
offline ni se pierde un borrador. El proveedor de tarjeta sigue siendo la
autoridad de lectura/escritura y el gestor no activa ningún periférico.

## Uso
Desde Terminal: monitor, tres veces abajo, Fn+2 (F2 en el host).
ESC vuelve a diagnósticos; Fn+1 sigue siendo la autocomprobación. El
registro de eventos y el almacenamiento mantienen sus páginas. La vista
es solo de lectura, se cierra al bloquear o apagar, y no evita el PIN.

## Presupuesto y validación
El catálogo ocupa 7 bytes. La proyección UI toma prestada la vista del
propietario en lugar de duplicar el catálogo. Windows x64:
ResourceMonitor 480 bytes (límite 480), LockFlow 12120 (límite 12288),
UiState 320 (antes 312). No se relaja ningún presupuesto.
Usa la cadencia existente del Monitor, 2 s, y las notificaciones
existentes. No cambia particiones, NVS, archivos, firmware de otros
perfiles ni proveedores. Se prueba el renderizador RGB565 y la
transición simulada al retirar/reconectar la tarjeta.
137/137 pruebas Debug y Release, incluida la prueba de capacidades,
bloqueo, guardado no realizado y disponibilidad/no disponibilidad.
La medición física de pantalla, teclado, batería, microSD y radio queda
pendiente en Cardputer ADV; la CI debe compilar el firmware antes del merge.