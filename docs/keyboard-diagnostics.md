# Diagnóstico avanzado de teclado (host y plan ADV)

## Diseño y alcance

El [ADR 0004](adr/0004-local-commands-and-input.md) conserva el contrato de
entrada de ambas plataformas. Se reutilizan sin cambios `Keyboard::apply`,
`Keyboard::repeat`, `position`, `drain` y `KeyboardBatch` de `input.hpp` de
ADV; `KeyRepeat` portable; `LockFlow::type/press` y las funciones de
traducción de `windows_input.hpp`. El propietario del estado de las teclas
es `Keyboard`; cada traza empieza con una instancia independiente. El bus
sintético entrega el estado y los eventos de los registros reales (2, 3, 4),
con fallo inyectado en lecturas/ack y sin I2C, placa, COM ni periféricos.
El receptor sintético registra eventos lógicos sin depender del contenido de
un menú; una prueba integrada usa el `LockFlow` real y un PIN de prueba.
No se modifican los drivers, teclados, calendarios de repetición, memoria,
flash, consumo energético, política de bloqueo o dependencias del producto.
Complementa `device.cardputer_input`, `device.cardputer_owner`,
`simulator.windows_input` y la suite de seguridad, sin repetir sus casos
unitarios. Los CTest nuevos son pruebas host, no una emulación eléctrica.

## Escenarios reproducibles

| Escenario | Muestras | Evidencia |
|---|---:|---|
| `device.keyboard_diagnostics_rollover` | 10.200 | Todas las parejas ordenadas de 51 teclas normales, dos órdenes de soltar, entrega en un lote o eventos separados; duplicados, release huérfano, nuevo tap después de soltar y ausencia de repetición. Además, lote válido de diez eventos (cinco teclas juntas) y distinción entre down repetido y down/up/down real. |
| `device.keyboard_diagnostics_modifiers` | 672 | Fn+8/Fn+9 en menú, terminal y editor, orden de pulsar y soltar; cada una de las 54 terceras teclas posibles antes/después de Fn bloquea la acción estricta. Soltar la extra no resucita un atajo. Shift no cambia retroactivamente la tecla sostenida. |
| `device.keyboard_diagnostics_repeat` | 144 | Seis acciones repetibles, cuatro pantallas, tres modos, dos orígenes (normal y cerca del wrap de uint32). Inicio e intervalo normal 400/100 ms, rápido 260/55 ms, desactivado o pantalla de prueba sin repeat. No recupera pulsaciones en ráfagas tras retrasos; cancelación por release real y cambio de pantalla. |
| `device.keyboard_diagnostics_fifo` | 444 | Fallos de cada lectura y ack para 0–10 eventos; evento inválido en cada posición, overflow inicial/tardío, bits reservados, 245 contadores fuera del rango 11–255 y error I/O durante overflow. Lote rechazado sin entrega parcial, marcadores Fn/repeat reseteados, tap y atajo nuevo válidos. |
| `device.keyboard_diagnostics_session` | 1 | `drain` con PIN sintético y duplicados, flujo real Terminal/Sesiones/quick-lock, consume teclas de la combinación todavía sostenidas hasta soltarlas y requiere reauth, borrador original intacto. |
| `simulator.keyboard_diagnostics_windows` | 2.048 | 256 códigos Win32 y ocho máscaras de modificadores para F8 exacto; correspondencia de las flechas y paginación con ADV y selección en editor. |

Total de las familias cuantificadas: 13.509 trazas/combinaciones en Windows
(11.461 sin Win32). Hay comprobaciones adicionales descritas en la tabla.
Los intervalos son valores configurados, no latencias medidas de teclado real.
Se verifica la semántica de la capa lógica; tras una presión duplicada sin
release el sistema no sabe que el contacto se soltó. Una secuencia
press/release/press válida cuenta como dos pulsaciones: el firmware no puede
inferir si es rebote eléctrico o un doble toque legítimo. Un overflow/fallo
explícito invalida el lote y limpia las teclas sostenidas; un evento perdido
silenciosamente resulta indetectable sin evidencia externa. No se añade
un debounce software arbitrario ni se promete N-key rollover físico.

```sh
cmake --preset desktop-debug
cmake --build --preset desktop-debug --parallel 1 --target basalt_keyboard_diagnostics_test
ctest --preset desktop-debug -R 'keyboard_diagnostics_' -V
```

La variante Windows se omite en Linux; los cinco casos ADV lógicos siguen
siendo portables. CTest mantiene hasta 30 s por escenario. La suite recogida
por CI ya incluye los sanitizadores existentes, sin añadir dependencia o
alterar umbrales de cobertura.

