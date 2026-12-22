# Estabilidad y resistencia a fallos - fase 2

Las pruebas de host usan el mismo LockFlow, Shell, FileViewer, TextEditor,
Monitor y aplicaciones que compila el firmware. No usan hardware, red,
archivos personales ni credenciales reales. El reloj y la microSD son
proveedores sintéticos; no hay esperas reales ni azar.

- `core.stability_locked_media` reproduce la retirada y reinserción de la
  microSD mientras está bloqueado un editor con cambios, un visor o el
  explorador. La retirada invalida las referencias y las confirmaciones de
  guardado incluso durante el bloqueo. Se conserva el borrador en RAM, nunca
  se escribe en la tarjeta de reemplazo, y solo el PIN correcto permite
  volver a la sesión. El explorador descarta su vista antigua y recarga
  después del desbloqueo; sin cambio de medio conserva la vista.
- `core.stability_soak` ejecuta 256 ciclos deterministas mezclando conteos
  cancelados, bloqueo, lectura fallida y recuperación, monitor con muestras
  normales/críticas/ausentes, escrituras de ajustes rechazadas, calculadora
  y pérdida del reloj del cronómetro. Comprueba el propietario de la app,
  que no quedan tareas activas ni lecturas/sondeos fuera de la vista, que
  las solicitudes de lectura se mantienen acotadas y que el apagado
  lógico deja el sistema inerte.

Ejecutar tras compilar el host:

```sh
ctest --test-dir build/stability-debug -R '^core.stability_' --output-on-failure
```

Ambas pruebas forman parte de CTest con un límite de 20 segundos por caso.
El estrés comprueba invariantes lógicas, no es un ensayo de horas de uso
físico, medición de fugas de heap ESP-IDF ni agotamiento real de la RAM. La
presión de memoria se simula por muestras del monitor, no mediante reservas
dinámicas. La comprobación de margen flash de fase 1 sigue vigente; medir
heap, pila, batería y hardware real antes de validar uso prolongado.
