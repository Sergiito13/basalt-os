# Requisitos de aplicaciones

## Ficha previa

1. Reutilizar `InstalledApp` (catálogo), `LockFlow::launch_selected_app` (entrada),
   `SystemControls::documents_allowed`, `HardwareCapabilities`, `DegradedMode`
   y los diagnósticos existentes. Las pruebas existentes de ciclo de vida,
   capacidades, modo degradado y estabilidad caracterizan sus entradas.
2. El catálogo declara solo dependencias reales: reloj monotónico del cronómetro;
   Wi-Fi opcional de Red (diagnóstico pasivo sin necesidad de conexión);
   las otras utilities no necesitan periféricos. Archivos, Editor y Visor
   comparten los requisitos ya vigentes de SD y RAM. No hay app de audio:
   no inventar dependencia, prueba de hardware ni permiso.
3. Política portable de solo lectura y sin estado nuevo, en core. La UI
   recibe únicamente el resultado pequeño por valor desde LockFlow. No
   duplica la política ni modifica modelos propios.
4. Unknown/pending no se convierten en fallo. Estado simulado no equivale
   a medición física. La degradación previa conserva exactamente su histéresis.
   Un cronómetro sin reloj conserva la entrada de recuperación existente,
   nunca arranca su contador. Una app abierta no pierde trabajo al degradarse.
5. Sin SDK, dependencias externas, persistencia, modificaciones de perfiles ni
   protocolos, tareas o I/O nuevos. El mismo código aplica en host y ADV.
6. Coste esperado: un byte de declaración por app (posible padding),
   resultados efímeros pequeños, sin heap ni sondeos. Comparar tamaños
   de LockFlow, Monitor y UiState y ejecutar los presupuestos vigentes.
7. Probar todos los estados de capacidad, recuperación de SD/RAM, reloj,
   Red sin Wi-Fi, PIN, editor/visor/archivos desde terminal y menú, y
   el resultado proyectado al renderer. Mantener digests existentes.
8. Seguir los límites de arquitectura y ADR 0007; esto no es sandboxing,
   no sustituye Card, bloqueo, supervisor, sesión, ni validación de hardware.

## Comportamiento

- Seleccionar Cronómetro sin proveedor de reloj muestra el motivo; OK
  mantiene la recuperación habitual. Cuando se registra el reloj vuelve
  a poder iniciar sin cambios de configuración.
- Red informa del estado opcional de Wi-Fi: no tiene que estar conectado y
  sigue accesible. No se inicia otro escaneo.
- El menú Archivos muestra el motivo si SD/RAM no permite abrir una
  sesión nueva. Ante estado desconocido, pendiente o simulado, indica
  esa evidencia sin inventar una medición. La autorización anterior y la
  vida de sesiones aparcadas permanecen intactas.
- `open archivos`, `edit` y `less` usan exactamente la misma decisión
  que el menú, con motivo específico en el terminal. No se cierran
  trabajos existentes ni se escribe la tarjeta para verificar requisitos.
- Calculadora, Conversor, Subredes, Monitor y Terminal siguen disponibles
  sin red, audio, tarjeta o memoria medida. Las restricciones ya
  existentes de cada operación siguen siendo responsabilidad de su dueño.

Hardware físico: no medido en esta etapa. Los mensajes de SIM/N/D son
evidencia de simulación o ausencia de medición, no garantías de capacidad.
