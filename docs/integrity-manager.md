# Gestor de integridad local

Desde Terminal, `help integrity` (o `ayuda integridad`) muestra la ayuda.

- `integridad /sd/a.txt`: calcula SHA-256 del archivo, sin compararlo.
- `integridad /sd/a.txt /sd/a.sha`: compara con una referencia local que el operador debe haber obtenido por un canal de confianza independiente. Se admite un digest de 64 caracteres hexadecimales, o una única línea `digest  a.txt` / `digest *a.txt` (LF/CRLF opcional, nombre base exacto). No admite manifiestos múltiples, rutas incrustadas ni digest parcial. Si la referencia no existe, la pantalla informa que no hay comparación. Una referencia inválida, ilegible o distinta no se convierte en éxito.
- `integridad apps`: las aplicaciones internas están compiladas en el firmware y no ofrecen un binario o manifiesto de confianza accesible mediante Card. Informa N/D; no verifica ni promete autenticidad de esas apps. Para un archivo de aplicación accesible se usa el comando de archivo normal.

El resultado muestra SHA-256 completo en dos líneas, coincidencia/no coincidencia o referencia ausente, y la advertencia «No verifica autenticidad». SIM identifica el proveedor simulado, ADV el flujo de dispositivo y N/D el origen desconocido. Una coincidencia con una referencia no fiable **no** autentica el archivo. No modifica `checksum`/`huella` CRC32.

Trabajo cooperativo acotado: máximo 1 MiB por archivo, bloques de hasta 128 bytes, 8.320 lecturas (incluida la referencia), sin acumulación del archivo ni nuevas dependencias. Se reutiliza el scratch de utilidades y el supervisor existente. ESC, bloqueo, pérdida de microSD o falta de margen de RAM cancelan sin reanudar automáticamente. Verifica tamaño/ruta antes y después de la lectura; no garantiza una instantánea atómica frente a sustituciones de igual tamaño. No hay escritura SD/NVS ni transporte de red; los argumentos no se guardan en historial. Los resultados completos son visibles en la terminal/scrollback de la sesión, sin historial persistente de hashes.

Las pruebas host usan vectores SHA-256 conocidos, contenido sintético, referencias válidas/inválidas, errores, límites, extracción y presión de memoria. El flujo real de microSD, latencia, comportamiento térmico, RAM/pila de ESP32 y estabilidad física siguen pendientes de validación ADV. Sin operaciones sobre hardware ni flasheo en esta fase.
