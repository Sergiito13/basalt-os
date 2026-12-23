# Basalt Shell 2.0

Cada fase se desarrolla y se valida por separado contra `develop`. No se
actualiza `main`.

| Fase | Rama | Alcance |
| --- | --- | --- |
| 1 | `feature/shell-scrollback` | Scrollback y búfer de terminal |
| 2 | `feature/shell-autocomplete-v2` | Autocompletado avanzado |
| 3 | `feature/shell-history-v2` | Historial y edición de comandos |
| 4 | `feature/shell-file-tools` | Herramientas de archivos y sistema |
| 5 | `feature/text-editor-v2` | Editor de texto |
| 6 | `feature/basalt-system-monitor` | Monitor de recursos |
| 7 | `feature/shell-canarian-identity` | Identidad y temas canarios |

## Fase 1: scrollback

La salida más reciente conserva su interfaz, incluida la bienvenida ASCII.
Al sustituir un resultado o avanzar una página, sus líneas y el comando
original pasan al historial visual. Al recorrerlo, se indica el rango visible
y el prompt permanece editable. La tecla para volver al final recupera la
pantalla en vivo sin consumir la paginación ni modificar el borrador.

| Acción | Simulador Windows | Cardputer ADV |
| --- | --- | --- |
| Retroceder una línea visual | Re Pág (PgUp) | Fn+4 |
| Avanzar una línea visual | Av Pág (PgDn) | Fn+5 |
| Volver a la salida actual | Fin (End) | Fn+6 |
| Recuperar comandos, no resultados | Flecha arriba/abajo | Fn+flecha arriba/abajo |
| Limpiar pantalla e historial visual | F3 o `clear`/`limpiar` | Fn+3 o `clear`/`limpiar` |

ESC o Enter con el prompt vacío devuelven primero a la salida actual si se
está viendo el historial. En la salida actual, Enter sigue avanzando las
páginas existentes. Si se escribe un comando desde una vista histórica,
Enter lo ejecuta y vuelve a la salida actual. No hay historial visual mientras
se está bloqueado: al salir, cerrar o bloquear la sesión se reinicia el búfer.

### Memoria y alcance

- Anillo FIFO de 48 líneas, 34 bytes de texto más terminador y etiqueta de
  color por línea: 1.728 bytes para datos, más cuatro bytes de estado antes
  de alineación. Las alternativas de 32 y 64 líneas cuestan 1.152 y 2.304
  bytes de datos, respectivamente. Se eligieron 48 (seis vistas de ocho filas)
  para mantener un presupuesto moderado sin asignación en el heap.
- Se descarta la línea más antigua en O(1); leer o mover la vista no accede a
  la tarjeta ni vuelve a ejecutar los comandos. La ventana muestra ocho
  filas y el parpadeo sigue actualizando únicamente ocho filas del prompt.
- El búfer no guarda archivos completos: conserva solo páginas efectivamente
  mostradas, hasta los límites previos de cada comando. No incluye los
  avisos temporales de paginación. No se guarda en la microSD.
- Limpiar el historial visual no borra el historial independiente de Recall.
  No se registra la entrada de la pantalla de bloqueo ni de la consola SSH
  externa. No se añaden recursos gráficos ni dependencias de ejecución.

### Validación

- Base `39dbb0d`: Windows Debug y Release, 51/51 por configuración.
- Windows tras el cambio: 52/52 por configuración. Prueba de navegación
  real a través de LockFlow, saturación del anillo, comandos largos, saltos
  de línea, paginación, teclas del Cardputer y redibujado del cursor.
- Resolución compartida: 240 × 135. Los valores dinámicos y el rendimiento
  sobre el dispositivo aún no se han medido físicamente.

- Base y F1 en Linux Debug y Release: 48/48 y 49/49, respectivamente, por
  configuración. Linux prueba el núcleo y renderizador compartidos sin
  requerir la ventana Win32.
- Compilaciones ESP32-S3 (ESP-IDF 5.5.4) en ambas revisiones, sin flashear:

| Firmware | Binario base | Binario F1 | BSS base | BSS F1 |
| --- | ---: | ---: | ---: | ---: |
| Interactivo | 459.520 B | 462.864 B | 5.880 B | 7.608 B |
| Prueba microSD | 317.936 B | 317.936 B | 2.904 B | 2.904 B |
| Diagnóstico | 473.744 B | 477.088 B | 5.960 B | 7.688 B |

La sección de datos DRAM inicializados y el código IRAM no cambiaron.
En Xtensa, `sizeof(Shell)` pasó de 1.480 a 3.208 B. Con `-Os -fstack-usage`,
el marco estático de `Shell::reset` bajó de 1.536 a 48 B al reiniciar in
situ, y el de `Shell::submit` quedó en 176 B; estos valores no son máximos
de pila en ejecución. No hay nuevas tareas ni E/S en la navegación del
historial. El benchmark Linux Release (mediana de tres series de un
millón de entradas y ejecuciones de `pwd`) pasó de 74,4 a 77,6 ms; no se
observaron llamadas a `operator new` en la prueba. No se midieron heap,
pila dinámica, consumo ni teclado/pantalla en una unidad física.

