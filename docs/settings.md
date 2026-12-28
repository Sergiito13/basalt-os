# Ajustes de BasaltOS

Abre **Ajustes** desde el menú principal. En Cardputer ADV mantén **Fn**
para usar las flechas impresas; en el simulador usa las flechas sin Fn.
**Enter** abre Sistema o restaura el aspecto. **Fn+2** (F2 en el
simulador) guarda. **Fn+`** (Esc en el simulador) vuelve al menú y descarta
solo los cambios hechos desde el último guardado o desde la entrada.

- **Brillo:** pasos de 10 puntos, limitado a 10–100 %. Comparte el valor
  con el comando `brightness` y se aplica al momento.
- **Color de acento:** Basalto (naranja), Hielo (azul claro), Hacker
  (verde neón) y Voltio (amarillo intenso). Se aplica a la interfaz
  común, incluidos los botones de Bloqueo, la Terminal, Archivos, Editor,
  visor, Monitor y Red. No recolorea iconos, fondo artístico ni errores.
  Al volver a Basalto se respeta el color del prompt si se personalizó
  expresamente desde la terminal.
- **Sistema:** versión del firmware, plataforma y microSD. «Sin montar»
  no distingue ausencia de fallo de montaje. El simulador lo indica como tal.
- **Restaurar aspecto:** previsualiza brillo 100 % y acento Basalto
  hasta Guardar. No cambia otros ajustes ni borra
  credenciales, archivos, preferencias de terminal ni datos de la microSD.

El brillo y el acento se previsualizan al instante. Guardar graba las preferencias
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

## Apagado de pantalla por inactividad

- **Apagar pantalla:** Nunca (valor inicial), 30 s, 1 min o 5 min.
- **Atenuar antes:** reduce el brillo a un máximo del 20 % durante los
  últimos cinco segundos, sin subir un brillo configurado por debajo del 20 %.
- Apagar la pantalla no suspende ni bloquea el equipo. El teclado sigue activo;
  la primera pulsación despierta la pantalla sin escribir ni ejecutar nada.
  En el Cardputer se descarta la combinación completa hasta soltar las teclas.
  Si el bloqueo rápido está habilitado, su atajo bloquea también con la
  pantalla apagada y la mantiene apagada.
- **Fn+2 Guardar** (F2 en Windows) conserva los dos valores. Salir sin guardar
  restaura lo anterior. Los registros v1 mantienen el brillo y el color tras
  actualizar, con apagado automático desactivado.
- Prueba física pendiente: comprobar el brillo al atenuar, que se apaga la
  retroiluminación y que Fn+2/OK solo despiertan desde pantalla apagada.

## Teclado

- **Repetir flechas**: Normal (400 ms de espera y después 100 ms entre
  repeticiones), Rápida (260 ms y después 55 ms) o Desactivada. Un toque
  siempre mueve una posición. OK y Guardar no forman parte de la repetición.
- **Prueba de teclas**: muestra la última acción o carácter recibido y un
  contador, sin guardarlos. Sal con Esc (Fn+` en la placa). No ejecuta
  los atajos ni alimenta la consola o el campo de clave.
- La preferencia se guarda con Fn+2 (F2 en Windows) desde Ajustes, nunca
  desde la pantalla de prueba. Los registros v1 y v2 conservan sus ajustes y
  usan repetición Normal al actualizar.

## Al desbloquear

En **Ajustes → Al desbloquear**, elige **Menú principal** (por defecto),
**Terminal** o **Apps** con izquierda/derecha. Guarda con Fn+2 (F2 en Windows);
salir sin guardar conserva la opción anterior. Seguirás introduciendo el PIN.
Si vuelves de un bloqueo rápido o automático por inactividad, retomas la pantalla
anterior para no perder lo que estabas haciendo.

La entrada directa a Terminal respeta **Carpeta inicial**. En Terminal o Apps,
pulsa Volver para acceder al menú principal y a Ajustes.

## Terminal

- **Carpeta inicial**: Inicio (`/`), microSD (`/sd`) o Última. Si la ruta no
  existe, se abre Inicio. La ruta de Última vive solo en RAM y se olvida al
  bloquear, apagar o reiniciar.
- **Guardar historial** está desactivado por defecto. Si se activa y guarda,
  se conservan hasta 16 identificadores de comandos de una lista cerrada
  (p. ej. `pwd`, `ls`, `status`), sin rutas, argumentos ni texto libre.
  Los registros usan memoria local separada del archivo de ajustes y la clave.
- **Letra**: Compacta (por defecto) o Grande. Grande hace más altas las
  letras del terminal y el visor sin quitar columnas, agrandar los botones
  ni cambiar el dibujo del Teide. El visor pasa de nueve a seis líneas por
  página; las flechas, la búsqueda y el desplazamiento horizontal siguen
  disponibles. Usa Fn+2 (F2 en Windows) para conservar el cambio al reiniciar.
  Las preferencias anteriores mantienen el tamaño Compacta.
