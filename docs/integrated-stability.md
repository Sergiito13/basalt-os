# Estabilidad integral: cierre previo a Cardputer ADV

## Objetivo y alcance

Integración incremental de las funciones ya consolidadas, no una nueva
arquitectura ni una repetición de la auditoría. `core.integrated_*` ejecuta
LockFlow, la sesión y supervisor reales, el renderer RGB565, el gestor de
almacenamiento, el volumen RAM SimCard, PowerManager/PreviewPower, los registros
CRC y el journal existente. Los relojes, batería, fallos y cambios de medio
son entradas deterministas; se cuentan las llamadas del proveedor y las
escrituras, no se usan archivos reales ni hardware.

## Escenarios

| Prueba | Invariantes |
| --- | --- |
| `sleep-draft` | 128 ciclos inactividad corta → bloqueo → inactividad larga → wake → PIN; 16 sustituciones del medio con el editor aparcado; primer carácter consumido al despertar, PIN erróneo rechazado, borrador original no guardable sobre el nuevo medio y resultado de calculadora recuperable. Sin nueva I/O o escritura de la aplicación; journal circular y orden temporal verificados. |
| `storage-sleep` | Una confirmación de expulsión no sobrevive al bloqueo. Desmontaje pendiente permanece retenido al dormir, extraer e insertar. Reintento explícito y reconexión sólo después de liberación exitosa; metadatos nunca válidos en estado no montado. |
| `checkpoint` | Fallo de escritura de checkpoint crítico mantiene la sesión y el borrador RAM; no se escribe microSD ni preferencias. Tras recuperar batería, checkpoint válido y despertar conservan RAM. Un proceso nuevo exige PIN y no afirma recuperar un borrador no persistido. |
| `recovery` | Reinicio cualificado, registro energético/configuración corruptos y microSD ausente: recuperación autenticada, sin abrir controles de almacenamiento ni escribir silenciosamente almacenes dañados. Marcador sólo se libera por estabilidad y acceso confirmado. |
| `degraded-critical` | Un inhibitor crítico simulado mantiene energía activa pero no impide auto-bloqueo; caída simultánea de RAM/media/Wi-Fi invalida visor aparcado, conserva la herramienta offline y el nuevo medio sólo se abre al recuperar recursos. Al liberar inhibitor empieza un intervalo nuevo. |

Estas pruebas son complementarias a `stability_soak`, `session_manager`,
`power_*`, `storage_manager` y `peripheral_recovery`: no sustituyen sus
ensayos unitarios. Se ejecutan como cinco CTest independientes, con timeout
acotado y sin nuevas dependencias. Se verifican sentinelas del renderer en
el apagado simulado.

## Evidencia local, Windows Clang 23.1.7

- 128 ciclos integrados de suspensión/lock/wake, 16 reemplazos sintéticos de
  medio, 32 registros de evento sobrescritos en el buffer circular, cero
  nuevas lecturas, estadísticas o escrituras de medio desde el punto de
  referencia; lectura inicial máxima 18 B en ese escenario concreto.
- 136/136 pruebas Debug y 136/136 Release; cinco escenarios íntegros.
- Tamaños de objetos host: LockFlow 12120 B, StorageManager 48 B,
  PowerManager 120 B, UiState 312 B y EventLog 288 B. No hay cambios en código
  de producción ni incremento de RAM/flash por la suite; tamaño enlazado y
  márgenes de ESP32 se comprueban en CI, no se extrapolan del host.
- No se detectó una regresión funcional en los escenarios cubiertos.

## Lo que queda para la placa

El sueño profundo del simulador conserva RAM por definición; un apagado o
reinicio físico no garantiza la conservación de borradores sin persistencia.
La microSD del firmware sigue siendo de sólo lectura. No se ha implementado
ningún guardado silencioso. Tampoco se validan consumo, latencia real de wake,
GPIO, I/O de FAT/SPI, carga, batería o watchdog físico. Primera comprobación
ADV: completar arranque y autocomprobación, capturar valores reales y
repetir los casos relevantes de forma controlada, sin cambiar NVS/particiones
ni flashear automáticamente desde estas pruebas.
