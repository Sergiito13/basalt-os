# Fuzzing determinista del sistema (host)

Complementa `core.integrated_endurance`, `core.settings_integrity`, las pruebas
por comando, `core.card_stream` y `ui.text_editor_v2`: aquellos prueban
escenarios concretos; aquí se exploran combinaciones y tamaños inesperados.
Se reutilizan `LockFlow::type/press/poll_network`, `SettingsStore::decode`,
`Card::locate/read_block`, `TextEditor` y su proyección de celdas, sin copiar
sus implementaciones. Propietarios reales del estado, instancias aisladas,
vida útil acotada al caso. El proveedor de tarjeta y ajustes vive solo en RAM;
contabiliza y rechaza escrituras, expulsión y reconexión. No se conectan
adaptadores de red, hardware, archivos físicos ni credenciales reales.
No se añaden dependencias, APIs de producción, memoria estática, flash,
consumo energético, latencia ni E/S al firmware. Los cuatro casos se registran
en los CTest normales del host, incluida la CI Linux ASan/UBSan existente.

## Corpus y propiedades

Cuatro semillas fijas de xorshift32 (9e3779b9, 13579bdf, cafef00d, 31415926),
con aritmética uint32 reproducible entre compiladores. Se informa semilla,
índice de muestra y paso en cualquier fallo. Un corpus por escenario:

| Escenario | Muestras | Comprobación |
|---|---:|---|
| `fuzz_settings` | 4096 | Ajustes válidos, dos bits distintos cambiados, bytes aleatorios, CRC correcto con brillo inválido; rechazo atómico y roundtrip; bloqueo intacto y sin escrituras. |
| `fuzz_commands` | 1024 | Comandos de lectura, límites, comillas, rutas, caracteres de control/UTF-16, caracteres rechazados y dispatch real; cursor, histórico, salida acotada y trabajo cooperativo. |
| `fuzz_paths` | 4096 | Normalización, traversal, nombres ambiguos, caracteres inválidos, límites, lecturas con errores, cortas y tamaño retornado imposible; canarios y cero escapes hacia el proveedor. |
| `fuzz_files` | 512 | Archivos UTF-8 y corruptos, BOM/CRLF, mezcla de saltos, vacíos, 1536 B, 1537 B y 64 KiB; fallos de lectura y 32.768 acciones sobre documentos aceptados: edición, cursores y celdas sin perder validez. |

Total: 9.728 muestras por ejecución completa, con 32.768 pasos de editor.
Los límites son los del núcleo existente; los textos de 64 KiB son fixtures
host y se rechazan antes de leer. No se simula uso de la placa ni consumo.
No es fuzzing guiado por cobertura ni garantía de ausencia de defectos:
se puede ampliar el corpus, y los casos malformados no necesitan
ser aceptados. CTest mantiene 30 s de timeout por escenario sin alterar
la baseline; los perfiles completo e instrumentado proporcionan regresión.

## Reproducción

Desde el checkout de la rama:

```sh
cmake --preset desktop-debug
cmake --build --preset desktop-debug --parallel 2 --target basalt_system_fuzzing_test
ctest --preset desktop-debug -R '^core.fuzz_' -V
```

En Linux, `desktop-instrumented` ejecuta la misma muestra bajo ASan+UBSan.
Para reproducir un fallo, ejecutar el escenario indicado; la primera
semilla/muestra/paso coinciden con la salida. Añadir entradas específicas
como pruebas de regresión si se detecta un defecto. No modificar la política
de almacenamiento, PIN, formato ni presupuesto para obtener verde.

La verificación de CI completa se realizará sobre el SHA publicado una vez
autorizado. Calibración física y medidas de recursos en ADV siguen pendientes.

## Validación local (2026-12-29)

Base develop 6d3890c: 147 pruebas existentes. En Windows, Clang 23.1.7:
151/151 Debug y 151/151 Release (9,07 s y 5,67 s de CTest). Los cuatro
casos nuevos se ejecutan también con ASan+UBSan y avisos de revisión
activados: 4/4, 1,32 s, sin diagnósticos de los sanitizadores. Los avisos
existentes del código de producción no se han ocultado ni modificado.
Controles de métricas 2/2, arquitectura 6/6 y grafo correctos; diff limpio.
No se han reproducido defectos con estas semillas, ni intentos de escritura
o control de almacenamiento en los proveedores del corpus.

El perfil Windows instrumentado de los cuatro casos usa `BASALT_SANITIZERS=ON` y `BASALT_REVIEW_WARNINGS=ON`, con el binario de
Clang y su DLL ASan disponibles en PATH. La regresión instrumentada completa
Linux y los tres perfiles de firmware siguen cubiertos por CI, pendiente
de publicación autorizada.
