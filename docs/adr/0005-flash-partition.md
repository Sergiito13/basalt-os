# ADR 0005 · Partición factory ampliada de Cardputer ADV

Estado: propuesto para FLASH-001/003; sin escritura de placa.

## Contexto

M5Stack especifica 8 MB de flash para Cardputer ADV (ESP32-S3FN8).
La configuración ESP-IDF 5.5.4 existente selecciona 8 MiB y la tabla
single factory por defecto. El PR #49 (HEAD validado `2c10833`) generó
995424 B (interactive), 318208 B (smoke) y 1007888 B (diagnostics).
Los márgenes sobre la reserva de 32768 B fueron 20384, 697600 y 7920 B.
La placa física no se ha recibido: capacidad y mapa son especificación
del fabricante y configuración de compilación, no lectura del dispositivo.

Fuentes: [M5Stack Cardputer ADV](https://docs.m5stack.com/en/core/Cardputer-Adv),
[ESP-IDF 5.5.4: tablas de particiones](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/api-guides/partition-tables.html)
y [tabla single app de IDF](https://github.com/espressif/esp-idf/blob/v5.5.4/components/partition_table/partitions_singleapp.csv).

## Decisión

Conservar la tabla en 0x8000 y las posiciones y tamaños de datos existentes.
Ampliar únicamente factory a 2.5 MiB (0x280000), con offsets explícitos.
No definir particiones OTA, archivos ni cifrado; no cambiar presupuestos RAM,
stack, formatos de persistencia ni código de aplicaciones.

| Región | Inicio | Fin exclusivo antes | Fin exclusivo nuevo | Tamaño nuevo |
| --- | ---: | ---: | ---: | ---: |
| Bootloader, tabla y espacio reservado | 0x000000 | 0x009000 | 0x009000 | 36 KiB |
| NVS | 0x009000 | 0x00f000 | 0x00f000 | 24 KiB |
| PHY init | 0x00f000 | 0x010000 | 0x010000 | 4 KiB |
| factory | 0x010000 | 0x110000 | 0x290000 | 2.5 MiB |
| Sin asignar | — | 0x800000 | 0x800000 | 0x570000 = 5568 KiB |

NVS mantiene espacio para los pequeños registros actuales de propietario,
ajustes e historial. No se agranda sin evidencia de presión ni se mueve;
no se presupone que una ampliación preserve datos de otro firmware. PHY
se conserva por compatibilidad y posible uso futuro. La reserva obligatoria
de aplicación sigue siendo 32 KiB. No se modifica la política NVS.

## Alternativas

- 2 MiB: permite crecimiento, pero limita más las funciones nuevas.
- 3 MiB: maximiza factory, pero no permite dos OTA de 3 MiB adicionales
  conservando factory en 8 MiB.
- 2.5 MiB: equilibrio; tras factory quedan 5.4375 MiB contiguos.
  Conceptualmente cabrían dos slots de 2.5 MiB desde 0x290000 y 0x510000,
  terminando en 0x790000, y 8 KiB de metadatos OTA en la cola (440 KiB
  adicionales sin asignar). Esto es una **posibilidad de diseño**, no una
  tabla OTA activa ni permiso para instalarla.

## Validación y límites

Todos los perfiles deben generar la misma tabla aprobada, con sectores de
4 KiB y aplicaciones alineadas a 64 KiB, sin solapes y dentro de la capacidad
configurada. El gate debe medir el binario real frente a la partición
generada y conservar la reserva mínima; no usar un límite fijo de 1 MiB.
Comparar imágenes y DIRAM enlazada de CI con #49, sin confundirlas con RAM
medida en placa. No alterar los presupuestos ni pruebas de RAM.

Antes de un flasheo, verificar modelo y capacidad física, fuente y hash,
tabla generada, compatibilidad de datos, recuperación y autorización
específica del propietario. No ejecutar erase, OTA ni cambios de eFuses.

