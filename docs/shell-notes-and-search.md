# Notas, búsquedas y Teide

En Basalt Shell:

```text
note "Revisar el log del arranque"
cat /sd/notes.txt
find notas
find txt /sd/docs
grep "Basalt" /sd/readme.txt
sysinfo
```

- **note** añade una línea de hasta 48 caracteres ASCII a `/sd/notes.txt` sin
  truncar el archivo. Solo está habilitado en la microSD en memoria del
  simulador; las notas persisten durante el proceso, no al cerrarlo. Si falta
  la tarjeta, está protegida o no cabe una línea completa, no guarda nada. En ADV, la [escritura controlada](sd-safe-write.md) guarda cada nota en una copia numerada nueva después de autorizar una sola operación, nunca añade a notes.txt existente.
- **find** busca por fragmento de nombre, recursivamente desde `/sd` o desde la
  ruta indicada. Da rutas completas, aunque una larga ocupe dos filas.
- **grep** busca texto literal, sensible a mayúsculas, y muestra el número de
  línea y su comienzo. No acepta expresiones regulares. Lee hasta 96 bytes
  por bloque y procesa hasta 512 bytes por paso. Reconoce coincidencias que
  cruzan bloques y finales de línea CRLF. Para leer el texto completo usa
  `more`.
- **sysinfo** dibuja el Teide en ASCII una vez y muestra el modo, la resolución
  y el espacio disponible. No hay animación ni refresco periódico.

En búsquedas largas, **Enter** continúa y **Esc** cancela sin cerrar la
terminal. Ejecutar otro comando también cancela. No se lee la siguiente tanda
hasta que el usuario la pida. El firmware de diagnóstico conserva su política
de microSD de solo lectura por defecto; la autorización opcional de escritura todavía no se ha probado en una tarjeta física.
