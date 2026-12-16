# Comandos bilingües de Basalt Shell

Desde Terminal puedes mezclar los dos nombres de cada operación sin cambiar de modo.
Escribe en minúsculas ASCII. Por ejemplo, en la tarjeta simulada puedes probar

```text
listar -l /sd
cd /sd/docs
inicio -n 1 "Mis notas.txt"
filtrar -in notas "Mis notas.txt"
contar -l "Mis notas.txt"
teide
ayuda mover
```

| Original | Español |
| --- | --- |
| `help` | `ayuda` |
| `clear` | `limpiar` |
| `history` | `historial` |
| `pwd` | `ruta` |
| `ls` | `listar` |
| `cd` | `ir` |
| `cat` | `leer` |
| `head` | `inicio` |
| `tail` | `final` |
| `more` | `paginar` |
| `hex` | `hexadecimal` |
| `df` | `espacio` |
| `mkdir` | `carpeta` |
| `touch` | `crear` |
| `cp` | `copiar` |
| `mv` | `mover` |
| `rm` | `borrar` |
| `rmdir` | `borrardir` |
| `status` | `estado` |
| `ifconfig` | `red` |
| `ping` | `eco` |
| `ssh` | `conectar` |
| `brightness` | `brillo` |
| `open` | `abrir` |
| `lock` | `bloquear` |
| `poweroff` | `apagar` |
| `note` | `nota` |
| `find` | `buscar` |
| `grep` | `filtrar` |
| `sysinfo` | `teide` |
| `wc` | `contar` |
| `edit` | `editar` |
| `exit` | `salir` |

`teide` es el nombre canario de `sysinfo`. Los demás nombres propuestos para
futuras funciones quedan fuera del registro.

## Ayuda, teclado e historial

- `help`, `ayuda`, F1 y F2 muestran cinco pares por página y una fila de
  indicaciones. Con la entrada vacía, Enter avanza y Esc cancela mientras
  queden páginas. Si ya hay texto, Enter ejecuta la línea y Esc sale al menú.
- `help mv`, `help mover`, `ayuda mv` y `ayuda mover` muestran la misma
  sintaxis original, descripción y pareja de nombres.
- Tab al final de la línea conserva coincidencias exactas como `edit` y
  `borrar`. Completa `mov` a `mover`, `ayu` a `ayuda` y `edi` a `editar`.
  Si ambas grafías de una sola operación comparten un prefijo incompleto,
  se prefiere la española. Si hay varias operaciones, por ejemplo `mo`
  o `con`, la línea no cambia. Esto también se aplica al argumento de ayuda.
- Las rutas conservan las reglas de los comandos originales, incluidas las
  comillas automáticas en `leer /sd/docs/M` con la tarjeta de ejemplo.
  El límite de 56 caracteres incluye el verbo, espacios, opciones y comillas.
  Un alias más largo deja menos espacio para argumentos.
- Arriba y Abajo recorren ocho entradas y recuperan el borrador. El historial
  conserva literalmente las líneas registradas. Como antes, salir y bloquear
  reinician la sesión, abrir Archivos toma la ruta directa y las respuestas
  de confirmación no se registran. Usa `si` o Esc para confirmar o cancelar.

## Implementación y límites

El catálogo constante de `core/src/shell.cpp` contiene 33 operaciones y 66
nombres. El compilador comprueba colisiones y anchos. El nombre original
identifica la operación. Tras procesar confirmaciones, `submit()` resuelve
la primera palabra y pasa el resto mediante `std::string_view` a los mismos
gestores. Se mantienen los espacios internos, las opciones, los patrones,
los permisos y los errores, incluso cuando un mensaje cita el nombre original.
Por ejemplo, `abrir archivos` exige el mismo argumento que `open archivos`.
El editor y SSH mantienen sus propios controles.

La búsqueda lineal recorre como máximo 33 registros y no reserva memoria
dinámica. La ayuda reutiliza las seis filas de 34 columnas y el desplazamiento
de paginación. La interfaz de 240 × 135 dibuja esas filas sin otra lista.

## Validación local frente a afb6227

Windows x64, C++17, Clang 23.1.7, CMake 4.5.1 y Ninja 1.13.2.
CTest pasó 48/48 en Debug y Release tanto antes como después. Los 33 casos
por operación ahora repiten los escenarios en ambos idiomas con instancias
aisladas de LockFlow, tarjeta simulada y dobles de red y SSH. Se comprobaron
también las cuatro consultas de ayuda por par, Tab, historial, F1, F2,
renderizado por filas, errores de escritura, edición y confirmaciones.
La prueba de red de Windows usa loopback.

Mediciones en bytes con `sizeof`, tamaño de archivo y `llvm-size -A`

| Magnitud | Base | Candidato | Diferencia |
| --- | ---: | ---: | ---: |
| Shell | 1608 | 1608 | 0 |
| Tabla sin literales | 1584 | 2112 | +528 |
| basalt_preview.exe Debug | 3589120 | 3603456 | +14336 |
| basalt_preview.exe Release | 2127872 | 2126848 | -1024 |
| Preview Release .text | 775766 | 774022 | -1744 |
| Preview Release .rdata | 276836 | 277328 | +492 |
| Preview Release .data | 1536 | 1536 | 0 |
| shell.cpp.obj Release .data y .bss | 0 | 0 | 0 |

El ejecutable de vista previa incluye la terminal y su interfaz. Las secciones
incluyen el efecto del enlazado y de retirar las listas fijas de la interfaz.
Una microprueba local con -O3 recorrió los 66 nombres 20 000 veces por serie.
La mediana de cinco medias fue 60,33 ns por búsqueda (57,92–69,09 ns).
Mide solo la resolución del candidato. La base no tenía un resolvedor equivalente.

No se midieron la pila máxima ni la RAM en ejecución. No se extrapolan estos
valores a ESP32-S3. La compilación estricta sin conexión de la base `afb6227`
con ESP-IDF 5.5.4 en Docker falló por dos avisos previos de GCC
(`-Wformat-truncation`) tratados como errores. Afectaban a la línea numerada
de `grep` y al resumen de `ping`. El candidato limita la copia al espacio
disponible en las 34 columnas y conserva la vista previa de 24 bytes de `grep`.
El candidato compiló sin relajar avisos en ESP-IDF 5.5.4, sin red ni placa
conectada. La imagen ESP32-S3 mide 347 280 bytes y queda un 67 % libre en la
partición de aplicación. ESP-IDF informa 69 451 bytes de DIRAM (20,32 %);
es una medida del enlazado, no de la RAM o pila libres en ejecución. No hay
una comparación directa de tamaño del firmware porque la base no compila
con el mismo perfil estricto.

Tres capturas del renderizador de escritorio verifican el catálogo inicial,
la última página y `ayuda mover` a 240 × 135. No hubo validación física.
