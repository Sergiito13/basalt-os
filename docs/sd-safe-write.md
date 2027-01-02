# microSD: escritura segura (fase controlada ADV)

La tarjeta física conserva **solo lectura por defecto**. La autorización es
volátil, para una acción concreta durante un máximo de 30 segundos del reloj
monotónico, vinculada a la generación de montaje observada; no se guarda en
NVS ni se rearma al despertar, desbloquear, recuperar o montar otro medio.
No es un modo de escritura general. El simulador ordinario mantiene su volumen
aislado en RAM y no cambia su semántica. El nuevo flujo ADV se prueba con un
proveedor de laboratorio RAM controlado, sin abrir rutas del sistema anfitrión.

## Uso en una sesión normal desbloqueada

1. Abrir Monitor (desde Apps o el comando monitor), pasar a la segunda página y
   pulsar Fn+2 (F2 en un teclado de escritorio) para Almacenamiento microSD.
2. Con la tarjeta montada y sin espacios de trabajo aparcados, elegir con
   las flechas la acción: carpeta, archivo vacío, nota o informe. Fn+3 solicita
   autorización de dicha acción, una segunda pulsación Fn+3 confirma.
   Esc antes de confirmar cancela; Fn+3 cuando ya está armada la desarma.
   El acceso muestra "1 permiso / 30s max"; cambiar la selección revoca.
3. Volver de Almacenamiento y abrir la herramienta correspondiente. Cada nueva
   operación física requiere volver a armar (el editor ofrece su propia confirmación explícita). No se conceden permisos en el modo
   seguro, recuperación o con la sesión bloqueada. El bloqueo, apagado,
   cambio/reconexión/expulsión detectada del medio y aparcado de sesiones revocan.
   Un intento de escritura incompatible, una validación de ruta fallida,
   un error de E/S o la expiración revoca. No se rearma automáticamente.
4. Operaciones admitidas:
   - **Crear carpeta**: mkdir /sd/Proyecto. **Crear archivo vacío**:
     touch /sd/Proyecto/nota.txt. Sin sobrescribir, sin cambio de fecha, sin
     creación recursiva. Se comprueba nombre, límite de ruta, tipo y existencia.
     Se muestra la ruta absoluta normalizada completa y se pide escribir
     `si` y pulsar Enter; Esc cancela. Solo entonces se vincula el permiso
     a esa ruta exacta y el proveedor vuelve a validar antes de crear.
     Si caduca, cambia el medio o se bloquea, se requiere una autorización nueva.
   - **Notas**: note "Revisar el arranque". Se crea un archivo NOTE0001.TXT,
     NOTE0002.TXT, etc. en /sd, de hasta 48 caracteres ASCII más LF.
     No se abre notes.txt preexistente para añadir o truncar.
   - **Editor**: editar un archivo existente de hasta 1536 bytes de texto UTF-8.
     Tras editar, Fn+2 muestra explícitamente
     "Confirmar copia nueva"; Enter/Fn+2 confirma y autoriza solo esta copia
     (no es necesario armar previamente); Esc cancela. Se conserva
     el archivo original y se crea EDIT0001.TXT, etc. en /sd. Al éxito, el editor
     muestra la ruta de la copia y marca el borrador guardado; al fallo permanece
     modificado en RAM. El original y su extensión se conservan; la copia
     numerada usa TXT. Un bloqueo o una extracción detectada revoca el permiso;
     si se pierde el medio, el borrador abierto no se puede publicar a una
     tarjeta distinta. En esta fase, el borrador que se quedó sin autorización
     tras el bloqueo permanece en RAM. La confirmación anterior se cancela;
     si el medio no se ha perdido, el usuario puede volver a confirmar F2/Enter.
     No se guarda automáticamente.
   - **Informe de soporte**: tras armar específicamente Informe, en la primera página del Monitor,
     Fn+1 abre el informe y Fn+2 lo exporta a DIAG0001.TXT, etc. El informe
     sigue siendo RAM por defecto. Se muestran nombre de copia o fallo;
     no se exportan rutas, nombres de usuario, secretos ni contenido privado,
     solo las filas permitidas por el formateador de soporte existente.
5. La autorización no sustituye la expulsión segura. Volver al gestor y
   confirmar OK dos veces; no extraer hasta que lo indique. Desconectar la
   alimentación con escrituras en curso o cambiar de tarjeta en caliente no
   es un procedimiento seguro. Usar primero una tarjeta de prueba prescindible
   y una fuente estable.

El borrado, formateo, mover, renombrar o copiar archivos arbitrarios siguen
denegados en ADV, incluso con un permiso armado. La edición física no usa
el contrato de sustitución en sitio del simulador.

## Diseño y límites de persistencia

