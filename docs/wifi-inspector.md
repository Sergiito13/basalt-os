# Inspector Wi-Fi (Cardputer ADV)

Desde **Apps → Red**, pulsa **Fn+2 (Wi-Fi)**. En el simulador de Windows
usa **F2**: los datos de esa vista son ficticios y se marcan como **DEMO**.
El inspector es independiente del diagnóstico de IP/DNS y no se conecta a redes.

- **Redes:** usa las flechas verticales para elegir un punto de acceso. **OK**
  mide la señal de ese punto; **Fn+2** abre Canales. El barrido es pasivo,
  de 2,4 GHz y está sujeto a los canales permitidos por el controlador.
  Se conservan en memoria hasta 24 resultados y se muestra el tipo de
  seguridad anunciado.
- **Cobertura:** se vuelve a escanear solo el canal del punto seleccionado
  con una pausa de dos segundos entre escaneos. No es una lectura
  continua. No mezcla repetidores con el mismo nombre: sigue su BSSID.
  Si el punto deja de aparecer, muestra **Sin señal** y se interrumpe la
  curva. **OK** pausa/reanuda; **Fn+2** reinicia las últimas 32 lecturas.
- **Canales:** abre en el canal de la red elegida. Con **Fn+← / Fn+→** en
  Cardputer (flechas en el simulador) puedes recorrer la gráfica;
  **OK** hace otro barrido. Las barras son un índice relativo calculado
  de los canales vecinos y la potencia de los puntos visibles. No
  representan porcentaje de tiempo ocupado, ni saturación, ni miden
  fuentes no Wi-Fi. Un canal sin barra no se garantiza libre.
- **Ocupación:** si el punto seleccionado anuncia el campo BSS Load en
  una baliza, el porcentaje es la fracción de tiempo que **ese punto**
  detecta ocupado su canal. Si no anuncia el dato, o estás mirando otro
  canal, se muestra **No disponible**. No se calcula un porcentaje a partir
  de RSSI, ni se usa el porcentaje de un canal para rellenar otro.
- **Volver:** **Fn+`** vuelve a la lista, y desde allí al diagnóstico.
  No cambia el canal de tu router, no pide clave y no guarda datos en SD.

El firmware no inicia Wi-Fi al arrancar. La radio se utiliza en un trabajo
acotado fuera del bucle de teclado y se apaga al acabar el escaneo. Al salir,
se descarta el resultado pendiente y no se programan nuevos barridos. No
registra tramas ni analiza tráfico; solo lee el dato público opcional de
las balizas y usa el escaneo estándar del SDK. Esta función no ofrece
conexión, inyección, ataques ni pruebas de Internet.

## Prueba física pendiente

En un ADV con dos puntos propios de 2,4 GHz (idealmente con el mismo SSID),
verifica selección, nombres, canal y RSSI. Aléjate, pausa, vuelve y confirma
que el teclado sigue respondiendo. Prueba un punto que anuncie BSS Load y otro
que no; compara con el dato de ese punto y cambia de canal sin arrastrar su
porcentaje. Repite abrir/salir del inspector y comprueba la memoria libre
desde el Monitor del sistema. No se requiere clave ni flasheo desde esta función.
