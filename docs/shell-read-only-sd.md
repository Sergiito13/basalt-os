# Basalt Shell: microSD de solo lectura por defecto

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

El proveedor para el Cardputer ADV abre los archivos para leer por defecto y no formatea una tarjeta si falla el montaje. Existe una [escritura controlada de una sola operación](sd-safe-write.md), sin habilitar la sustitución, el borrado ni el formateo.
Se ha seguido el [mapa SPI oficial de M5Stack](https://docs.m5stack.com/en/arduino/m5cardputer/sdcard):
CS 12, MOSI 14, SCK 40, MISO 39. La integración usa el
[módulo FAT de ESP-IDF 5.5.7](https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32s3/api-reference/storage/fatfs.html).

## Prueba física pendiente

Consulta [Cardputer ADV](cardputer-adv.md) para compilar las dos configuraciones.
La interfaz interactiva monta la tarjeta al desbloquear y reintenta cada cinco
segundos. El diagnóstico opcional CONFIG_BASALT_SD_SMOKE=y informa únicamente
del resultado de la comprobación de metadatos. No imprime nombres ni contenido.

Queda pendiente comprobar la extracción y reinserción con una tarjeta de prueba
prescindible. El editor modifica su copia en RAM por defecto; un permiso explícito permite publicar una copia numerada nueva (véase la [fase controlada](sd-safe-write.md)). Se mantienen los límites
de 34 caracteres ASCII por nombre y 48 por ruta.

### Extracción y reinserción

En el Cardputer ADV, la sesión desbloqueada comprueba la presencia cada cinco
segundos. Un fallo de E/S del lector fuerza la recuperación al terminar el
lote de teclado o lectura actual. Se desmonta y se vuelve a intentar montar
sin reiniciar ni formatear. El acceso vuelve a solo lectura, con cualquier autorización revocada.
El terminal vuelve a `/` y avisa; el explorador se restablece y el visor vuelve
al terminal sin conservar el contenido ni la búsqueda. Hay que volver a abrir el archivo, aunque la nueva
tarjeta tenga otro con el mismo nombre y tamaño. El editor conserva su copia
y sus cambios en RAM, pero no permite guardar esa copia tras el cambio de
tarjeta. El bloqueo normal sigue borrando los datos de sesión.

En el simulador de Windows, **Ctrl+F8** alterna la presencia de la microSD de
demostración después de desbloquear. No toca una tarjeta real ni archivos
del equipo. En la placa, la extracción y reinserción físicas requieren
validación con una tarjeta de prueba.
