# Visor de texto

En la terminal, usa `ver ruta` o `less ruta`. Funciona con rutas relativas, absolutas y entre comillas. No edita ni guarda en la microSD.

- Arriba/abajo: una línea. RePág/AvPág (Cardputer: Fn+4/Fn+5): una pantalla. Enter también avanza una pantalla.
- Izquierda/derecha: mueve la ventana horizontal de las líneas largas sin partir caracteres al final.
- `/`: abre un campo debajo del texto. Escribe una búsqueda literal y pulsa Enter. `n` busca la siguiente coincidencia hacia el final.
- Esc vuelve a la terminal (Cardputer: Fn + tecla del acento grave). Si el campo de búsqueda está abierto, la primera pulsación lo cancela y la segunda sale del visor.

Mantiene solo una pantalla y un bloque de lectura de 192 bytes; abrir o buscar no copia el archivo entero. No aplica el límite del editor o de `cat`. Un fallo de lectura o texto binario encontrado en el área recorrida muestra un aviso y no intenta escribir. El mismo visor y render de 240×135 se usan en la vista previa y el firmware interactivo.
