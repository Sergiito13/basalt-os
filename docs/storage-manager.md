# Gestor de almacenamiento seguro: ficha de trabajo

- Reutiliza `Card`, `Card::Space`, `MediaPoll`, `PeripheralLease`, la página 2 del Monitor y `LockFlow::storage_changed`. No duplica el muestreo FAT (se usa el valor en caché del firmware); el simulador RAM se identifica como SIM.
- Vista secundaria Monitor → página 2 → Fn+2/F2. Consulta de metadatos disponible sólo tras desbloqueo normal; expulsión confirmada con dos pulsaciones, reintento de desmontaje, reconexión explícita. Si hay workspace aparcado se bloquea la expulsión/reconexión hasta cerrar el trabajo. `storage_changed` invalida cachés y conserva borradores en pérdida involuntaria.
- `Card::Provider` opt-in y default deny. `SdCard` conserva propiedad de SPI2 tras fallo de teardown, impide remontaje automático mientras está expulsada y jamás indica extracción segura mientras exista un lease pendiente. SimCard conserva su volumen aislado en RAM. La fase posterior de [escritura controlada](sd-safe-write.md) permite exclusivamente nuevas entradas con autorización de una sola operación; el modo por defecto sigue siendo solo lectura.
- Estado temporal acotado en LockFlow (menos de 96 B estimados), sin heap, threads, NVS ni nuevos servicios; lectura de metadatos ya existente y coste de mount/unmount sólo bajo orden explícita. Verificar los presupuestos en compilación/tests locales y CI de tres perfiles; calibración en ADV pendiente.
- Casos: metadatos válidos/>total/0/desconocidos, permiso bajo lock, confirmación y cancelación, pérdida involuntaria, teardown pendiente, expulsión y reintento sin remontaje, desconexión física y recuperación, simulación de volumen ausente y existente, regresión UI de pantallas existentes. Sin cambio de referencias de UI ni de presupuestos.

## Uso y limites

1. Desbloquear con PIN. Abra Monitor desde Apps o `monitor` en Terminal. Pase a la segunda página y pulse F2 (Fn+2 en ADV).
2. Estado, capacidad total/libre/usada y acceso se actualizan con mediciones válidas (valor nulo = No disponible, cero libre = 0 B). SIM se refiere al volumen RAM, nunca al disco real del PC.
3. Con la tarjeta montada, OK inicia confirmación; ESC cancela y devuelve al Monitor; un segundo OK solicita el desmontaje. La extracción sólo se indica como permitida tras liberar hijo FAT y bus. Si falla el desmontaje, permanece sin acceso ni remontaje; OK reintenta la liberación. Una desconexión externa no se confunde con una expulsión confirmada.
4. Después de insertar otra tarjeta, OK conecta explícitamente. No se formatea. El desmontaje intencional permanece retenido mientras exista la sesión de runtime, incluso si se bloquea/desbloquea. Tras reinicio no se persiste esta elección.
5. Si existe una sesión de trabajo aparcada, las operaciones quedan bloqueadas hasta cerrarla. Si se desconecta físicamente durante ese tiempo, el editor conserva su borrador y no puede escribirlo sobre la nueva tarjeta. El modo seguro/recuperación no abre esta vista. La placa mantiene denegadas las mutaciones arbitrarias. Véase [microSD segura](sd-safe-write.md) para el flujo Fn+3 de autorización y copias nuevas.

La prueba `ui.storage_manager` usa el flujo real, el renderer RGB565 con sentinelas, el volumen RAM SimCard y un proveedor sintético con error de liberación. El sondeo de firmware se prueba sin ESP-IDF para verificar que ignora un montaje automático cuando la expulsión está activa y que una revisión del control invalida los metadatos de un mismo tick. La placa real será necesaria para confirmar tiempos de FAT, pérdida física, reintento SPI y medidas de almacenamiento; no se ha flasheado, conectado ni modificado una microSD.

## Evidencia del host

Windows LLVM-MinGW Clang 23.1.7: Debug 129/129, Release 129/129 (con diagnósticos de revisión; advertencias previas en tests ajenos a la fase). `StorageManager` 48 B; `LockFlow` pasa de 12072 a 12120 B (límite existente < 12288), `ResourceMonitor` conserva 480 B, `UiState` 312 B. No se modifican los límites. Los controles de arquitectura y métricas retornaron 0. El coste real enlazado y las reservas de flash/DIRAM de ADV requieren CI de los tres perfiles, no se extrapolan del host.
