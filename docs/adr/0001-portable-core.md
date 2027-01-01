# ADR 0001 · Límites del C++ compartido

Estado adoptado en REF-001. Alcance de compilación y revisión de fuentes.

## Contexto

Desktop y ESP-IDF enlazan el mismo núcleo y renderizador. Los adaptadores
componen sesiones, SDK y recursos con vidas diferentes. El árbol de partida
no contiene ciclos de inclusión detectados. Hay dos proyecciones de pantalla
con datos prestados y políticas distintas.

## Decisión

Mantener las direcciones de [arquitectura](../architecture.md). Una necesidad
de plataforma se expresa con valores o contratos mínimos en el módulo que los
consume. El adaptador posee los recursos y garantiza la vida del proveedor.
Exponer una operación por valor, referencia o callback acotado cuando baste.
Introducir polimorfismo solo ante una variación real con contrato probado.

Comprobar el grafo textual en host con Python estándar, sin alterar el enlace.
En core y UI revisar explícitamente nuevas cabeceras estándar en `PORTABLE`.
La cabecera estándar C++17 <cmath> se usa exclusivamente para la inclinación estimada del BMI270 (atan2, sqrt, lround), calculada una vez por muestra; sin dependencia externa, sin aritmética de punto flotante en el render. Builds host y ESP-IDF verifican su disponibilidad; no se presume la exactitud física del sensor.
Solo el interior de UI importa el recurso Teide generado. Mantener el SDK en
su plataforma y las dependencias de prueba fuera del producto.

## Alternativas y consecuencias

Instrumentar el compilador por destino mejoraría la resolución de includes,
pero exigiría preparar ambos SDK para esta comprobación temprana. Una capa
virtual para cada periférico añadiría contratos y posibles costes sin una
segunda implementación demostrada. El análisis léxico es barato y conservador.
Incluye ramas condicionales y no modela llamadas ni ownership. Un nuevo módulo,
proveedor externo o excepción requiere revisar el mapa, este ADR o un sucesor,
la regla y sus pruebas. Los builds reales siguen siendo necesarios.
