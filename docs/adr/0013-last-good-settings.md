# Copia anterior de ajustes (solo host)

## Ficha previa

1. Reutiliza SettingsStore, su CRC y migracion v1-v12, LockFlow::load_settings
   y Recovery tras PIN; caracterizados por settings_persistence_test y safe_boot_test.
2. Usa el transporte WindowsHistoryStore exclusivamente con nombres de ajustes,
   no crea otro mecanismo de formato o acceso a archivos.
3. Política portable LastGoodSettingsStore: el adaptador posee los dos registros;
   LockFlow decide el momento autorizado de escritura; UI no efectua E/S.
4. Si el primario es valido manda siempre; una copia anterior valida permite
   seguir en RAM. Se distingue primario ausente, invalido e ilegible. Recuperar
   nunca implica reparar. Se mantiene una sola generacion anterior.
5. Sin dependencias nuevas, cambios de formato, protocolo ni claves NVS.
   Firmware ADV usa su proveedor actual; no se habilita el adaptador ahi.
6. Dos referencias y temporales de tamano fijo, sin heap ni sondeos; una copia y
   comprobacion adicional de escritura por cambio. Pendientes las mediciones de
   energia, desgaste y cortes fisicos antes de habilitar en placa.
7. Pruebas del contrato por transporte RAM con fallos simulados; CTest usa
   WindowsSettingsStore y LockFlow reales con archivos temporales aislados;
   fallos, version antigua, PIN, cancelacion, modo seguro y doble restauracion.
8. Respeta las direcciones core/simulator/UI y el diseño de recuperación
   (ADR 0007). No constituye un sistema de seguridad criptográfica.

## Decisión

Dos registros independientes, con escritura verificada de la copia del último
primario válido antes de reemplazarlo. Si el primario está dañado no se rota.
El formato sigue siendo BSET v12. Una copia de v1-v11 se conserva sin alterar y
solo se migra el primario con restauración explícita. Los archivos antiguos no
se mueven. Véase [diseño y límites](../last-good-settings.md).
