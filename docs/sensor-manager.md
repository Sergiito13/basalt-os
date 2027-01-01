# Gestor de sensores ADV (fase inicial)

## Diseño previo y ficha de cambio

- Ubicación: Apps > Monitor > página de hardware > F3/Fn+3 IMU (Tab en Studio). También desde el monitor de terminal, no desde modo seguro/recuperación. Reutiliza Monitor, navegación, reloj monotónico, render RGB565 y el I2C del teclado. El propietario del monitor sigue siendo el mismo; no se añade un ID persistente.
- Pantalla separada con fuente SIMULADO/ADV, seis ejes, inclinación aproximada pitch/roll por gravedad y estado de lectura, sin brújula, orientación absoluta, calibración (incluida compensación cruzada del giro) o almacenamiento. Los valores son lecturas no calibradas. No se mide en segundo plano: OK empieza sesión de máximo 30 s, OK detiene; Escape/bloqueo/reinicio/fallo cierra y limpia la última muestra. La inclinación no se muestra si la aceleración no se aproxima a 1g; es estimación, no fusión sensorial.
- Alternativas: nueva AppId requeriría modificar catálogo, preferencias y navegación global; un servicio global mantendría sensor activo innecesariamente. Se elige herramienta de Monitor, provider inyectado y RAM externa acotada. Agrupar referencias a periféricos opcionales mantiene el presupuesto de LockFlow; no modificar presupuestos ni render previos cuando la herramienta no está registrada.
- Hardware: BMI270 (G8/G9 compartidos, no nuevo bus). Identidad 0x24 antes de escribir en 0x69/0x68; configuración Max FIFO Bosch de 328 bytes con BSD-3-Clause y SHA-256 e17bf316de8139afa8f9b27cd3520845c7809fb418cdd3f8439dcdcdea683ffe. No se importa el SDK completo, ni nuevos paquetes, ni configuración de interrupciones/FIFO. ODR 25 Hz, rango acc ±4g y gyro ±500 grados/s; muestra UI hasta 4 Hz. Inicio por pasos, transacciones acotadas, dispositivo hijo separado, cierre previo al bus, fallo visible y reintento de apagado verificado con identidad; un hijo retirado no equivale a apagado confirmado; sin escaneo I2C general.
- Requisitos: C++17 portable; el driver ESP-IDF queda fuera del perfil smoke. No asignaciones adicionales en el núcleo; coste de pila por fila acotado y sin framebuffer adicional; inicialización en pasos de 32 bytes, lectura de 12 bytes. RAM, flash y compatibilidad real de ESP-IDF se verifican en build/CI, corriente y exactitud de inclinación pendientes de placa física.
- Pruebas: contrato de escalado/decodificación, inclinación, inicio sin I/O hasta OK, cadencia, fallos, timeout, rollback de reloj, cancelación y bloqueo; navegación y RGB565 real; manifest, presupuesto y suites existentes.

Fuentes primarias:
- https://docs.m5stack.com/en/core/Cardputer-Adv
- https://www.bosch-sensortec.com/media/boschsensortec/downloads/datasheets/bst-bmi270-ds000.PDF
- https://www.bosch-sensortec.com/media/boschsensortec/downloads/application_notes_1/bst-bmi270-an001.pdf
- https://github.com/boschsensortec/BMI270_SensorAPI/blob/d270cdee303b2ed9ea4c43fb7064da8ded8a48b4/bmi270_maximum_fifo.c

Nota legal: la licencia BSD-3-Clause completa se conserva en el encabezado del archivo `firmware/cardputer-adv/main/bmi270_config.hpp` y debe acompañar las futuras distribuciones binarias; también en `docs/licenses/BMI270-config.txt`.

Ejecución física: pendiente de Cardputer ADV. Las capturas del simulador son datos sintéticos, no medidas.

## Evidencia local y pendientes
- Windows LLVM-MinGW: 182/182 Debug y 182/182 Release, controles de arquitectura 2/2 + 6/6, manifest de perfiles correcto. La prueba de bus sintético ejecuta el controlador real y valida identificación, bloque de configuración, muestras, fallos y reintento de apagado; no sustituye al SDK ni a la placa.
- RGB565 de la aplicación y del puente nativo BSF1 (22 frames); la pantalla se abre sin iniciar lectura y las muestras son DEMO. LockFlow 12.272 B (antes 12.280), UiState 360 B, SensorManager 72 B y registro AuxiliaryControls 24 B en el host de 64 bits. Sin ampliar presupuestos.
- Revisión independiente: mantener incertidumbre de apagado hasta escribir ambos registros con identidad verificada; liberar el hijo cuando sea posible sin impedir teclado; antes de reabrir el bus, completar retirada. Licencia BSD copiada en documentación. Hallazgos corregidos; validación física/consumo y compilación ADV en CI pendientes antes de integración.