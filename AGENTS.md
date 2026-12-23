# Instrucciones para trabajar en BasaltOS

Comprueba la rama, el estado del checkout y el alcance autorizado antes de
editar. Conserva el trabajo ajeno. Sigue [CONTRIBUTING](CONTRIBUTING.md),
incluida la ficha obligatoria previa a cada feature, también si eres un agente.
Consulta primero [arquitectura](docs/architecture.md) y la guía de la función
que tocas. Para la serie REF, usa el [plan y la línea base](docs/architecture/refactoring-baseline.md).
Cada bloque requiere revisión independiente antes de iniciar el siguiente.

- Caracteriza el comportamiento antes de refactorizar. Usa datos sintéticos
  y el punto de entrada real del componente. Conserva PIN, formatos, arranque,
  navegación, estilos, terminal, ajustes y diferencias de plataforma.
- No cambies referencias visuales, desactives tests ni rebajes presupuestos para
  obtener un resultado positivo. Separa correcciones funcionales y migraciones
  de los cambios estructurales. Pide decisión antes de un cambio incompatible,
  irreversible o funcionalmente significativo.
- Al entregar, indica commits, alcance, evidencia por perfil, límites de las
  mediciones, riesgos y revisión pendiente. Distingue simulador y placa.
  No publiques ni integres cambios sin autorización.

- Respeta los controles obligatorios y los diagnósticos de revisión de
  [quality gates](docs/quality-gates.md). No rebajes una baseline ni omitas
  sanitizadores, pruebas o presupuestos para conseguir verde. Usa presets
  y ejecuta solo controles pertinentes; CI automática valida los demás.