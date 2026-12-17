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
