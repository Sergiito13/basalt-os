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

Commit propuesto: `feat(shell): improve bilingual command and path completion`.
El enlace de integración y el estado de CI se registran con el PR.
