# Copia anterior de ajustes (simulador)

Se reutiliza el contrato SettingsStore de 25 bytes, su decodificador v1-v12
y el flujo Recuperacion tras PIN. LastGoodSettingsStore actua entre el flujo
y dos proveedores independientes. No introduce dependencias ni memoria
dinamica: dos referencias y registros temporales acotados de 25 bytes.
El adaptador Windows usa la sustitucion atomica ya probada de WindowsHistoryStore,
en archivos exclusivos preview-settings.bin y preview-settings-last-good.bin.
No accede a credenciales, historial ni microSD.

La lectura valida primero el primario. Si falta, falla o no decodifica, intenta
la copia anterior. Diferencia esos tres casos en el contrato de lectura.
En Recuperacion se informa de copia en RAM, no de escritura correcta. F2 y OK
tras PIN confirman la restauracion; ESC cancela. El modo seguro conserva su
overlay temporal, sin escribir, y revela la recuperacion al salir con F1.
Con ambos registros invalidos se conserva el comportamiento anterior. Si el primario falta pero existe una copia ilegible o invalida se informa del fallo, no de un primer arranque.
El arranque nunca crea ni repara archivos. Si se cancela la restauracion, reiniciar permite volver a solicitarla; el guardado normal y Favoritos no pueden reemplazar silenciosamente el registro durante la recuperacion.

Al guardar un cambio normal, se copia primero el primario valido a la segunda
ranura y se comprueba por relectura, despues se escribe y verifica el nuevo
primario. Si el primer paso falla no se toca el primario. Si el segundo falla
queda la copia anterior; nunca se rota desde un registro corrupto. Se preserva
la codificacion antigua en la ranura de respaldo. Un fallo de verificacion
puede representar un guardado de resultado incierto; se vuelve a leer al
reiniciar, sin reintentos automaticos. No hay escritura por lectura ni polling.

La plataforma real conserva exactamente su almacen NVS actual. El adaptador
dual es portable, pero habilitarlo en ADV requiere decidir las dos claves,
medir latencia/desgaste/energia y probar cortes fisicos de alimentacion con
NVS, incluida la recuperacion de versiones antiguas. No es una garantia de
durabilidad frente a fallos del sistema de archivos o de alimentacion.
