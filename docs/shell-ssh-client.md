# Cliente SSH de Basalt Shell

Solo en la vista previa de Windows:

```text
ssh usuario@192.168.1.50
ssh usuario@192.168.1.50 -p 2222
```

La fase 1 abría una consola separada. La fase 3 integra en Basalt la sesión de
OpenSSH. Los comandos se ejecutan en el servidor, con los permisos de la cuenta
remota. `exit` vuelve a Basalt. Si la consola de Basalt está enfocada, Esc
cierra la conexión. La conectividad de la Cardputer queda para una fase
posterior.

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
   en el aviso local de OpenSSH, antes de entrar al servidor. No la escribas en un prompt del equipo remoto.

No se lee la configuración SSH del usuario, no se acepta una huella
desconocida o cambiada y se desactiva el reenvío. No se admiten nombres DNS ni
IPv6 en esta fase. La gestión de claves se realiza desde PowerShell, como
se explica más abajo. El dispositivo no ejecuta un servidor SSH.

La prueba de integración se limita a loopback. Usa identidades desechables en
un contenedor y perfiles de prueba; no usa las claves del usuario.

## Fase 2: gestionar identidades y huellas en Windows

Ejecuta estos comandos desde la raíz del proyecto con PowerShell 7. El gestor
actúa solo sobre el perfil SSH dedicado de Basalt. No lee tus claves habituales
de Windows, no contacta con el servidor y no cambia su configuración.

```powershell
.\tools\basalt-ssh-identity.ps1 NewKey
.\tools\basalt-ssh-identity.ps1 ShowPublic -Identity 'key-IDENTIFICADOR'
.\tools\basalt-ssh-identity.ps1 ActivateKey -Identity 'key-IDENTIFICADOR'
```

NewKey pide la frase de paso directamente en OpenSSH. Si la dejas vacía, la
identidad se rechaza y no se conserva. Sustituye el identificador de ejemplo
por el que devuelve NewKey. Instala la nueva **pública** en tu servidor antes
de activarla. Para rotar, repite el proceso, prueba una sesión con la nueva
clave y **retira la pública anterior del servidor**. La rotación local no
revoca el acceso remoto. Basalt conserva la identidad anterior cifrada para
poder recuperar el acceso; no la compartas ni la subas. Si no has activado
una identidad nueva, sigue funcionando la identidad manual de la fase 1.

```powershell
.\tools\basalt-ssh-identity.ps1 TrustHost -Address 192.168.1.50 -Port 2222 -PublicKeyFile .\server_host_ed25519.pub -Fingerprint 'SHA256:HUELLA_VERIFICADA'
.\tools\basalt-ssh-identity.ps1 ListHosts
```

La clave del host y su huella esperada deben obtenerse por un canal que ya
confíes, como la consola local del servidor. El gestor solo acepta una clave
pública Ed25519 por IPv4 y puerto. Si se cambia, comprueba la huella nueva por
separado y usa ReplaceHost con los mismos parámetros. RemoveHost requiere
la dirección, el puerto y la huella que tienes registrada. La retirada hace
que la próxima conexión se rechace hasta volver a registrar una huella.
El gestor no sobrescribe un known_hosts que tenga entradas que no entiende.

## Fase 3: terminal remota integrada

En Windows con ConPTY, SSH abre una vista de Basalt de 38 × 12 caracteres
con el destino en el encabezado. La verificación de huella, la clave
dedicada y la prohibición de reenvío no cambian. Las flechas, Intro,
Retroceso, Tab y Ctrl+C van a la sesión. PgUp/PgDn consulta hasta 40 filas
anteriores; Esc desconecta de inmediato. exit termina en el equipo remoto
y vuelve al prompt local.

Se admiten colores de texto básicos, movimiento del cursor y pantalla
alternativa. Secuencias de portapapeles, títulos y otras cadenas de control
no se ejecutan. Por ahora caracteres no ASCII se muestran como '?'; no hay
emulación completa de xterm, ratón, segundo plano ni registro de sesión.
