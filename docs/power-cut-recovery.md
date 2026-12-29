# Pruebas de interrupción de alimentación (simulador)

## Diseño y alcance

Complemento del ensayo de CRC/settings, fuzzing, recuperación de arranque y
`core.integrated_checkpoint`. No vuelve a comprobar todos los bits de CRC ni
repite el ensayo de escritura partida de un único registro: prueba la
secuencia completa de guardado y de restauración, con dos transacciones
consecutivas y reconstrucción del propietario de estado tras cada una.
La base es develop `8008097`, posterior a las pruebas de reloj/temporizadores.
Se reutilizan los puntos de entrada `LockFlow::press/type/load_settings`,
`LastGoodSettingsStore::read/write`, `PreviewPower::save/checkpoint/load`, y los
adaptadores reales `WindowsSettingsStore`, `WindowsPowerStore`,
`WindowsHistoryStore` y `WindowsThemeStore`. No se añade ni modifica ningún
archivo de producción, dependencia, formato, presupuesto de memoria/flash,
latencia o E/S del firmware. No hay acceso a PIN, NVS, COM, placa ni datos
personales reales. El fixture Windows usa un directorio temporal exclusivo
con registros sintéticos y limpia solo rutas conocidas.

## Fronteras reales y modelo de fallo

Los ajustes del preview usan dos slots de 25 bytes: primario autoritativo
si es válido, y último bueno. La secuencia de guardado de un cambio es:

1. Leer y comprobar el primario actual.
2. Sustituir el backup por el primario anterior.
3. Verificar el backup por lectura.
4. Sustituir el primario por el nuevo registro.
5. Verificar el primario por lectura.

La restauración de un backup válido cuando el primario falla tiene tres
operaciones: lectura del primario, reemplazo y lectura de verificación;
no debe rotar un primario no válido hacia el único respaldo sano. El perfil
energético/checkpoint tiene un registro independiente y una sustitución por
cada escritura. La energía no sustituye al mecanismo de autenticación.

Se inyecta un corte **antes** de cada operación (sin efecto duradero), **después**
(con efecto y respuesta recibida, bloqueando operaciones posteriores) y
**con pérdida de respuesta** (efecto duradero si el reemplazo se completó,
pero respuesta de error y ningún acceso posterior hasta reconstruir).
Los stores RAM implementan la atomicidad declarada de cada registro;
una operación fallida antes del reemplazo deja el registro anterior. Solo
sobrevive `Slot`, nunca `LockFlow`, `LastGoodSettingsStore`, `PreviewPower` ni
sus buffers. Se verifica el prefijo exacto de operaciones que alcanzó el
almacenamiento. Si el commit ocurrió pero se perdió la respuesta, la UI puede
informar fallo y el siguiente arranque elegir el nuevo registro válido;
esto no es corrupción ni justifica asumir que la confirmación fue recibida.

## Matriz y resultados esperados

| CTest | Casos | Criterio |
|---|---:|---|
| `core.power_cut_settings` | 256 pares (512 transacciones/arranques) | Producto cartesiano de 16 planes por cada guardado consecutivo: sin corte, antes/después/respuesta perdida en cinco puntos. Primario antiguo si no se sustituyó, nuevo si se sustituyó; backup solo rota cuando corresponde. Contraseña sintética errónea nunca abre el sistema, ajustes y política de bloqueo preservados, sin escritura en arranque. |
| `core.power_cut_recovery` | 40 restauraciones/arranques | 10 planes de tres puntos por cuatro estados de primario: ausente, transporte inválido, I/O, bytes con CRC incorrecto. Restauración tras PIN y confirmación; el único backup válido nunca se modifica, aunque se pierda el resultado de escritura/verificación. |
| `core.power_cut_power` | 192 pares (384 transacciones/arranques) | 4×4 combinaciones de corte en guardado de perfil y checkpoint, dos motivos de apagado y seis ResumeHint. Apagado solo tras confirmación de persistencia, estado válido anterior/nuevo tras reconstruir, arranque activo sin token autenticado. |
| `simulator.power_cut_staging` | 130 prefijos temporales, 25 truncamientos canónicos, cinco reemplazos realmente denegados | Todos los prefijos 0–25 bytes de staging de ambos slots de ajustes, perfil/checkpoint, historial y tema sobreviven sin ser leídos aunque completos. Se trunca además el primario de ajustes en cada longitud 0–24, fuera del contrato atómico, y se verifica recuperación autenticada desde el backup real. Denegar reemplazo con un handle Win32 en backup/primario/energía/historial/tema conserva el estado permitido; se verifica commit correcto después del fallo, limpieza limitada de staging y marcador de credencial intacto. |

