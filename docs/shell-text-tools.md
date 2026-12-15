# Cola de logs, editor y carpetas vacías

Comandos disponibles en Basalt Shell:

```text
tail /sd/largo.txt
head -n 10 /sd/largo.txt
tail -n 10 /sd/largo.txt
grep -in error /sd/largo.txt
wc -l /sd/largo.txt
hex /sd/readme.txt
ifconfig
ifconfig -a
ifconfig if12
ping -c 4 -W 1 127.0.0.1
touch /sd/borrador.txt
edit /sd/borrador.txt
mkdir /sd/prueba
rmdir /sd/prueba
```

- **hex** muestra el offset, los bytes en hexadecimal y una vista ASCII.
  Lee como máximo 20 bytes por página, incluso en archivos grandes o binarios.
  **Enter** avanza y **Esc** vuelve al prompt sin cerrar la terminal. **Esc**
  también cancela la lectura de `more`. Ninguno modifica archivos.
- **Opciones de texto:** `head -n N` y `tail -n N` admiten de 0 a 24 líneas lógicas. Enter muestra la siguiente página y Esc cancela. Las líneas largas se recortan en pantalla. El modo explícito de `tail` conserva el límite de búsqueda de 4 KiB y avisa si no pudo abarcar toda la cola solicitada.
- **grep** sigue mostrando números de línea. `-i` ignora mayúsculas ASCII, `-n` admite explícitamente el comportamiento existente y `--` permite buscar patrones que empiezan por guion.
- **wc -l** cuenta caracteres LF, incluyendo los finales CRLF, sin contar como salto una última línea sin LF. Lee en bloques; en el simulador progresa sin pulsar Enter y Esc cancela el recuento.
- **tail** sin opciones muestra las últimas seis filas. Lee hacia atrás desde el final, en
  bloques de hasta 96 bytes y con un límite de 4 KiB inspeccionados. Las líneas
  largas conservan su final y muestran una elipsis cuando se recortan.
- **edit** abre archivos ASCII existentes de hasta 512 bytes. Se puede crear uno
  vacío con `touch`. Tiene flechas, Retroceso y Enter. **F2 guarda**; si hay
  cambios, **Esc dos veces los descarta**. Conserva LF o CRLF homogéneo y rechaza
  archivos binarios, demasiado grandes o con saltos mezclados. Si falla el
  guardado conserva la versión previa en la tarjeta y el borrador en pantalla.
- **rmdir** solo borra carpetas vacías bajo `/sd`. No toca la raíz de la tarjeta ni
  la carpeta de trabajo. Muestra el destino y pide escribir `si` y pulsar Enter.
  Vuelve a verificar que la carpeta esté vacía al confirmar.

- `ifconfig` consulta la IPv4 y la máscara del adaptador preferido por Windows sin
  enviar tráfico. `ifconfig -a` pagina las interfaces, incluidas las desconectadas.
  Usa el identificador que muestra la lista, por ejemplo `ifconfig if12`, para
  consultar estado, IPv4 y máscara. Solo se muestra una IPv4 por interfaz.
- `ping [-c N] [-W s] IPv4` prueba una sola dirección. Por defecto emite un eco
  y espera 750 ms. `-c` admite 1–10 ecos y `-W`, 1–3 segundos de espera por eco.
  Muestra la última respuesta y el resumen de envíos, respuestas y pérdidas
  (porcentaje entero). Esc impide enviar más ecos y vuelve al prompt; el eco ya
  emitido puede terminar en segundo plano. No se envían ecos simultáneos.

Ambos indican que usan la red del PC. No admiten DNS, IPv6 ni cambios de
configuración. El firmware sin proveedor Wi-Fi muestra «Red no disponible».
Para probar sin salir del PC, usa `127.0.0.1`.

Las escrituras están habilitadas únicamente en la tarjeta en memoria del
simulador de Windows. No se toca el almacenamiento del PC y la microSD física
sigue de solo lectura.
