# Seguridad de sesión en simulador

## Alcance y diseño

Complemento adversarial a `core.fuzz_*`, `core.lock_dispatch`,
`core.integrated_*`, `ui.session_projection`, `ui.text_editor_v2` y las pruebas
por comando. Los casos existentes caracterizan funcionalidades; estas pruebas
contrastan respuestas sin autenticación, efectos secundarios y privacidad
visual ante propietarios privados distintos. Se ejercitan los puntos de
entrada `LockFlow::type/press/poll_*`, `session_ui_state` mediante los adaptadores
reales Windows y ADV (`runtime_snapshot.cpp`), `render_row` RGB565 y
`ResourceMonitor::copy_report`. `LastGoodSettingsStore`, `SimCard`,
`PowerManager` y los componentes reales conservan la propiedad de su estado.
Los datos de prueba (incluidos PIN y direcciones de documentación) son
sintéticos; las interfaces de credenciales, ajustes, historial, red y SSH
contabilizan sus llamadas sin tocar credenciales, disco o servicios reales.
El callback de reinicio solo incrementa un contador. No hay nuevas
interfaces, dependencias, cambios de firmware ni consumo de memoria/flash,
latencia, actividad de red o E/S en el sistema producido.

## Casos y garantías comprobadas

| CTest `core.session_security_*` | Qué se verifica |
|---|---|
| `privacy` | Dos sesiones con salida de terminal distinta, documentos privados, visor y valores de PIN diferentes de igual longitud. La pantalla bloqueada no tiene diferencias RGB565 entre ambas; las proyecciones de preview solo enlazan el modelo activo. Las filas reales ADV tampoco filtran estos datos. La extracción bloqueada invalida el visor sin lectura adicional. Apagado limpia contenido del editor e historial y produce pantalla negra. |
| `actions` | Borrado de archivo, reinicio, apagado, expulsión y cambio de credencial no se autorizan con comandos o teclas mientras está bloqueado. El evento de confirmación en el límite exacto de autolock no ejecuta la expulsión. El cambio de clave interrumpido limpia la entrada; una clave anterior incorrecta no cambia la credencial. |
| `recovery` | Safe boot, recuperación de respaldo válido y corrupción de ambas ranuras requieren una autenticación nueva. El reset de ajustes pendiente no se escribe al bloquear/cancelar. No se permite el control de almacenamiento mientras continúa el estado degradado de configuración. |
| `parked-wake` | Borradores y resultados de app diferentes, sesiones aparcadas, suspensión del propietario de app al bloquear, fallo RAM y reemplazo de medio; pantalla negra durante suspensión y primer evento de wake consumido sin PIN. Solo se vuelve al borrador tras PIN válido, sin posibilidad de guardar al medio reemplazado. Cancelar app requiere sesión autenticada. |
| `tasks-report` | Lock cancela SSH, búsqueda e integridad pendientes, detiene el polling de ping y permite reauth antes de continuar. Ni argumentos privados ni una cadena de versión sintética con rutas/IP pasan al historial persistente o informe. El informe no se puede copiar una vez bloqueado. |

Cada ataque reproduce los 38 atajos/teclas (incluidas confirmación, sesiones,
historial, acciones de editor y navegación) cuatro veces, y siete comandos
como entradas PIN inválidas por tanda, junto con llamadas a todos los
polls del núcleo y un intento de abrir los ajustes de seguridad/copiar informe.
En conjunto, 27 ataques, 4.104 eventos de tecla y 756 intentos de comando como
PIN erróneo, con cero llamadas no autorizadas a los proveedores. Se comparan
las 135 filas completas de 240 píxeles RGB565, con canarios, entre dos sesiones
con contenidos privados diferentes. Se comprueba también apagado del modelo.

## Límites deliberados

- El modelo de amenaza es una persona que usa el teclado y observa la pantalla
  o las salidas explícitas del sistema. Esto no es una auditoría de criptografía
  de credenciales, ni de fuerza bruta, ni de temporización, lectura de RAM,
  extracción física, depuración o firmware malicioso. La pantalla oculta
  contenido privado; las estructuras internas prestadas a la función de render
  ADV pueden contener modelos conservados para recuperar sesión.
- No se cambia el comportamiento de retomar el trabajo autenticado. Algunos
  diálogos de shell, a diferencia de la expulsión y cambio de PIN, permanecen
  pendientes al bloquear; sus acciones no se ejecutan sin reauth y confirmación
  posterior. El documento se conserva deliberadamente en RAM hasta salir o
  apagar. Ping queda pausado en el núcleo mientras está bloqueado, no se
  certifica que un paquete ya enviado sea retirado de la red.
- Los ajustes de fábrica aplicados cuando ambas copias están corruptas no
  habilitan el bloqueo rápido ni autolock. Se verifica el bloqueo manual real
  desde menú o comando en ese caso, sin relajar autenticación.
- El contrato de wake reproduce el orden de entrada de la preview (autolock,
  decisión energética, consumo del primer evento) y no valida GPIO/sueño
  profundo físico. No se accede a NVS, COM, placa, firmware, red ni PIN real.

## Ejecución reproducible

```sh
cmake --preset desktop-debug
cmake --build --preset desktop-debug --parallel 2 --target basalt_session_security_test
ctest --preset desktop-debug -R '^core.session_security_' -V
```

La variante instrumentada (ASan+UBSan) ejecuta las mismas pruebas con las
opciones de calidad existentes. Linux sin UI omite esta suite de render de
manera explícita al no existir basalt_pixel_ui. CTest mantiene timeout de
30 s por escenario. No se modifican baselines ni tests anteriores.
## Validación local, 2026-12-29

- Base develop 2b0933e: 151 pruebas; Windows Clang 23.1.7, Debug 156/156 y
  Release 156/156. Todos los cinco casos nuevos pasan en ambas configuraciones.
- ASan+UBSan y avisos de revisión activados en el perfil focal
  `build/security-sanitized`: 5/5, 0,23 s de CTest, sin diagnósticos de los
  sanitizadores; avisos anteriores de producción conservados.
- Métricas 2/2, arquitectura 6/6 y grafo de dependencias correctos.
  Sin cambios de presupuesto, de fuentes de producción o de baselines.
- No se reprodujeron bypass, fugas en el render ni acciones no autorizadas
  en los escenarios definidos. CI remota y validación física siguen pendientes.
