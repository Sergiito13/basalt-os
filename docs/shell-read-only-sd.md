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
[módulo FAT de ESP-IDF 5.4](https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32s3/api-reference/storage/fatfs.html).

## Prueba física pendiente

En una terminal con ESP-IDF 5.4 y sus herramientas configuradas:

```text
cd firmware/cardputer-adv
idf.py set-target esp32s3
idf.py build
idf.py -p COMx flash monitor
```

El objetivo de firmware es un diagnóstico por consola serie (montaje, `ls`,
`df` y desmontaje), no el launcher completo. Utiliza una tarjeta FAT32 de prueba.
Comprueba con y sin tarjeta, compara los tamaños con el ordenador y verifica que
no se crea ni modifica nada en la tarjeta. El simulador verifica además las
rutas, la paginación y los errores de lectura; no prueba pines ni extracción en
caliente. Para volver a montar tras quitar la tarjeta, reinicia el diagnóstico.
Solo se enumeran nombres ASCII de hasta 34 caracteres y rutas de hasta 48;
caracteres no ASCII en el contenido se muestran como `?`.