Las operaciones usan el proveedor existente del único runtime que posee SPI2;
no añaden otra tarea, dependencias, acceso del host, transporte ni reset.
El proveedor vuelve a validar el estado SD antes de armar y ejecutar y
comprueba las rutas absolutas normalizadas dentro de /sd, sin componentes
vacíos, ambiguos o caracteres rechazados. El permiso desaparece antes de
comenzar la operación física. Quedan acotadas las copias a 1536 bytes, 64
nombres por categoría, cuatro dígitos y extensión TMP/TXT. Un límite de
tiempo o de llamadas puede exigir una intervención antes de recorrer los 64
nombres. El permiso de nota, informe y editor restringe el tipo de copia
numerada; los nombres se eligen únicamente dentro de su prefijo permitido.

### Presupuesto cooperativo de acceso

En el proveedor ADV se cuentan hasta 256 entradas devueltas por readdir,
incluso las que se descartan por nombre/tamaño. Un recorrido tiene 1500 ms
para completarse; una lectura admite hasta 1536 bytes y el mismo presupuesto
de tiempo. El lote del runtime tiene como máximo 128 llamadas de stat/list/read
y 3000 ms entre comprobaciones. Una escritura tiene como máximo 3000 ms
entre comprobaciones y también respeta el presupuesto restante del lote.
Al sobrepasar un límite se devuelve error, no EOF ni listado completo. La
salida voluntaria de un visitante paginado conserva su semántica. Los
errores de E/S revocan el permiso y el runtime conserva el procedimiento
existente de desmontar y observar el estado antes de un nuevo montaje.

Estos límites son cooperativos **entre llamadas**: no hay hilo de cancelación
ni garantía de tiempo máximo de una llamada FAT/SD ya iniciada. No se cuentan
las ranuras eliminadas que el propio driver salta internamente. El cierre
necesario de descriptores no se omite aunque expire el presupuesto. La
generación cambia al desmontar/remontar el medio observado; no identifica
físicamente una tarjeta cambiada en caliente sin detección.

La publicación reserva primero un nombre libre de destino **y temporal**,
crea exclusivamente la copia temporal con O_CREAT|O_EXCL (nunca O_TRUNC),
escribe los bytes completos, sincroniza, comprueba el cierre, vuelve a abrir
solo en lectura, compara byte por byte y confirma EOF. Solo entonces invoca
el rename de FatFs, sin reemplazar destino. Se reconsulta tamaño/tipo del
archivo final. ESP-IDF 5.5.7 mapea O_CREAT|O_EXCL a FA_CREATE_NEW y
vfs_fat_rename delega en f_rename:
[implementación oficial del adaptador FAT](https://github.com/espressif/esp-idf/blob/v5.5.7/components/fatfs/vfs/vfs_fat.c).
El backend no reintenta una escritura corta o ambigua ni elimina temporales
automáticamente. Un fallo puede dejar TMP huérfano (o TXT no verificado si
falló una comprobación final); el siguiente permiso elige otro nombre sin
sobrescribir ni borrar el anterior. El límite agotado exige intervención
manual fuera de BasaltOS.

**No es una garantía contra la pérdida de energía**: FAT no ofrece una
transacción atómica frente a apagado o extracción ni garantía absoluta de
durabilidad. Un fallo durante actualización de metadatos puede dañar la
tarjeta, incluso archivos no abiertos. La confirmación de estado, sync, cierre
y relectura no equivalen a probar retención física. No se detecta necesariamente
una sustitución en caliente entre observaciones. Debe conservarse copia de
seguridad externa y usar la expulsión normal. No se afirma que la placa haya
guardado datos; falta la validación física con una tarjeta prescindible.

## Verificación

La prueba core.safe_sd_write usa el flujo real LockFlow y renderer nativo,
una tarjeta RAM sintética que aplica la autorización de una sola escritura,
la misma rutina de nombres/publicación que el proveedor y fallos inyectados
en creación, escritura corta, sync, cierre, verificación y rename. Comprueba
original y colisiones, retención de TMP, denegación tras uso/bloqueo/cambio,
confirmación nueva del borrador tras bloqueo, resultado del informe tras fallo,
editor versionado, nota, carpeta, archivo vacío e informe. No opera sobre
tarjetas reales ni rutas de usuario. Para ejecutar tras compilar:

~~~sh
ctest --preset desktop-debug -R '^core[.]safe_sd_write$' -V
ctest --preset desktop-release -R '^core[.]safe_sd_write$' -V
~~~

El refuerzo añade regresiones de ámbito, ruta confirmada, caducidad,
generación observada, prevalidación, cancelación, bloqueo y presupuestos
cooperativos. Los ensayos host verifican la lógica compartida y la interfaz
RAM; no simulan latencias ni errores reales de una tarjeta física.
LockFlow 12.280 B y StorageManager 56 B en host, dentro de los límites existentes. Capturas opcionales del renderer RGB565 via argumento de directorio del ejecutable de prueba, sin datos de una tarjeta física.

El propio proveedor ESP-IDF 5.5.7 requiere compilación en los tres perfiles
en CI. La validación de escritura, errores FAT, caso de medio lleno, retorno
de la caché, latencia, memoria/pila y persistencia real de ADV requiere una
prueba física independiente y autorizada. No se ha flasheado, conectado ni modificado ninguna microSD.
