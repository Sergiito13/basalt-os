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

Commit propuesto: `feat(shell): add bounded terminal scrollback buffer`.
El enlace de integración y el estado de CI se registran con el PR.
