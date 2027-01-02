# Informe de soporte local

Desde la Terminal autenticada ejecuta **monitor** (también se accede por el
Monitor del sistema). En la primera página pulsa **F1** en Windows o **Fn+1**
en ADV. Aparece un informe paginado de cuatro páginas de siete filas. Flechas
arriba/abajo, izquierda/derecha y OK permiten avanzar/retroceder; ESC o Fn+tecla
de retorno vuelve al Monitor. El bloqueo normal o rápido y el apagado cierran
el informe. No se puede activar desde la pantalla bloqueada.

El informe reutiliza la última muestra disponible del Monitor. No solicita otra
muestra al abrirlo ni al pasar páginas y pausa el sondeo del Monitor mientras se
visualiza. Los estados de capacidades y agregados del registro consultan las
observaciones RAM ya existentes; pueden cambiar al navegar en función de
sucesos del sistema. El informe no retiene un duplicado de los datos ni
atribuye medidas físicas a una sesión SIM.

Contenido permitido:

- Versión de firmware observada de formato numérico X.Y.Z (con v opcional),
  modo SIM/ADV, inicio y último reset cuando siguen en el registro acotado.
  Cualquier texto de versión no canónico se omite como N/D.
- Heap interno total/libre/mínimo, mayor bloque y pila mínima, solo para ADV.
  Valores incoherentes, ausentes y medidas de RAM de host no son lecturas ADV.
  Cero es un valor crítico válido cuando se ha medido.
- Flash libre estimada en KiB y estado del diagnóstico existente; nunca se
  inventa capacidad, tamaño o reserva. Estados de integridad de ajustes/NVS,
  sin el contenido de esos registros.
- Estados tipados de LCD, teclado, microSD, batería, Wi-Fi, Bluetooth y audio;
  no se prueba su funcionamiento por abrir el informe. N/D significa que no
  hay evidencia utilizable, no un OK.
- Solo recuentos de info/aviso/error dentro de la ventana RAM del registro y
  eventos perdidos por sobrescritura, no mensajes, marcas temporales ni
  detalles de tareas. La ausencia de eventos de inicio/reset retenidos es N/D.

No se incluyen PIN, comandos, historial, rutas, IP, SSID, MAC, credenciales,
contenido de archivos, datos personales ni texto suministrado por proveedores.
No se transmite el informe ni se escribe SD o NVS al abrirlo, y no se inicia una prueba de periféricos. El informe es texto RAM por defecto, sin portapapeles/archivo físico automático. En ADV se puede solicitar un archivo DIAG numerado solo con una autorización explícita de Informe (30 s) y Fn+2 en el informe (véase [microSD segura](sd-safe-write.md)). La API explícita ResourceMonitor::copy_report requiere el informe
abierto y un buffer de al menos report_capacity (1065 bytes incluido NUL); si
no hay informe o capacidad suficiente devuelve false y un string vacío.
El exportador controlado utiliza esa misma API solo tras la acción explícita, sin introducir transporte o almacenamiento implícito.

La vista y la copia reutilizan el mismo formateador por fila de 37 caracteres,
sin asignación dinámica. Se mantiene el límite previo de ResourceMonitor de
480 bytes y LockFlow menor de 12288 bytes medidos en host; estos tamaños no
son mediciones de heap o pila física. Los presupuestos de firmware, rendimiento
del LCD/teclado, valores reales de heap/pila/flash y medios siguen pendientes
de CI y validación en la Cardputer ADV.

Prueba reproducible, después de compilar el preset:

~~~sh
ctest --preset desktop-debug -R '^core[.]integrated_support-report$' -V
ctest --preset desktop-release -R '^core[.]integrated_support-report$' -V
~~~

El caso entra por el comando terminal real, comprueba los cuatro límites de
página, ausencia de nuevas lecturas, cero escrituras, bloqueo y cierre,
versión malformada y datos privados de ejemplo, SIM y ADV sintético,
incoherencia de recursos, flash y periféricos, recuentos con sobrescritura
y guardas de cada fila RGB565. El ejecutable de prueba admite opcionalmente
un nombre PPM para capturar únicamente el renderer de una sesión SIM
sintética; esa salida es del test de host, nunca del sistema operativo.
