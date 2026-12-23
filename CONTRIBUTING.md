# Contribuir a BasaltOS

## Antes de implementar una nueva funcionalidad

Es obligatorio dejar constancia en el plan de trabajo o la propuesta de cambio
de estas comprobaciones. Cita archivos, contratos y pruebas concretos.

1. Busca comportamiento equivalente en el núcleo, UI, adaptadores y tests.
2. Identifica componentes reutilizables y explica diferencias que impidan usarlos.
3. Elige módulo y punto de entrada según [arquitectura](docs/architecture.md).
4. Delimita responsabilidad, propietario del estado, duración y manejo de errores.
5. Enumera dependencias nuevas, dirección y compatibilidad en ambos destinos.
6. Estima impacto en flash, RAM, pila, asignaciones, latencia, energía y E/S.
   Explica cómo medirás los riesgos relevantes.
7. Define casos nominales, límites, fallos y caracterización previa que falten.
8. Contrasta el diseño con [convenciones](docs/coding-standards.md), límites
   del módulo y decisiones vigentes. Registra en `docs/adr/` las decisiones
   relevantes de arquitectura, persistencia, dependencias o coste de ejecución.
   Usa como modelo el [ADR 0001](docs/adr/0001-portable-core.md).

## Entrega y revisión

Parte de un checkout limpio basado en develop y una rama de alcance concreto.
Separa caracterización, refactorización, correcciones y documentación en
commits pequeños que compilen, con Conventional Commits. Evita reformateos
globales y reescritura de historia compartida. Sigue la
[estrategia de pruebas](docs/testing-strategy.md) y los
[controles de calidad](docs/quality-gates.md) antes de cerrar.

La revisión debe comprobar implementación, cohesión, reutilización, contrato
y compatibilidad, pruebas pertinentes, builds aplicables, ausencia de nuevas
incidencias sin justificar, recursos, documentación y commits. Aporta el
resultado antes/después, incluyendo qué no se pudo comprobar. Mantén visibles
los fallos y validaciones pendientes. Requiere revisión de otra persona o
agente y resolución de sus hallazgos antes de dar el cambio por terminado.

Antes de integrar, exige las comprobaciones automáticas aplicables del PR
y registra su SHA exacto. Los cambios en baseline de cobertura o excepciones
requieren justificación y revisión separadas; un resultado informativo
no autoriza ocultar avisos. Revisa la CI de develop tras integrar y conserva
la distinción entre host instrumentado, compilación ADV y validación física.