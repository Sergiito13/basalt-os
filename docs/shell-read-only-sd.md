# Basalt Shell: microSD de solo lectura

La raíz virtual sigue siendo `/`; la tarjeta se monta en `/sd`. El simulador
de Windows conserva sus archivos de prueba y usa capacidad ficticia para `df`.
El proveedor físico se conecta mediante `Card{provider}` a la misma Shell.

- `ls -l /sd`: nombre, bytes o indicador de directorio.
- `head /sd/LOG.TXT`: primera vista de hasta cinco filas de pantalla.
- `more /sd/LOG.TXT`: cinco filas por página; Enter avanza. Escribir otro
  comando cancela la paginación. Escape sale de la terminal como antes.
- `df` o `df /sd`: bytes totales y libres.
- `cat` sigue limitado a archivos pequeños; usar `more` para los grandes.
  La vista lee bloques de hasta 96 bytes, con un máximo de 512 bytes
  procesados por página, incluso si hay bytes sin representación visible.

El proveedor para el Cardputer ADV solo abre archivos para leer (`rb`), no
expone operaciones de escritura y no formatea una tarjeta si falla el montaje.
Se ha seguido el [mapa SPI oficial de M5Stack](https://docs.m5stack.com/en/arduino/m5cardputer/sdcard):
CS 12, MOSI 14, SCK 40, MISO 39. La integración usa el
[módulo FAT de ESP-IDF 5.5.4](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/api-reference/storage/fatfs.html).

## Prueba física pendiente

Consulta [Cardputer ADV](cardputer-adv.md) para compilar las dos configuraciones.
La interfaz interactiva monta la tarjeta al desbloquear y reintenta cada cinco
segundos. El diagnóstico opcional CONFIG_BASALT_SD_SMOKE=y informa únicamente
del resultado de la comprobación de metadatos. No imprime nombres ni contenido.

Queda pendiente comprobar la extracción y reinserción con una tarjeta de prueba
prescindible. El editor solo modifica su copia en RAM. Se mantienen los límites
de 34 caracteres ASCII por nombre y 48 por ruta.
