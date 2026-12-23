# Diagnosticos de arranque y uso

El firmware interactivo muestra nueve lineas progresivas despues de inicializar
el LCD y antes de la pantalla de acceso normal. Los resultados se obtienen de
operaciones reales, sin mensajes del kernel Linux inventados:

- RAM: heap interno de 8 bits, bloque contiguo mayor, minimo historico y margen
  de pila de la tarea de interfaz. Los umbrales coinciden con Monitor.
- Flash: metadatos de la particion de aplicacion en ejecucion e imagen medida
  por ESP-IDF; reserva en KiB, umbral de 32 KiB. No es el espacio total del
  chip, una comprobacion de firma, ni una prueba destructiva.
- Ajustes: utiliza el resultado de la carga existente. Version actual con
  CRC32 valido, legado sin CRC, valores por defecto, formato invalido o
  error de lectura son distintos. No se escribe ni migra durante el arranque.
- Pantalla: init y transferencia confirmada son estados distintos. Teclado:
  solo OK tras inicializar y comprobar registros del controlador. Se conserva
  la recuperacion acotada existente; no se lee ni guarda contenido de teclas.
- microSD: no se monta antes de desbloquear. Despues, distingue montaje no
  disponible, metadatos pendientes, espacio coherente y fallo de lectura.
  Reutiliza el sondeo existente de 5 s; no escribe ni formatea.
- NVS y acceso: se observa el resultado de inicializacion, no se revela
  contenido de credenciales. El PIN y la recuperacion siguen intactos.

La comprobacion de memoria y flash es una instantanea del arranque; LCD,
teclado y microSD muestran el ultimo estado observado en la sesion actual.
Despues del acceso, abrir **Monitor del sistema** (o `monitor`) y usar las
flechas hasta la pagina 4/4. Los valores numericos de RAM/pila en las primeras
tres paginas siguen siendo muestras vivas. El informe de arranque se copia
como resumen acotado y no provoca sondeos adicionales ni escrituras.

El simulador Studio ejecuta la misma interfaz y flujo: identifica las
capacidades simuladas, no inventa la memoria ni la flash del ESP32. Sus
resultados no prueban el hardware. Bateria y red siguen en Monitor e Inspector
Wi-Fi; una prueba de sonido requiere soporte de audio y hardware real.
La validacion fisica ADV y el tiempo de arranque medido siguen pendientes.
