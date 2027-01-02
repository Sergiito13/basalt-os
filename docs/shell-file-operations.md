# Basalt Shell: operaciones de archivos (simulador)

El simulador de Windows usa una microSD en memoria. Los cambios permanecen al
salir de la terminal y se descartan al cerrar el simulador. No se toca el sistema
de archivos del PC. El diagnóstico ESP-IDF continúa siendo de solo lectura por defecto. Para la tarjeta física, solo mkdir y touch nuevos están permitidos tras permiso de acción de 30 s y confirmación de ruta absoluta (véase [microSD segura](sd-safe-write.md)); cp, mv, rm y rmdir no están habilitados.

```text
mkdir "/sd/Mis notas"
touch "/sd/Mis notas/vacio.txt"
cp /sd/readme.txt "/sd/Mis notas/copia.txt"
mv "/sd/Mis notas/copia.txt" "/sd/Mis notas/manual.txt"
rm "/sd/Mis notas/manual.txt"
```

Tras `rm`, la terminal muestra la ruta completa y espera que se escriba `si`
y se pulse Enter. Escape cancela sin cerrar la terminal. Enter sin respuesta
no borra nada. No hay opciones recursivas ni se eliminan directorios.

`touch` crea un archivo vacío; no cambia fechas de uno existente.
`cp` y `mv` operan solo sobre archivos y piden un nombre de destino completo.
Se rechazan colisiones (incluidas las diferencias de mayúsculas), rutas fuera de
`/sd`, nombres no admitidos y destinos sin directorio padre. No se crean archivos
vacíos como restos de copias fallidas. El simulador tiene 24 entradas, hasta
512 bytes por archivo y una cuota de 8 KiB para poder probar el espacio agotado
sin usar una tarjeta real.
