# Persistencia segura de ajustes - fase 3

A partir de la versión 12, los registros BSET mantienen exactamente 25 bytes.
Los cuatro últimos bytes, antes reservados a cero, contienen CRC32 (IEEE,
little endian) de los 21 primeros. Detecta daños accidentales, incluida
una alteración que sigue siendo un valor válido, y registros mezclados en
las pruebas. No es una firma criptográfica ni protege contra manipulación
deliberada. Los registros v1-v11 siguen siendo compatibles con sus
validaciones históricas; los que carecen de CRC no adquieren retrospectivamente
protección contra corrupción.

El arranque con un registro antiguo válido aplica sus preferencias sin
escribir en flash. El siguiente guardado explícito (incluso sin cambios)
lo convierte a v12. Un guardado fallido conserva el registro anterior en
el modelo de transporte y permite reintentar. Los guardados sin cambios
en v12 no reescriben el registro. Las versiones anteriores del firmware no
reconocen v12: no realizar una regresión de firmware sin considerar esta
compatibilidad.

Los controles existentes se mantienen: NVS usa un único blob en el
namespace separado de ajustes y commit; el simulador Windows usa un
archivo temporal exclusivo, FlushFileBuffers y reemplazo en el mismo
directorio. No se modifican los almacenes de propietario/PIN, historial
ni microSD, ni se borra NVS automáticamente. Un registro ilegible,
truncado o con CRC incorrecto inicia con valores de fábrica en RAM y
lleva a Recuperación solo tras validar el PIN. El restablecimiento
duradero requiere confirmación; un fallo de escritura no lo aplica.

Para la recuperación temporal tras un arranque interrumpido, véase
[recuperación de arranque seguro](safe-boot-recovery.md).

## Evidencia reproducible

- `core.settings_integrity`: fixture CRC32 conocido, 200 cambios de un bit
  en 25 bytes, mezclas de prefijos antiguo/nuevo, migraciones v1-v11.
- `core.settings_recovery`: fallo antes de reemplazo, reinicio de la sesión,
  guardado explícito de versión antigua, no-op v12, corrupción, autenticación,
  cancelación y fallo/reintento de restablecimiento, historial intacto.
- `simulator.settings_store` (Windows): transporte real en directorio
  temporal sintético, temporal truncado ignorado, reemplazo denegado,
  recuperación, alteración de un byte y truncamiento, archivos hermanos
  intactos. Sin credenciales reales.

Esto comprueba lógica e integridad en host, no una prueba eléctrica ni
garantía de recuperación del último valor si NVS físico se corrompe.
La prueba de corte de alimentación y reinicio en Cardputer ADV queda
pendiente para cuando llegue el dispositivo.
