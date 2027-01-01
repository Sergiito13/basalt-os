# Reloj civil del sistema

El reloj civil de BasaltOS es independiente del reloj monotónico utilizado por
la suspensión, el bloqueo, el cronómetro y los límites de tiempo. No altera
el reloj del anfitrión, el reloj de ESP-IDF ni los plazos del sistema.

## Uso

Desde la Terminal desbloqueada:

    date
    fecha
    date status
    date zone canarias
    date zone madrid
    date zone utc
    date set 2027-01-01 12:00:00 confirm
    date clear confirm

El comando de ajuste exige fecha y hora UTC completas y la confirmación
literal. No acepta fechas entre 2000 y 2099 que sean inválidas ni segundos
intercalares. La pantalla muestra UTC, hora local, zona, fuente y estado de
verificación. Las zonas Canarias y Madrid usan el cambio de hora europeo
vigente (último domingo de marzo y octubre, a las 01:00 UTC); si cambia la
legislación, debe actualizarse esta regla. UTC no cambia de hora.

El reloj aparece en la pantalla de bloqueo y en la cabecera de la terminal.
En el ADV sin hora establecida no se dibuja una hora ficticia. La hora manual
avanza desde el instante de ajuste con el reloj monotónico del dispositivo;
un retroceso observado lo invalida hasta un nuevo ajuste. Windows usa
inicialmente el reloj del anfitrión como fuente de visualización y permite
ajustar exclusivamente el reloj de BasaltOS. El puente Studio permite probar
el ajuste manual con el reloj de su sesión, sin tomar la hora del host.

## Límites deliberados y seguridad

El reloj manual y la zona viven en RAM durante el arranque; el estado no se
escribe a NVS/microSD ni se presenta como persistente después de un corte
de alimentación. El dispositivo no presupone un RTC externo con batería.
Al recuperar periféricos durante el mismo arranque se conserva el estado;
el modo de recuperación no permite ajustar el reloj.

No se abre la radio, no se envían peticiones NTP ni se inicia conectividad
automática. El Inspector Wi-Fi actual mantiene el enlace en su propia sesión.
El reloj manual, la hora del host y un futuro SNTP no autenticado por sí solos
no constituyen evidencia de tiempo verificado para TLS. La siguiente fase
debe proporcionar una fuente de tiempo apropiada, verificar su procedencia y
definir el bootstrap para Enterprise, sin desactivar validación de certificados.
No se modifica la autenticación Wi-Fi ni se habilita esa fase todavía.

## Pruebas

    cmake --preset desktop-debug
    cmake --build --preset desktop-debug --parallel 2
    ctest --preset desktop-debug -R "core.system_clock|core.clock_" -V

Pruebas deterministas: fuente ausente/manual/host, confirmación, fechas
bisiestas y fuera de rango, límites, cambios estacionales, zona local,
retroceso monotónico, overflow, ausencia de autoridad TLS, presentación
y compatibilidad con proveedores antiguos. La precisión del oscilador,
el consumo y la retención del reloj en la placa siguen pendientes de
validación física. Fuente de las especificaciones de hardware:
https://docs.m5stack.com/en/core/Cardputer-Adv
