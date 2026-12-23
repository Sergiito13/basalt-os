# ADR 0002 · Orden de compilación y proyección de sesión

Decisión adoptada en REF-002 y REF-003. Complementa el [ADR 0001](0001-portable-core.md).

## Manifiesto de core

Las cantidades corresponden a REF-002. Véase el [ADR 0003](0003-text-and-dispatch.md)
para los cambios posteriores en el reparto de fuentes.

Desktop y ADV usaban listas parciales en tres CMakeLists. El registro de
`lock_flow.cpp` pertenecía a la raíz desktop. Ahora `core/sources.cmake`
declara cada ruta una sola vez y conserva la composición por destino.

- Desktop enlaza los 13 fuentes de core tanto con UI como sin ella. Solo el
  destino `basalt_core` recibe `BASALT_VERSION` desde la raíz.
- ADV parte de seis fuentes comunes a los tres perfiles. Smoke termina ahí.
  Interactive y diagnostics intercalan el proveedor de inspección, el
  manifiesto de render y seis fuentes de sesión. El adaptador sigue
  controlando batería, SDK, opciones y la versión de la descripción de IDF.

Una lista ordenada automáticamente perdería la posición original de los
objetos y podría añadir código a smoke. El test `build.source_manifest` lee
la propiedad real del destino y captura el argumento SRCS de la llamada
a `idf_component_register` de las tres variantes. Comprueba existencia y
orden de rutas normalizadas contra la referencia anterior a la extracción.
No invoca el SDK ni valida el enlace de ADV. Si cambia un perfil, revisar las
expectativas junto con las imágenes de CI.

## Estado para renderizar

Las dos proyecciones repetían el mapeo de pantallas, ajustes y referencias
a la sesión. `basalt/session_ui.hpp` pertenece a UI porque conoce tanto
`LockFlow` como `UiState`. Mantiene el switch explícito entre enums para no
acoplar su orden numérico. El núcleo sigue sin conocer al renderizador.

`session_ui_state` devuelve un valor sin reservas dinámicas ni caché. Los
punteros a modelos son prestados. Crear el estado, decorarlo y consumirlo
antes de mutar o cerrar la sesión. No retenerlo en callbacks. Se consulta
la versión solo en información y se exponen los datos de diagnóstico de red
solo en su pantalla. Cada adaptador conserva su política.

| Dato | Preview y puente | ADV |
| --- | --- | --- |
| Reloj, arte y avisos | Valores de muestra y arte solicitado. Indicadores demo según pantalla | Sin reloj demo. Cursor y aviso prestados por la sesión, teclado físico |
| Brillo | Valor efectivo en píxeles y preferencia de ajustes | PWM externo y preferencia solo en ajustes |
| Modelos de herramientas | Solo la herramienta visible | Referencias disponibles desde el inicio |
| Tarjeta | Consulta de disponibilidad al mostrar información | El bucle añade estado de montaje sin consultar SD desde la proyección |

Existe un único punto de llamada por adaptador. Se pide expansión en línea
cuando el compilador admite el atributo. Sin ella, Clang x86_64 con `-Os`
emitía otra llamada y un marco adicional. No cambia el layout de `UiState`.
Revalidar esta decisión con el mapa y la pila de ADV antes de integrar.
No se añade una jerarquía virtual ni se traslada la política de demo a core.

## Utilidades de rutas descartadas en este bloque

En `card.cpp` el padre de la entrada `/sd` es `/`. El ayudante de
`sim_card.cpp` corta justo antes de la última barra y trabaja con hijos de
`/sd/`. Extrapolarlo al punto de montaje devolvería una vista vacía.
Además, `ShellSearch::find` salta un hijo demasiado largo y avanza el cursor,
mientras `ShellTools::tree_step` falla con `too_long` y mantiene offsets de
recorrido. Continuar usando `Card::Path` y sus límites. Antes de compartir
el ensamblado de rutas harían falta casos de raíz, longitud exacta, exceso,
terminación, profundidad y conservación de cada cursor tras error.