Integración F1: [PR #12](https://github.com/Sergiito13/basalt-os/pull/12).
Commit publicado `a64b43c`, merge `4d7c8ab` a `develop` y CI 7/7.

## Fase 2: autocompletado avanzado

Tab mantiene el comportamiento inmediato en comandos exactos y candidatos
únicos. Ante una ambigüedad, abre un menú sin modificar el prompt. Si todos
los candidatos elegibles comparten un prefijo más largo que lo escrito,
el menú ofrece aplicarlo con otro Tab. Ese paso no selecciona un candidato.

- Flechas arriba/abajo (Fn+flechas en Cardputer) o Tab recorren las
  sugerencias. Enter acepta la selección **sin ejecutar**; otro Enter
  ejecuta el comando. Esc cancela el menú, sin cerrar la terminal ni mover
  el historial visual. Escribir o mover el cursor también lo descarta.
- El selector conserva los espacios y comillas del contexto, así como el
  texto y los espacios posteriores al token que se completa. Si hace falta
  entrecomillar una ruta para que siga siendo un solo argumento, se añaden
  comillas dobles al token, no al resto del comando.
- Se comparte el catálogo bilingüe, incluidos `help/ayuda` y los filtros
  de la tubería de lectura. Las opciones de `ls`, `head/tail`, `wc` y
  `grep` se ofrecen según el contexto; se completan rutas de lectura y
  directorios donde el comando los admite. No se sugieren patrones ni
  se ejecuta la tubería para obtener candidatos.
- Máximo cuatro filas seleccionables, con `+` si hay más o el recorrido es
  incompleto. La selección de un prefijo usa todas las coincidencias
  examinadas, no solo las cuatro visibles. Tras 256 entradas de directorio,
  el sistema no presupone unicidad ni aplica un prefijo incompleto. Es una
  consulta local de metadatos, sin escrituras, almacenamiento dinámico ni
  nuevas tareas. La enumeración sigue siendo síncrona y el coste real de
  la microSD depende de la tarjeta; no se ha medido ese tiempo en hardware.
  No se completan nombres que el parser no puede representar.
- Cuando no hay menú, las flechas mantienen la recuperación de comandos
  y las teclas de scrollback conservan su comportamiento. El menú usa el
  mismo prompt a 240 × 135 y mantiene el parpadeo parcial.

### Validación

- Base `4d7c8ab`: Windows 52/52 en Debug y Release.
- F2: Windows 53/53 en Debug y Release. Pruebas de selección, prefijo,
  recorrido truncado, argumentos, rutas con espacios, sufijo intacto,
  listado defectuoso y convivencia con paginación y scrollback.
- Validación física del Cardputer ADV pendiente.

- Linux Debug y Release: base 49/49, F2 50/50 por configuración. Captura
  del renderizador compartido revisada a 240 × 135 y ampliada sin interpolar.
- ESP32-S3 (ESP-IDF 5.5.4), tres compilaciones y comprobación de tamaños en
  ambas fases. No se conectó ni flasheó ningún dispositivo.

| Firmware | Binario base | Binario F2 | BSS base | BSS F2 |
| --- | ---: | ---: | ---: | ---: |
| Interactivo | 462.864 B | 466.768 B | 7.608 B | 7.848 B |
| Prueba microSD | 317.936 B | 317.936 B | 2.904 B | 2.904 B |
| Diagnóstico | 477.088 B | 480.912 B | 7.688 B | 7.928 B |

Datos DRAM inicializados y código IRAM sin cambios. En Xtensa,
`sizeof(Shell)` pasó de 3.208 a 3.448 B. Con `-Os -fstack-usage`, el marco
de `Shell::complete` pasó de 240 a 336 B y el de `Shell::reset` se
mantuvo en 48 B. Son marcos estáticos, no picos de pila. En Linux Release,
20.000 consultas sobre un directorio sintético saturado dieron una mediana
de 211,5 ms (tres series), sin llamadas observadas a `operator new`.
No es una medida del tiempo de la microSD física.

Integración F2: [PR #13](https://github.com/Sergiito13/basalt-os/pull/13).
Commit publicado `ed5f2eb`, merge `041f7da` a `develop` y CI 7/7.

## Fase 3: historial y edición de línea

El anillo recuerda hasta 16 comandos de la sesión, sin desplazar sus
entradas y sin repetir duplicados consecutivos. Arriba/abajo recupera el
borrador y la posición del cursor al volver al extremo más reciente.
La búsqueda inversa literal opera sobre los 16 registros; acepta o cancela
la vista sin ejecutar el comando. Su consulta es temporal (máximo 32 bytes).

| Acción | Windows | Cardputer ADV |
| --- | --- | --- |
| Buscar/ciclar coincidencia anterior | Ctrl+R | Fn+R |
| Elegir coincidencia / cancelar búsqueda | Enter / Esc | Enter / Fn+tecla Esc |
| Inicio / fin de línea | Inicio / Fin | Fn+Mayús+arriba/abajo |
| Palabra anterior / siguiente | Ctrl+izquierda/derecha | Fn+Mayús+izquierda/derecha |
| Borrar palabra a la izquierda / derecha | Ctrl+Retroceso/Supr | Fn+Retroceso/Fn+Mayús+Retroceso |

Moverse por palabras usa espacios como separadores y no cambia cómo se
interpretan comillas ni rutas. Fin vuelve primero al resultado actual si el
usuario está consultando scrollback, respetando cursor y borrador; ya en vivo
alcanza el fin de línea. Fn+6 y la paginación no cambian. F2 conserva su
selector: Ctrl+R lo cierra y abre una vista de búsqueda diferente.
En Windows, los cambios de vista invalidan el panel entero cuando procede;
el cursor sigue redibujando solo ocho filas, también en la vista de búsqueda.

### Controles y alcance de privacidad

- `history on/off/clear` o `historial activar/desactivar/borrar`: activa la
  recuperación, la desactiva y borra, o borra manualmente el historial. Borrar
  y desactivar vacían también el scrollback anterior. Sin recuperación
  activa, el scrollback conserva la salida de terminal, no el comando.
- No se incluyen en el historial RAM los comandos desconocidos, `ssh`,
  notas, búsquedas con patrones libres ni argumentos con indicios de
  credenciales. Estos últimos se muestran redactados; la salida que un
  comando muestra en pantalla sigue formando parte del scrollback volátil.
  La entrada del bloqueo y de la consola SSH externa no se capturan.
- `history save/no-save/clear-saved` o `historial guardar/no-guardar/borrar-guardado`:
  ofrece persistencia opt-in en la vista previa Windows. Está apagada por
  defecto y debe activarse explícitamente al abrir una nueva sesión, incluso
  después de salir o bloquear. Guarda en una nueva ruta local
  `%LOCALAPPDATA%/BasaltOS/preview-history.bin`, distinta del archivo de
  credenciales. Solo interactúa con el archivo tras activar el guardado o
  pedir un borrado explícito.
- El registro dura 25 bytes: firma, versión, cantidad, 16 identificadores
  y una suma de comprobación contra corrupción accidental. Los únicos
  comandos persistibles son `pwd/ruta`, `ls/listar`, `status/estado`,
  `sysinfo/teide`, `df/espacio` y `help/ayuda`, exactos y sin argumentos ni
  espacios añadidos. No se guarda texto, argumentos, rutas, salida ni
  consultas de búsqueda. Un archivo corrupto no activa el guardado.
- El proveedor Windows escribe en un temporal exclusivo del mismo directorio
  y reemplaza el registro anterior solo tras completar y vaciar la escritura.
  No escribe si el último identificador no cambió. Si falla el borrado, se
  informa del fallo y no se mantiene activo el guardado. Linux valida el
  proveedor simulado; Cardputer no tiene proveedor y no escribe ningún
  historial en flash ni en microSD. No se cambian autenticación ni SSH.

### Validación

- Base `041f7da`: Windows 53/53 Debug y Release.
- F3: Windows 55/55 Debug y Release, incluida la prueba del archivo local
  de prueba (no el perfil de un usuario), preservación de borrador, búsqueda,
  renderizado, teclas y exclusión de datos sensibles.

- Linux: base 50/50 y F3 51/51 en Debug y Release. Se comprobó el
  `basalt_simulator` y la captura 240×135 del renderer compartido con un
  flujo de sesión real simulado: apertura, comandos, búsqueda y selección.
  La vista Windows incluye además un proveedor de archivos local real.
- ESP-IDF 5.5.4, ESP32-S3: build y comprobación de configuración de las
  tres variantes, sin conectar ni grabar un dispositivo. La base reutiliza
  las mediciones del mismo código compilado en F2.

| Variante | Binario base → F3 | BSS base → F3 | App libre |
| --- | ---: | ---: | ---: |
| Interactive | 466 768 → 473 584 B | 7 848 → 8 368 B | 55 % |
| SD smoke | 317 936 → 317 936 B | 2 904 → 2 904 B | 70 % |
| Diagnostics | 480 912 → 487 648 B | 7 928 → 8 448 B | 53 % |

En las tres variantes, `.dram0.data` e `.iram0.text` no crecen.
`sizeof(Shell)`: 3 576 → 4 104 B en el host, 3 448 → 3 968 B en Xtensa;
en Xtensa `LockFlow` pasa de 4 784 a 5 304 B. El compilador Xtensa, con
`-Os -fstack-usage`, reporta marcos estáticos de 48 → 64 B para el
reinicio de Shell y 176 → 272 B para `submit`; el manejador de teclas
sigue en 48 B. Son marcos individuales, no el máximo de toda la tarea.
Una prueba Linux Release con 16 registros y 100 000 ciclos
de búsqueda sin coincidencia registró 0 asignaciones C++ y 0,38–0,43 µs
por ciclo en tres repeticiones. No es una medición en hardware.
Quedan pendientes pantalla, teclado, consumo y microSD físicos.

Integración F3: [PR #14](https://github.com/Sergiito13/basalt-os/pull/14).
Head publicado `150c289`, merge `e9aa4dd` a `develop` y CI 7/7.

## Fase 4: utilidades de archivos y sistema

En esta fase el catálogo llegó a 48 operaciones. El [control del catálogo](quality-gates.md)
comprueba las 64 parejas de REF-010. Cada pareja reutiliza una implementación
y se incluye en ayuda, catálogo F2 y Tab. El historial RAM y el scrollback
usan las reglas de F1/F3; no se amplía la lista persistente ni se habilita
escritura nueva en la microSD de Cardputer.

| Comandos | Alcance |
| --- | --- |
| `tree/arbol [ruta]` | Árbol en orden del proveedor. Hasta 4 subdirectorios de profundidad y 128 entradas. Una abreviación visual de un nombre largo acaba en `~`. |
| `stat/detalle ruta` | Ruta, tipo y bytes del archivo. No inventa permisos, marcas de tiempo ni tamaños de directorios. |
| `du/tamano [ruta]` | Suma los bytes lógicos de los archivos, no la ocupación de los clústeres. Mismos límites de árbol. |
| `rename/renombrar origen destino` | Usa la operación de `mv` existente, sin reemplazar destinos ni cambiar la protección de escritura física. |
| `echo/mostrar texto` | Texto libre o una cadena entre comillas dobles; las comillas mantienen literal `|`. |
| `date/fecha` | UTC y fuente. Windows lee el reloj del anfitrión; Cardputer no dispone de un reloj sincronizado en esta fase. |
| `uptime/actividad` | Tiempo monotónico desde el arranque del dispositivo, o del anfitrión en la vista previa Windows, explícitamente identificado. |
| `sleep/esperar segundos` | 0–60 segundos con reloj monotónico; teclado y panel siguen activos, Esc cancela. |
| `sort/ordenar ruta` | Orden ASCII; hasta 32 líneas de 34 caracteres, sin recortar datos. |
| `uniq/unicos ruta` | Quita solo duplicados de líneas consecutivas. |
| `diff/comparar archivoA archivoB` | Compara líneas en la misma posición, sin alinear inserciones ni ejecutar LCS; diferencia EOF, línea vacía y falta de salto final. |
| `calc/calcular expresion` | Enteros de 64 bits, signos, paréntesis hasta profundidad 8 y operadores `+ - * / %`. Sin evaluar código. Reporta división por cero y desbordamiento. |
| `checksum/huella ruta` | CRC32/ISO-HDLC sobre bytes, para detectar cambios; no es una comprobación criptográfica. |
| `version` | Versión del binario; una sola entrada en ambos idiomas. |
| `reboot/reiniciar` | Pide escribir `si`. Solo ejecuta si la plataforma proporciona reinicio; la vista previa no reinicia Windows. |

Los comandos de texto leen ASCII (tabulación y finales LF/CRLF admitidos),
hasta 128 líneas por archivo de 34 caracteres. Un registro vacío se muestra
como `[linea vacia]`. Las lecturas son de hasta 128 bytes por bloque y 64 KiB
por archivo en estas herramientas. Cada ciclo procesa una entrada de árbol
o hasta dos bloques de archivo, sin buffers dinámicos. Un directorio se
reabre para avanzar al siguiente índice dentro del límite, por lo que no
supone coste constante en una microSD real. Las páginas previas quedan en
scrollback; Enter avanza, Esc cancela. Los fallos y los límites se muestran
en pantalla y cualquier resultado ya visible no debe tomarse como completo.

### Validación

- Base `e9aa4dd`: Windows 55/55 y Linux 51/51 en Debug y Release.
  F4: 71/71 Windows y 67/67 Linux en ambas configuraciones. Cada caso
  ejecuta los dos nombres cuando son distintos. También se verificó
  la salida paginada en el renderer compartido a 240×135.
- Linux: 16/16 casos nuevos con ASan y UBSan (LeakSanitizer no disponible
  bajo el sandbox). Un oráculo independiente de enteros Python confirmó
  12 845 expresiones con UBSan, incluidos límites de 64 bits.
- ESP-IDF 5.5.4, ESP32-S3: se compilaron y verificaron las tres
  configuraciones sin conectar ni grabar hardware. Se reutiliza como
  referencia el mismo código de F3.

| Variante | Binario base → F4 | BSS base → F4 | App libre |
| --- | ---: | ---: | ---: |
| Interactive | 473 584 → 503 712 B | 8 368 → 10 096 B | 52 % |
| SD smoke | 317 936 → 317 936 B | 2 904 → 2 904 B | 70 % |
| Diagnostics | 487 648 → 517 904 B | 8 448 → 10 176 B | 51 % |

`.dram0.data` e `.iram0.text` no crecen. `sizeof(Shell)` pasa de 4 104
a 5 824 B en host y de 3 968 a 5 680 B en Xtensa; `LockFlow`, de 5 304
a 7 032 B en Xtensa. El motor ocupa 1 648 B en Xtensa. Con `-Os
-fstack-usage` los marcos individuales de reinicio de la Shell y
`submit` quedan en 64 y 272 B; el sondeo de utilidades usa 48 B y el
paso de árbol 192 B. No es el pico de toda la tarea. En Linux se midieron
tres repeticiones de 500 CRC32 sobre entradas sintéticas de 64 KiB:
0,52–0,96 ms por archivo y 0 asignaciones C++ en ese recorrido. No es una
medición de velocidad en la microSD.

Integración F4: [PR #15](https://github.com/Sergiito13/basalt-os/pull/15).
Head publicado `86253d3`, merge `5a16845` a `develop` y CI 7/7.

## Fase 5: editor de texto 2.0

El editor integrado se abre con `edit/editar ruta`. La vista nativa 240×135
usa 7 filas y 33 columnas, números de línea, posición Ln/Col, selección,
marcador de cambios y scroll por líneas reales (sin ajuste automático).
Los números y el cursor cuentan puntos de código, no bytes ni grafemas;
no se parte una secuencia UTF-8. Los glifos españoles incluyen á, é, í,
ó, ú, ü, ñ y sus mayúsculas. Otros puntos de código se conservan aunque
se muestren como `?`; no hay ancho variable, combinación visual de marcas
ni fuentes emoji. Cada tabulador ocupa una columna visual.

| Acción | Windows | Cardputer ADV |
| --- | --- | --- |
| Ayuda / Guardar | F1 / F2 o Ctrl+S | Fn+1 / Fn+2 |
| Mover / Seleccionar | Flechas / Mayús+flechas | Fn+flechas / Fn+Mayús+flechas o Fn+Espacio y mover |
| Inicio / fin de línea | Inicio / Fin | Fn+7 / Fn+6 |
| Página anterior / siguiente | RePág / AvPág | Fn+4 / Fn+5 |
| Copiar / cortar / pegar | Ctrl+C/X/V | Fn+C/X/V |
| Deshacer / rehacer | Ctrl+Z / Ctrl+Y o Ctrl+Mayús+Z | Fn+Z / Fn+Y |
| Buscar / siguiente | Ctrl+F / F3 | Fn+F / Fn+3 o Fn+N |
| Reemplazar / ir a línea | Ctrl+H / Ctrl+G | Fn+H / Fn+G |
| Borrar delante | Supr | Fn+Retroceso |
| Escribir á é í ó ú ñ ü | Teclado/IME Windows | Fn+A/E/I/O/U/J/K; Mayús para mayúsculas |
| Volver/cancelar | Esc | Fn+tecla Esc |

Búsqueda literal sensible a mayúsculas, con vuelta al inicio. En reemplazo,
escribe texto anterior y nuevo y confirma cada uno con Enter. Enter aplica
una coincidencia; A prepara todas y muestra la cantidad; Enter confirma
el reemplazo global, Esc lo cancela. Ir a línea acepta números de 1 a la
última línea existente. Portapapeles exclusivamente interno de 96 B,
hasta seis cambios por deltas y un máximo de 24 coincidencias por
reemplazo global. El editor verifica todo el plan antes de modificar el
texto; si no cabe, conserva el contenido y el historial de cambios.

Admite hasta 1.536 bytes por archivo, incluido BOM y finales de línea en
el formato original. Abre UTF-8 válido, preserva BOM opcional y conserva
LF o CRLF uniforme. UTF-8 inválido, texto binario, controles no admitidos
y saltos mixtos se rechazan. El resaltado es léxico por extensión: TXT
neutro, niveles en LOG, cadenas/números en JSON, secciones/claves/comentarios
en INI, delimitadores y comillas en CSV, marcas básicas en Markdown. No
valida la gramática de estos formatos.

Guardar requiere F2/Fn+2 y confirmación con Enter (o la misma tecla). Un
resultado fallido no cambia el original y conserva el borrador sin guardar.
Descartar requiere dos Esc; Enter permite seguir editando. Solo el volumen
simulado en RAM ofrece reemplazo de texto transaccional. En Cardputer la
microSD se mantiene de solo lectura y los cambios se quedan en RAM: el
núcleo niega el guardado antes de invocar un proveedor no autorizado.
Al salir, bloquear o destruir la sesión se borran datos de edición,
búsqueda, historial del editor y portapapeles; no se toca el del sistema.
Esto no cambia los límites de las otras utilidades de shell.

### Validación

- Base `5a16845`: Windows 71/71 y Linux 67/67 en Debug y Release.
  F5: Windows 72/72, Linux 68/68 en ambas configuraciones. Pantalla
  verificada con un archivo español sintético y renderer real a 240×135.
- Linux: ASan/UBSan 5/5 para editor, flujo de escritura, input ADV y
  propietario simulado (LeakSanitizer no disponible bajo el sandbox).
  Pruebas independientes contrastaron 24 008 entradas UTF-8 contra
  Python y 2 000 secuencias de reemplazo/undo/redo contra un texto de
  referencia (24 879 coincidencias, también comprobando el caret).
- ESP-IDF 5.5.4 compiló las tres variantes ESP32-S3. La referencia F4
  corresponde al mismo código base validado; no se conectó ni flasheó
  un Cardputer.

| Variante | Binario base → F5 | BSS base → F5 | App libre |
| --- | ---: | ---: | ---: |
| Interactive | 503 712 → 514 480 B | 10 096 → 12 744 B | 51 % |
| SD smoke | 317 936 → 317 936 B | 2 904 → 2 904 B | 70 % |
| Diagnostics | 517 904 → 528 704 B | 10 176 → 12 824 B | 50 % |

`.dram0.data` e `.iram0.text` no crecen. En Xtensa
`sizeof(TextEditor)` pasa de 808 a 3 456 B, `LockFlow` de 7 032 a 9 680 B
y `Shell` permanece en 5 680 B. Marcos individuales Xtensa con `-Os
-fstack-usage`: cerrar 848 → 32 B, abrir 1 008 → 256 B; aplicar delta
96 B, deshacer 80 B, componer celdas 128 B y confirmar escritura
1 584 B (incluye el buffer de codificación). No mide el máximo de la
tarea. Bench Linux Release: tres tandas de 10 000 reemplazos de 24
coincidencias más deshacer sobre 1 360 B, 3,61–4,04 µs por ciclo y
0 asignaciones C++ medidas; no es una medición de pantalla o microSD
físicas. La vista previa amplía solo su almacenamiento sintético; no
sube la cuota total del volumen.

Integración F5: [PR #16](https://github.com/Sergiito13/basalt-os/pull/16).
Head publicado `a61ecd9`, merge `b2f9fe7` a `develop` y CI 7/7.

## Fase 6: monitor de recursos

`monitor` / `recursos` abre Caldera. El monitor tiene tres páginas en la
pantalla de 240×135. Flechas cambia de página y Esc vuelve al prompt;
en Cardputer se usa Fn+flechas y Fn+tecla Esc. El alias de identidad
`caldera` no se añade en esta fase.

| Campo | Cardputer ADV | Vista previa Windows |
| --- | --- | --- |
| Memoria total/libre | Capacidad y espacio libre del heap interno asignable de 8 bits, no toda la SRAM física | RAM física total y actualmente reutilizable del anfitrión |
| Heap min libre | Mínimo histórico de la API ESP-IDF para ese conjunto de heaps | No disponible |
| Pila min libre | Mínimo libre histórico en bytes de la tarea de interfaz, no pila libre actual ni suma de tareas | No disponible |
| Actividad / versión | Reloj monotónico de arranque y versión del binario ESP-IDF | Actividad del anfitrión desde el arranque y versión del simulador |
| microSD / libre | Estado de montaje; último espacio comprobado por el sondeo existente | Volumen demo en RAM; no accede a una microSD ni a discos del host |
| Voltaje | mV del proveedor calibrado existente, solo en una compilación que lo habilite y si devuelve lectura válida | No disponible |
| Carga / porcentaje / temperatura | No disponible: sin fuente validada en firmware | No disponible |
| Pantalla / teclado | Controladores inicializados en la sesión; no inventa estados de Wi-Fi ni de otros periféricos | No disponible |

El mínimo de heap es el mínimo agregado que reporta la API por regiones,
no una reconstrucción de un pico simultáneo global. El mínimo de pila
se expone como margen histórico, no como cantidad usada actual. La
documentación de [heap ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/api-reference/system/heap_debug.html),
[pila ESP32-S3](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/performance/ram-usage.html)
y [RAM física Windows](https://learn.microsoft.com/windows/win32/api/sysinfoapi/ns-sysinfoapi-memorystatusex)
explica estas unidades. Un ADC de tensión no determina el estado de
carga ni un porcentaje fiable.

Se hace una lectura inicial al entrar y después no más de una por cada
dos segundos mientras está abierto. Sin tareas ni temporizadores nuevos;
las lecturas del volumen físico se reutilizan del sondeo ya existente,
que se ejecuta cada cinco segundos y no cambia su régimen. Tras montar
una tarjeta, el espacio puede quedar como no disponible hasta el
siguiente sondeo. Se invalidan solo las bandas de filas cuyos textos
visibles cambiaron; cambiar de página o entrar/salir repinta el panel.
No se almacenan ni exportan métricas, ni se cambian credenciales,
permisos, protecciones de SD o configuración de hardware.

### Validación

- Base F5 (mismo código en `b2f9fe7`): Windows 72/72 y Linux 68/68
  en Debug y Release. F6: Windows 74/74 y Linux 70/70 en ambas
  configuraciones; pruebas específicas ASan/UBSan 4/4 (sin
  LeakSanitizer en el sandbox).
- Se comprobó el flujo de apertura, navegación y salida para
  `monitor/recursos`, las dos capturas de 240×135 con proveedor
  sintético etiquetado, la caché SD, las unidades y valores extremos,
  y cero lecturas del proveedor mientras el panel permanece cerrado.
- ESP-IDF 5.5.4 compiló las tres variantes ESP32-S3. Se reutilizan
  las métricas del mismo código base validado en F5.

| Variante | Binario base → F6 | BSS base → F6 | App libre |
| --- | ---: | ---: | ---: |
| Interactive | 514 480 → 520 672 B | 12 744 → 13 104 B | 50 % |
| SD smoke | 317 936 → 317 936 B | 2 904 → 2 904 B | 70 % |
| Diagnostics | 528 704 → 534 960 B | 12 824 → 13 184 B | 49 % |

`.dram0.data` no crece; `.iram0.text` aumenta 56 B en las dos
variantes con monitor. En Xtensa, `ResourceMonitor` ocupa 352 B,
`LockFlow` pasa de 9 680 a 10 040 B y `Shell` sigue en 5 680 B.
`-Os -fstack-usage` reporta marcos de 192 B para el sondeo y 128 B
para actualizar valores (no son el pico de toda la tarea).
Una sola métrica envía 9 de las 135 filas RGB565, 4 320 B de datos
en vez de 64 800 B de un cuadro completo (sin contar el protocolo).
En Linux Release, 100 000 muestras sintéticas por tanda (tres tandas)
dieron 0,43–0,53 µs por actualización y 0 asignaciones C++ medidas.
No incluye latencia del ADC, microSD ni LCD reales. No se conectó ni
flasheó hardware; queda por validar físicamente.

Integración F6: [PR #17](https://github.com/Sergiito13/basalt-os/pull/17).
Head publicado `954f650`, merge `d9d52ba` a `develop` y CI 7/7.

## Fase 7: identidad canaria y personalización

| Nombre | Función |
| --- | --- |
| `peren` | Mascota ASCII, reutiliza el arte de bienvenida |
| `teide` | Alias existente de `sysinfo`; conserva su salida |
| `basalto` | Alias de `version` |
| `magma` | Temperatura interna si hay fuente; no disponible en las configuraciones actuales |
| `caldera` | Alias del monitor F6 (`monitor/recursos`) |
| `aliseo` | Consulta local de interfaces, sin paquetes, conexiones, cambios o nuevo diagnóstico |
| `tabaiba [10-100]` | Reutiliza el control de brillo; no ofrece ahorro automático real |
| `tajinaste` | Paletas, colores, bienvenida y preferencias |
| `gofio` / `chacho` | Detalle de Peren y saludo canario |

Basalto es negro y naranja de fábrica; Teide rojo cálido, Aliseo azul,
Laurisilva verde, Tajinaste violeta y Ceniza gris. Se conservan el fondo
negro, el render nativo y el redibujado del cursor. `tajinaste TEMA`
selecciona la paleta e inicia los roles con sus colores de base.
`tajinaste color ROL TEMA` permite cambiar el rol `prompt`, `texto`,
`resultado`, `error` o `ascii`; `base` quita solo esa personalización.
`tajinaste arte teide` / `tajinaste arte peren` elige la bienvenida y la
muestra al instante. `tajinaste restaurar` recupera Basalto en RAM.

`tajinaste guardar`, `cargar` y `borrar` actúan solo explícitamente.
En Windows el proveedor usa `preview-appearance.bin`, independiente del
PIN y del historial. El registro de 25 B solo codifica IDs de paleta,
roles y figura, con firma, versión y checksum para detectar corrupción.
La escritura es atómica y una carga inválida no cambia el perfil activo.
Cada arranque comienza en Basalto; se carga el fichero al pedirlo.
Cardputer no tiene proveedor de ajustes: solo RAM, sin escrituras
nuevas en flash ni en microSD.

Hasta seis alias: `alias nombre comando` y `unalias/quitaralias nombre`.
Solo llaman a un comando interno de la lista de lectura, sin encadenar,
invocar otro alias, almacenar argumentos o participar en pipes. Hasta
cuatro variables de 24 B: `set/variable nombre valor` y
`unset/quitarvar nombre`; el nombre tiene 1–12 letras minúsculas,
dígitos o guion bajo, empezando por letra. `echo $nombre` muestra el valor
literal; las comillas mantienen el texto sin expandir. Nada expande
dentro de rutas, comandos, tuberías ni confirmaciones, ni se reinterpreta
la salida. Los nombres incorporados y de confirmación están reservados.
Las definiciones de variable se redactan en la consulta del historial
y no son persistentes; la salida mostrada se comporta como el resto del
scrollback volátil. Variables y alias se vacían al salir/bloquear.

### Validación

- Base `d9d52ba`: Windows 74/74 y Linux 70/70 en Debug y Release.
  F7: Windows 89/89 (incluido proveedor real aislado) y Linux 84/84
  en ambas configuraciones; ASan/UBSan 9/9 (sin LeakSanitizer en el
  sandbox). Se comprobaron los seis temas y el contraste de los cinco
  roles sobre negro tras cuantizar a RGB565.
- Dieciséis imágenes de fábrica coinciden píxel a píxel con la base
  (Teide/Peren, teclas de Windows/ADV, SD montada/no montada y cursor
  visible/oculto). Hay capturas nativas 240×135 del tema Laurisilva
  con las dos bienvenidas y el editor, generadas por el renderer real
  con datos de simulación.
- ESP-IDF 5.5.4 compiló las tres variantes ESP32-S3. La referencia F6
  es el mismo código previamente medido; no se conectó ni grabó
  un dispositivo.

| Variante | Binario base → F7 | BSS base → F7 | App libre |
| --- | ---: | ---: | ---: |
| Interactive | 520 672 → 532 768 B | 13 104 → 13 392 B | 49 % |
| SD smoke | 317 936 → 317 936 B | 2 904 → 2 904 B | 70 % |
| Diagnostics | 534 960 → 547 024 B | 13 184 → 13 472 B | 48 % |

`.dram0.data` e `.iram0.text` no crecen. En Xtensa
`sizeof(Shell)` pasa de 5 680 a 5 952 B, `LockFlow` de 10 040 a
10 328 B y `Appearance` ocupa 7 B. `-Os -fstack-usage`: marcos
individuales de `Shell::reset` 64 → 64 B, `submit` 272 → 288 B,
control de alias/variables 112 B, control de tema 128 B. No hay
dependencias ni bitmaps nuevos. En Linux Release, tres tandas de
5 000 cuadros registraron medianas de 21,15 µs (base), 20,36 µs
(Basalto) y 20,71 µs (Laurisilva), sin asignaciones C++ observadas.
Hay variación entre tandas; no se extrapola a LCD ni al ESP32-S3.

### Resumen de las siete fases

| Fase | Windows | Linux | Firmware interactivo / diagnóstico |
| --- | ---: | ---: | ---: |
| 1 · Scrollback | 52 | 49 | 462 864 / 477 088 B |
| 2 · Autocompletado | 53 | 50 | 466 768 / 480 912 B |
| 3 · Historial | 55 | 51 | 473 584 / 487 648 B |
| 4 · Utilidades | 71 | 67 | 503 712 / 517 904 B |
| 5 · Editor | 72 | 68 | 514 480 / 528 704 B |
| 6 · Monitor | 74 | 70 | 520 672 / 534 960 B |
| 7 · Identidad | 89 | 84 | 532 768 / 547 024 B |

Los recuentos se refieren a cada configuración Debug y Release.
El binario de prueba microSD quedó en 317 936 B en las siete fases.
La base previa a F1 tenía 459 520 B en Interactive y 473 744 B en
Diagnostics. La F7 queda preparada en `feature/shell-canarian-identity`
para revisión, CI oficial y merge según el protocolo.

Validación física pendiente: pantalla y teclado a 240×135, latencia y
consumo por modo, comportamiento y rendimiento de los medios reales
(inserción/retirada de microSD, lectura sin alterar su contenido),
mediciones auténticas de voltaje y márgenes de pila/heap, y arranque
y recuperación de fábrica bajo autorización. La simulación y el binario
compilado no prueban estos valores. No se conectó ni flasheó ningún
dispositivo en esta fase y `main` no se modifica.
