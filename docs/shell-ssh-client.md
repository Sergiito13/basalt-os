# Cliente SSH de Basalt Shell, fase 1

Solo en la vista previa de Windows:

```text
ssh usuario@192.168.1.50
ssh usuario@192.168.1.50 -p 2222
```

Basalt abre una **consola de Windows separada** para la sesión interactiva de
OpenSSH. Los comandos se ejecutan en el servidor, con los permisos de la cuenta
remota. `exit` vuelve a Basalt. Si la consola de Basalt está enfocada, Esc
cierra la conexión. La terminal remota integrada en la pantalla de 240 × 135 y
la conectividad de la Cardputer quedan para fases posteriores.

## Identidad y huella

1. Crea una clave Ed25519 **dedicada a Basalt** con OpenSSH (`ssh-keygen`),
   con frase de paso. Guarda la privada como
   `%LOCALAPPDATA%\BasaltOS\ssh\id_ed25519`, accesible solo a tu cuenta.
   No la copies a la microSD, al repositorio ni al servidor.
2. Instala solo la pública en una cuenta que administres en el servidor.
3. Desde una consola ya confiable del servidor, obtén su clave pública de host
   y verifica su huella SHA-256. Registra esa clave en
   `%LOCALAPPDATA%\BasaltOS\ssh\known_hosts`: con puerto 22, la entrada
   empieza por la IPv4; con otro puerto, por `[IPv4]:puerto`. No copies una
   huella sin contrastarla ni reemplaces una entrada solo para omitir un aviso.
4. Si OpenSSH pide desbloquear la clave local, escribe su frase de paso solo
   en la consola nativa. Basalt no lee ni guarda la frase.

No se lee la configuración SSH del usuario, no se acepta una huella
desconocida o cambiada y se desactiva el reenvío. No se admiten nombres DNS ni
IPv6 en esta fase. Todavía no hay almacén ni rotación de claves dentro de
Basalt y no se ejecuta un servidor SSH en el dispositivo.

La prueba de integración se limita a loopback. Usa identidades desechables en
un contenedor y perfiles de prueba; no usa las claves del usuario.