## Calibración física cuando llegue la Cardputer ADV

Usar solo un firmware de prueba ya aprobado, y el diagnóstico de teclado
existente (`Ajustes` → `Prueba de teclas`) o `Monitor` → autocomprobación
manual. Introducir exclusivamente texto de prueba y no operaciones de
escritura/borrado. Primero verificar los resultados a pantalla y que la
placa responde, no modificar los tiempos o controladores a ciegas.

| Paso | Prueba manual | Criterio observable | Estado/resultado |
|---|---|---|---|
| ADV-K01 | Arranque, diagnóstico de pantalla/teclado, identificación de hardware | Sin fallo del controlador; registrar versión de firmware y modelo. TCA8418: dirección 0x34, matriz 7×8, 100 kHz según configuración actual. | Pendiente |
| ADV-K02 | Una pulsación/soltado por tecla física, recorrer las 56 posiciones | Teclas ordinarias visibles en contador/última tecla; Fn/Shift y modificadores se validan por efecto, no exigir caracteres de un modificador. Anotar teclas sin respuesta o inesperadas. | Pendiente |
| ADV-K03 | Pares de letras, invertir orden de presión y release; repetir con tres teclas y con teclas de una misma fila/columna | Dos/tres eventos esperados cuando el controlador los entregue; ninguna tecla ajena. Anotar combinaciones con ghosting o rollover limitado. | Pendiente |
| ADV-K04 | Fn+flechas, Fn+8 y Fn+9; orden inverso y tercera tecla adicional, Shift y acentos en editor de prueba | Acción exacta, sin activación accidental de sesiones o bloqueo. Verificar que teclas sostenidas al bloquear no escriben PIN. | Pendiente |
| ADV-K05 | Mantener una flecha 2 s en normal, rápido y desactivado, soltar; repetir cambiando pantalla | Inicio/intervalo coherentes con política, sin ráfagas ni movimiento posterior. El diagnóstico no debe repetir artificialmente. Registrar tiempos observados solo con cronometraje real suficientemente preciso. | Pendiente |
| ADV-K06 | 20 taps lentos y 20 rápidos bien diferenciados, con pausa; observar contador y última tecla | Registrar número esperado/observado, pulsaciones duplicadas/perdidas y condiciones de prueba. Si aparece anomalía, repetir tres veces antes de atribuirla al contacto/controlador. | Pendiente |
| ADV-K07 | Inactividad de pantalla y despertar con tecla normal o combinación | Verificar LCD y política `DisplayIdle`; distinguir pantalla oscura de sueño profundo. La primera combinación consumida no activa acciones privadas. No habilitar wake de deep/light sleep físico. | Pendiente |
| ADV-K08 | Windows preview, cambio de foco, AltGr, Ctrl/Shift, liberación de flechas y F8/F9 | Repetición se detiene al perder el foco; AltGr no se trata como Ctrl aislado. Esta prueba usa el bucle real Win32, no el traductor puro. | Pendiente |

Registro propuesto para cada prueba: fecha, firmware/commit, versión de placa,
modo de teclado, combinación y orden, pulsaciones esperadas/observadas,
repeticiones inesperadas, pérdidas, resultado, si se reproduce, evidencia y
comentarios. Medir latencia eléctrica o latencia de primera tecla necesitará
instrumentación con reloj de referencia y consentimiento para una build
experimental; no confundir tiempo de LCD/host con el valor físico. Si se
observa un problema I2C, revisar ACK/overflow y recuperación en la placa
antes de cambiar temporización. No simular telemetría ni activar GPIO, COM,
flash o NVS para esta fase.
## Validación local, 2026-12-29

- Base develop 25bd196: 156 pruebas existentes. En Windows, Clang 23.1.7,
  Debug 162/162 y Release 162/162; seis escenarios nuevos correctos. La
  regresión Release con CTest secuencial tardó 8,36 s en este equipo.
- Métricas 2/2, arquitectura 6/6 y grafo correctos; diff limpio. Ninguna
  modificación en producción ni presupuestos.
- Compilación con un solo trabajo, sin instalar dependencias. Memoria física
  disponible observada con el contador Windows durante este trabajo:
  1.754–1.833 MiB; no es una medida de recursos de BasaltOS.
- No se reprodujeron entregas parciales, duplicados ni holds fantasma en
  estas trazas. Los sanitizadores existentes de Linux serán verificados por
  CI; no se ha repetido una compilación instrumentada local por la presión
  de RAM. Las ocho pruebas manuales y la calibración real permanecen pendientes.