- **Borrar guardado** requiere OK dos veces y se aplica en ese momento; no
  depende de Guardar. Salir cancela la confirmación. Desactivar la opción deja
  de cargar y guardar al abrir la siguiente terminal; para borrar lo anterior,
  se usa la acción explícita.
- Los registros de preferencias v1 a v3 conservan sus valores y abren Inicio
  con historial persistente desactivado al actualizar.

## Seguridad

- **Bloqueo automático:** Nunca (inicial), 1, 5 o 15 min desde la última
  pulsación. Funciona incluso con la pantalla apagada. Pide la clave y restaura
  el trabajo que seguía abierto en RAM; cancela SSH y descarta borradores de
  Ajustes y del cambio de clave. No modifica la configuración de pantalla.
- **Bloqueo rápido:** desactivado por defecto. Actívalo y guarda con Fn+2
  (F2 en Windows). **Fn+9** en Cardputer ADV (**F9** en Windows) bloquea
  desde el menú, Terminal, Editor y Apps; tras la misma clave retomas
  el trabajo local sin guardar. Igual que el bloqueo automático, cierra
  SSH y descarta borradores de Ajustes y del cambio de clave. En Prueba
  de teclas, el atajo se muestra sin bloquear.
- **Cambiar clave:** introduce la actual, escribe la nueva y repítela.
  Las tres entradas se muestran enmascaradas. La clave actual se verifica
  justo antes de guardar con el mecanismo local existente; un error no
  cambia las preferencias ni desactiva el bloqueo. En Windows, F2 desde el
  menú principal abre Seguridad en vez de iniciar un cambio directo.

## Sistema

Desde **Ajustes → Sistema → OK Diagnóstico** se abre el Monitor del sistema. Sus dos
páginas muestran memoria disponible, versión, actividad, estado y espacio
de la microSD, y las lecturas de batería que estén disponibles. No se
estima el porcentaje si el dispositivo solo informa del voltaje. En Windows
la RAM es del equipo anfitrión y la microSD es simulada. Volver regresa a
Sistema sin cambiar el borrador de Ajustes.

**Ajustes → Sistema → Fn+2 Restablecer** (F2 en el simulador) pide confirmación.
Pulsa **OK** para guardar y aplicar los valores de fábrica de Ajustes, o
**Volver** para cancelar y conservar el borrador. Si falla el guardado,
no se aplican los valores de fábrica. No modifica el PIN ni toca la microSD.
El historial ya guardado se conserva; **Guardar historial** vuelve a
desactivarse y puedes volver a activarlo para recuperar las entradas.

## Orden de Apps

En **Ajustes → Orden de Apps**, usa izquierda/derecha para elegir **Original**
(orden del sistema), **A–Z** o **Favoritas** (favoritas primero y, en cada grupo,
por nombre). Guarda con **Fn+2** (F2 en el simulador); salir sin guardar no
cambia el orden.

En **Apps**, selecciona una tarjeta y pulsa **Fn+2** (**F2**) para marcarla
con un asterisco. Pulsa de nuevo para quitarla. Este cambio se guarda al
momento, también en orden Original o A–Z. Si el guardado falla, el asterisco
y el orden no cambian. Si la tarjeta se mueve, el foco sigue en esa app.
La vista sigue mostrando todas las apps integradas. Restablecer los ajustes
vuelve a Original y quita las marcas, sin eliminar aplicaciones.

## Recuperación

Si el registro de ajustes es ilegible o inválido, BasaltOS usa los valores
de fábrica en RAM y muestra **Recuperación** después de verificar el PIN.
Un primer arranque sin registro no es un fallo y abre el menú normal.
Además, Recuperación aparece si Cronómetro no tiene reloj del sistema o
si falla el primer escaneo del Inspector Wi-Fi; un escaneo sin redes
sigue siendo válido. Este modo no captura fallos fatales del firmware.

**OK Diagnóstico** abre el Monitor. **Volver** regresa al menú o a la app
anterior y no cambia el disco. **Fn+2 Restablecer** (F2 en el simulador)
pide **OK** otra vez antes de guardar valores de fábrica en el registro
separado de Ajustes. Si falla la escritura, no aplica los cambios. Nunca
borra el PIN, el historial guardado ni la microSD.

En el simulador Windows, si existe una copia anterior válida se usa en RAM en
lugar de los valores de fábrica. Tras verificar el PIN, F2 Restaurar y OK
guardan explícitamente la copia. Cancelar no altera los archivos. Esta opción
no está habilitada en la placa. Véase [copia anterior](last-good-settings.md).
