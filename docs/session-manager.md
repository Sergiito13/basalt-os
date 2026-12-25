# Gestor de sesiones (MVP)

El gestor mantiene dos contextos locales: **Trabajo** (Terminal y su
documento/subvista actual) y **Aplicaciones** (el catálogo Apps o una
herramienta local). Solo uno recibe entrada y sondeos en cada instante.
No hay procesos, multitarea, copias de buffers ni persistencia nueva.

## Uso

- Desde el menú principal o una vista compatible, **Fn+8** en Cardputer
  ADV / **F8** en la previsualización Windows abre Sesiones.
  Ctrl+F8 conserva el hotplug sintético del simulador.
- Flechas para seleccionar, Enter/OK para abrir el otro contexto.
  ESC o repetir Fn+8/F8 regresa al contexto de origen sin cerrarlo.
- El contexto de Trabajo conserva el Terminal (ruta, entrada y salida),
  archivos, visor o editor, incluida una edición pendiente. El de Apps
  conserva su selección y, si está abierto, la calculadora, conversor,
  subredes o cronómetro **pausado**.
- Cada tarjeta indica Nuevo/Reanudar; el editor con cambios indica
  «borrador». No se enseñan rutas, comandos, resultados ni contenido.
- Volver al contexto desde el menú principal también reanuda el existente
  para no reemplazar por error un borrador. ESC dentro de la vista mantiene
  su significado anterior (incluida confirmación para descartar edición).
  No se pueden abrir varios editores o varias calculadoras simultáneos.

## Límites deliberados

Se rechaza aparcar tareas en curso, SSH, búsquedas, páginas pendientes,
confirmaciones, diálogos de editor, Ajustes, Monitor, Red/Wi-Fi y cronómetro
en marcha. Termina/cancela la tarea o pausa el cronómetro antes de alternar.
El modo seguro y la pantalla de bloqueo no permiten abrir el gestor.
En una vista compatible se muestra un aviso breve al intentar alternar
con una tarea no aparcable.

El marcador del gestor ocupa cuatro bytes (`static_assert`); referencia
los modelos que ya pertenecen a LockFlow. No aumenta capacidad de editor,
historial, visor ni número de aplicaciones; no guarda secretos adicionales,
abre handles ni escribe ajustes, microSD o historial por alternar.
Un contexto aparcado no recibe sondeos. El bloqueo requiere siempre
autenticación; al desbloquear no se ejecuta una app aparcada detrás del
otro contexto. El apagado cierra y limpia ambos.

Si cambia el medio, el listado y el visor aparcados se invalidan sin
reconsultar la tarjeta; un editor conserva su borrador en RAM y se
desacopla de la ruta anterior para impedir guardar en una tarjeta
de reemplazo. La RAM crítica invalida las vistas de lectura aparcadas;
no descarta la edición ya residente. Los límites de degradación de
nuevas aperturas y los controles de propietario no se modifican.

## Evidencia

`core.session_manager` prueba 1.000 alternancias editor/calculadora
con cero accesos al medio, escrituras de ajustes y SD durante la
alternancia; bloqueo automático y manual con PIN erróneo/correcto,
borrador intacto tras sustitución de SD, invalidación de visor en RAM
crítica y cronómetro en marcha/pausado. Se comprueban los atajos de ambos
adaptadores, la proyección y los límites del render 240x135.
Comparación de tamaños host LLVM-MinGW (misma configuración y cabeceras base de #54): LockFlow 12064 -> 12072 bytes y UiState 264 -> 272 bytes, +8 bytes cada uno por alineación/campos de control. No representa un ensayo físico ni mide RAM/flash del ESP32-S3.
Los tres perfiles de firmware y el margen real continúan sujetos a
las guardas CI existentes; no hay cambio de particiones ni flasheo.