936 transacciones y arranques portables (804 cortes inyectados más controles
sin corte); 160 casos de transporte Windows (130+25+5). Se utilizan registros
con generaciones/valores distintos para que aceptar el backup equivocado o
el staging nuevo produzca un resultado diferente observable. Cualquier fallo
imprime escenario e índice reproducible. Los tests reales Windows abren y
cierran ficheros temporales del fixture y fuerzan la denegación de reemplazo
usando el contrato de acceso de Win32. No terminan procesos del usuario ni se
corta físicamente ninguna alimentación.

## Garantías limitadas y validación física futura

- El reemplazo Windows usa staging exclusivo en el mismo directorio,
  `WriteFile`, `FlushFileBuffers`, cierre y `MoveFileExW` con `MOVEFILE_WRITE_THROUGH`. Se verifica su comportamiento de software para los estados de
  disco sintéticos y denegación de reemplazo, no la persistencia física de
  caché de SSD/NTFS, ni se afirma que se haya cortado realmente la alimentación.
- Los ajustes de preview tienen backup; energía, historial y apariencia
  son registros de un solo slot. Los stages no son una tercera copia de
  confianza. Si se pierde el canónico de un slot, el contrato de lectura
  informa ausente o inválido; no se puede recuperar mágicamente su anterior
  valor. Se comprueba expresamente el perfil por defecto cuando no existe el
  canónico de energía, aunque sobreviva un stage completo. No se modifica la
  política aprobada ni se promete recuperación de documentos/PIN/undurable
  buffers.
- La ADV usa `NvsSettingsStore`: un blob/commit en namespace
  `basalt_settings`, separado del owner. No se ha compilado un emulador NVS,
  ni se han simulado brownouts físicos, borrados de flash o mediciones. La
  semántica física de NVS, tensión al corte y persistencia de datos requieren
  una placa de prueba y acceso autorizado. La primera verificación física
  será de arranque y lectura, sin editar una credencial o fichero real; solo
  después, si se autoriza expresamente, ensayos de alimentación con datos y
  ajustes de prueba, sin OTA y con copia de seguridad. Registrar firmware/commit,
  punto de interrupción, último estado confirmado, estado al arranque y
  si se reproduce; nunca improvisar cortes en una escritura real del usuario.

## Reproducir

```sh
cmake --preset desktop-debug
cmake --build --preset desktop-debug --parallel 1
ctest --preset desktop-debug -R 'power_cut_' -V
```

Tres escenarios portables, uno adicional en Windows si existe el adaptador
Win32. CI conserva ASan/UBSan y los tres perfiles de firmware; ningún umbral,
timeout (30 s) o prueba anterior se modifica.
## Validación local, 2026-12-29

- Base 8008097 con 168 pruebas existentes; Windows Clang 23.1.7: Debug
  172/172 y Release 172/172, cuatro nuevos escenarios incluidos. CTest
  Release secuencial 9,31 s en este PC.
- Los cuatro nuevos escenarios también pasan bajo **ASan+UBSan** en Windows
  con avisos de revisión: 4/4 (1,07 s), sin diagnósticos de los sanitizadores.
  Los avisos ya existentes de código de producción no se han modificado.
- Métricas 2/2, arquitectura 6/6, grafo y diff-check correctos. No se reprodujo
  pérdida del estado válido garantizado por el contrato, bypass de PIN,
  sobrescritura del último backup ni publicación indebida de un stage.
- Se compiló secuencialmente con un trabajo, sin instalar dependencias.
  CI remota y validación física ADV siguen pendientes de autorización.
