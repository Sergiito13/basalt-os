# Convenciones C++ para BasaltOS

## Código y contratos

- C++17 portable. Usa `basalt` y subespacios por dominio. Nombres de tipo
  en PascalCase, funciones, valores, constantes y archivos en snake_case,
  miembros privados con sufijo `_` según el componente. Usa `.hpp` y `.cpp`.
  Respeta `.editorconfig` y `.clang-format` en líneas nuevas (UTF-8, LF,
  cuatro espacios, columna 100). Migra inconsistencias de forma localizada.
- Cabeceras autocontenidas, `#pragma once`, inclusiones mínimas y directas.
  Primero cabecera propia, luego proyecto y biblioteca estándar por grupos.
  Mantén SDK en adaptadores, detalles privados en src y macros en fronteras
  de configuración. No exportes `using namespace` desde cabeceras.
- Usa las C++ Core Guidelines como referencia. SOLID aquí exige una
  responsabilidad reconocible, contratos pequeños, implementaciones
  sustituibles y composición explícita. Extiende un contrato donde haya
  variación probada. DRY exige el mismo comportamiento y motivo de cambio.
  KISS y YAGNI favorecen la solución más simple que resuelve el caso actual.
  Evita utilidades sin dominio y abstracciones anticipadas.
- Prefiere inicialización de miembros, valores y Rule of Zero. Usa RAII para
  recursos con dueño, desactiva copia cuando duplicaría propiedad y define
  movimiento y destrucción coherentes si necesitas Rule of Five. Si cerrar
  puede fallar, expón el resultado, conserva lo pendiente y prueba reintento
  sin doble cierre. No liberes un bus mientras siga vivo su dispositivo.
- `const T&` para entradas grandes prestadas, valores para objetos pequeños,
  `T&` para salida obligatoria, puntero prestado si admite ausencia. Identifica
  quién posee datos, cuándo caducan vistas y quién cancela callbacks. Ningún
  `string_view` garantiza terminador ni vida más allá del dueño. Prefiere
  propiedad única para memoria dinámica necesaria en host.
- Modela estados con `enum class`, unidades explícitas y `constexpr`.
  Comprueba rangos antes de convertir signos o estrechar. Acota copias,
  sumas de tamaños, terminador y resultado de `snprintf`. Distingue texto
  UTF-8, bytes y columnas. Prueba cero, máximo, máximo + 1 y lectura parcial.
  Evita grandes temporales en pila y asignaciones por tecla, fila o sondeo.
- No habilites RTTI ni excepciones en firmware sin ADR y mediciones. Usa
  `noexcept` si se cumple en todas las rutas. Propaga errores tipados, separa
  ausencia, espera y fallo. Define estado recuperable y orden de limpieza.
  Registra operación y causa sin PIN, secretos ni contenido privado. Nunca
  borres almacenamiento por defecto para recuperar el arranque.
- Mantén propietario único del estado mutable. Documenta tareas, sincronización,
  cancelación, límites y primer evento tras reinicio. Usa tiempo monotónico,
  resta sin signo con intervalo acotado y prueba el desbordamiento. Evita
  esperas activas, trabajo ilimitado por tick y redibujos sin cambios.

## Revisión de complejidad

Aplica los [umbrales orientativos](architecture/refactoring-baseline.md) a
los cambios. Separa por contrato, efecto o propietario independiente. Explica
por qué se conserva una tabla extensa o un caso excepcional. Los comentarios
deben explicar restricciones y decisiones. Conserva la convención del catálogo
de comandos mientras CMake dependa de su formato de líneas.
