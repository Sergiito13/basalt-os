# Cancelar tareas

En el teclado del Cardputer ADV, **Fn+`** equivale a **Esc**. La primera
pulsación cancela la tarea activa y conserva la pantalla; la siguiente
vuelve a la vista anterior.

- **Inspector Wi-Fi:** cancela el escaneo pendiente o pausa la medición de
  cobertura. Conserva los últimos resultados ya completados. Reinicia con
  **OK** en la vista correspondiente. El controlador puede tardar en
  liberar la radio tras un escaneo pasivo; el resultado antiguo se descarta
  y el siguiente escaneo espera a que el controlador esté listo.
- **Visor de archivos:** cancela la búsqueda desde `/` o `n` sin perder la
  página ni seguir leyendo la tarjeta. Abre otra búsqueda con `/`.
- **Terminal:** cancela la búsqueda por nombre o contenido (y el conteo
  en curso) sin salir ni perder un comando nuevo en el indicador.
  `grep` y `find` mantienen sus páginas bajo demanda; el visor y el conteo
  siguen avanzando en pasos limitados por ciclo.

El bloqueo rápido o por inactividad también cancela esas tareas; una vez
introducido el PIN, se recupera la pantalla, no la tarea antigua. No se
modifican la microSD, la conexión ni las credenciales.
