# Control de Basalt OS desde la terminal

- `status`: muestra la batería, RAM, espacio de la microSD y brillo. En Windows
  la batería y la RAM son valores de ejemplo marcados **SIMULADOR**. El espacio
  cambia con las operaciones de la microSD simulada.
- `brightness` consulta el nivel; `brightness 40` ajusta la imagen del
  simulador. Acepta enteros de 10 a 100 y conserva el nivel al pasar por el
  menú o el bloqueo, durante la sesión. No altera el brillo de Windows ni
  controla todavía la retroiluminación del Cardputer.
- `open archivos` abre el mismo explorador que **Archivos** en el menú.
  Flechas para navegar, Enter para abrir carpetas o ver una vista previa de texto,
  Retroceso para subir o cerrar la vista previa y Esc para volver.
- `lock` vuelve a la pantalla de contraseña y limpia el estado de la terminal.
- `poweroff` pregunta antes de cerrar el simulador. Escribe `si` y pulsa Enter;
  Escape cancela. Enter por sí solo no confirma.

La fase no modifica credenciales, no toca archivos del PC y no habilita
escrituras en una microSD física. La telemetría y la retroiluminación reales
quedan pendientes de conectar a la plataforma del Cardputer.
