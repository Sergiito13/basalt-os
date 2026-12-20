# Ajustes de BasaltOS

Abre **Ajustes** desde el menú principal. En Cardputer ADV mantén **Fn**
para usar las flechas impresas; en el simulador usa las flechas sin Fn.
**Enter** abre Información o restaura el aspecto. **Fn+2** (F2 en el
simulador) guarda. **Fn+`** (Esc en el simulador) vuelve al menú y descarta
solo los cambios hechos desde el último guardado o desde la entrada.

- **Brillo:** pasos de 10 puntos, limitado a 10–100 %. Comparte el valor
  con el comando `brightness` y se aplica al momento.
- **Color de acento:** Basalto (naranja), Hielo (azul claro), Hacker
  (verde neón) y Voltio (amarillo intenso). Se aplica a la interfaz
  común, incluidos los botones de Bloqueo, la Terminal, Archivos, Editor,
  visor, Caldera y Red. No recolorea iconos, fondo artístico ni errores.
  Al volver a Basalto se respeta el color del prompt si se personalizó
  expresamente desde la terminal.
- **Información:** versión del firmware, plataforma y microSD. «Sin montar»
  no distingue ausencia de fallo de montaje. El simulador lo indica como tal.
- **Restaurar aspecto:** vuelve a brillo 100 % y acento Basalto. No borra
  credenciales, archivos, preferencias de terminal ni datos de la microSD.

El brillo y el acento se previsualizan al instante. Guardar graba los dos
como un solo registro de ajustes; no modifica la clave, la configuración
propia de la terminal ni la microSD. En el ADV usa la memoria interna NVS
(`basalt_settings`); en el simulador de Windows usa
`preview-settings.bin`, separado del archivo de credenciales. Al arrancar,
si el registro no existe o no es válido, se usa Basalto al 100 %. Si falla
el guardado se muestra «No se pudo guardar» y Volver recupera el estado
anterior. Pantalla, brillo y persistencia real del ADV están pendientes de
validación física.

## Añadir un tema

El renderer toma los colores de `UiTheme`, con roles para texto, fondo,
paneles, selección, avisos y los cuatro acentos. Basalto oscuro es el
perfil por defecto. Un tema claro se puede definir como otro perfil y
seleccionarlo en el estado compartido sin reescribir pantallas. Los
fondos artísticos y el estado apagado no se recolorean. La prueba de
render aplica una segunda paleta a la misma interfaz; no se ofrece aún
como opción de Ajustes.
