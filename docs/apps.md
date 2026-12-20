# Apps en BasaltOS

Desde el menú principal, abre **Apps**. La cuadrícula muestra únicamente las aplicaciones incluidas en el firmware. Hay cuatro tarjetas visibles y una barra lateral cuando quedan más filas. La selección usa el borde naranja; los colores de cada icono permanecen intactos.

| Acción | Simulador | Cardputer ADV |
| --- | --- | --- |
| Moverse en la cuadrícula | Flechas | Fn + flechas impresas |
| Abrir o confirmar | Enter | Enter |
| Limpiar el campo de Subredes | F2 | Fn + 2 |
| Volver | Esc | Fn + tecla de acento grave |

Incluye **Calculadora** (operaciones enteras), **Cronómetro** (inicio, pausa y puesta a cero), **Conversor** (Celsius y Fahrenheit, a un decimal truncado), **Monitor** (recursos), **Red** (diagnóstico pasivo) y **Subredes** (cálculo IPv4 sin conexión). El cronómetro usa el reloj monotónico y se reinicia al salir de su pantalla. Monitor y Red reutilizan los paneles existentes; Esc vuelve a Apps cuando se abrieron desde ahí. El contenido de Red depende de los proveedores disponibles en cada plataforma.

## Subredes

Abre la tarjeta **Subredes**. El campo empieza vacío y el ejemplo gris no se inserta en él. Escribe una IP y su prefijo, por ejemplo `192.168.10.37/27`, y pulsa **OK**. Aparecen máscara `255.255.255.224`, red `192.168.10.32`, broadcast `192.168.10.63` y rango `192.168.10.33` a `192.168.10.62` (30 IPs útiles). Editar o limpiar la IP descarta el resultado anterior.

Un prefijo `/31` muestra dos extremos para un enlace punto a punto y `/32` una sola dirección; ninguno muestra broadcast. El rango es matemático: no indica qué direcciones están libres o reservadas. No necesita Wi-Fi ni microSD.

Solo se muestran las apps incluidas en el firmware. No hay instalador ni catálogo de terceros.
