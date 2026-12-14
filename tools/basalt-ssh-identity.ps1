#requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [ValidateSet('NewKey','ActivateKey','ShowPublic','ListHosts','TrustHost','ReplaceHost','RemoveHost')]
    [string]$Action,
    [string]$Identity,
    [string]$Address,
    [ValidateRange(1,65535)][int]$Port = 22,
    [string]$PublicKeyFile,
    [string]$Fingerprint,
    [string]$ProfileDirectory = (Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'BasaltOS\ssh')
)
$ErrorActionPreference = 'Stop'
if (-not [IO.Path]::IsPathRooted($ProfileDirectory)) { throw 'Usa una ruta de perfil absoluta.' }
$root = [IO.Path]::GetFullPath($ProfileDirectory)
$pointer = Join-Path $root 'active_identity'
$hostsFile = Join-Path $root 'known_hosts'
$sshKeygen = Join-Path ([Environment]::SystemDirectory) 'OpenSSH\ssh-keygen.exe'
$utf8 = [Text.UTF8Encoding]::new($false,$true)

function Assert-RegularPath([string]$Path) {
    $item = Get-Item -LiteralPath $Path -Force
    if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'No se admiten enlaces en el perfil SSH.' }
}
function Set-PrivateAcl([string]$Path, [bool]$Directory) {
    $sid = [Security.Principal.WindowsIdentity]::GetCurrent().User
    $item = Get-Item -LiteralPath $Path -Force
    $acl = [IO.FileSystemAclExtensions]::GetAccessControl($item,[Security.AccessControl.AccessControlSections]'Access,Owner')
    if ($acl.GetOwner([Security.Principal.SecurityIdentifier]) -ne $sid) { throw 'El usuario actual no es propietario del perfil SSH.' }
    $acl.SetAccessRuleProtection($true,$false)
    foreach ($entry in $acl.Access) { $acl.RemoveAccessRuleSpecific($entry) }
    $inherit = if ($Directory) { [Security.AccessControl.InheritanceFlags]'ContainerInherit,ObjectInherit' } else { [Security.AccessControl.InheritanceFlags]::None }
    $acl.SetAccessRule([Security.AccessControl.FileSystemAccessRule]::new($sid,'FullControl',$inherit,'None','Allow'))
    [IO.FileSystemAclExtensions]::SetAccessControl($item,$acl)
}
function Write-Atomic([string]$Path, [string[]]$Lines) {
    $temp = Join-Path $root ('.write-' + [guid]::NewGuid().ToString('N'))
    try {
        [IO.File]::WriteAllLines($temp,$Lines,$utf8)
        if (Test-Path -LiteralPath $Path) {
            Assert-RegularPath $Path
            [IO.File]::Replace($temp,$Path,[NullString]::Value)
        } else {
            [IO.File]::Move($temp,$Path)
        }
    } finally {
        if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Force }
    }
}
function Read-Ed25519([string]$Line) {
    if ($Line -cnotmatch '^ssh-ed25519[ \t]+([A-Za-z0-9+/]{68})(?:[ \t]+[^\r\n]*)?$') {
        throw 'Esperaba una clave pública Ed25519 de una sola línea.'
    }
    $blob = [Convert]::FromBase64String($Matches[1])
    $header = [byte[]](0,0,0,11,115,115,104,45,101,100,50,53,53,49,57,0,0,0,32)
    if ($blob.Length -ne 51) { throw 'Formato de clave pública no válido.' }
    for ($i=0; $i -lt $header.Length; ++$i) {
        if ($blob[$i] -ne $header[$i]) { throw 'Formato de clave pública no válido.' }
    }
    $hash = [Security.Cryptography.SHA256]::Create()
    try { $fp = 'SHA256:' + [Convert]::ToBase64String($hash.ComputeHash($blob)).TrimEnd('=') }
    finally { $hash.Dispose() }
    [pscustomobject]@{ Key = 'ssh-ed25519 ' + [Convert]::ToBase64String($blob); Fingerprint = $fp }
}
function Assert-Encrypted([string]$Path) {
    Assert-RegularPath $Path
    $stream = [IO.StreamReader]::new($Path)
    try {
        if ($stream.ReadLine() -cne '-----BEGIN OPENSSH PRIVATE KEY-----') { throw 'Clave OpenSSH no válida.' }
        $prefix = [char[]]::new(68)
        if ($stream.ReadBlock($prefix,0,$prefix.Length) -ne $prefix.Length) { throw 'Clave OpenSSH incompleta.' }
        $bytes = [Convert]::FromBase64CharArray($prefix,0,$prefix.Length)
        try {
            $head = [Text.Encoding]::ASCII.GetString($bytes,0,39)
            $expected = "openssh-key-v1"+[char]0+[char]0+[char]0+[char]0+[char]10+'aes256-ctr'+[char]0+[char]0+[char]0+[char]6+'bcrypt'
            if ($head -cne $expected) { throw 'Basalt exige una clave cifrada con frase de paso.' }
        } finally { [Array]::Clear($bytes,0,$bytes.Length) }
    } finally { $stream.Dispose() }
}
function Get-IdentityDirectory([string]$Name) {
    if ($Name -cnotmatch '^key-[0-9a-f]{32}$') { throw 'Identificador de clave no válido.' }
    $dir = Join-Path $root $Name
    Assert-RegularPath $dir
    $dir
}
function Format-Host([string]$Ip, [int]$Number) {
    if ($Ip -cnotmatch '^(0|[1-9][0-9]{0,2})(\.(0|[1-9][0-9]{0,2})){3}$') { throw 'Usa una IPv4 unicast.' }
    $parts = @($Ip.Split('.') | ForEach-Object { [int]$_ })
    if ($parts[0] -eq 0 -or $parts[0] -ge 224 -or ($parts | Where-Object { $_ -gt 255 })) { throw 'Usa una IPv4 unicast.' }
    if ($Number -eq 22) { $Ip } else { "[$Ip]:$Number" }
}
function Read-Hosts {
    if (-not (Test-Path -LiteralPath $hostsFile)) { return }
    Assert-RegularPath $hostsFile
    if ((Get-Item -LiteralPath $hostsFile).Length -gt 65536) { throw 'known_hosts supera el límite local.' }
    $seen = @{}
    foreach ($line in [IO.File]::ReadAllLines($hostsFile,$utf8)) {
        if ($line -match '^\s*(#.*)?$') { continue }
        $pair = $line -split '\s+',2
        if ($pair.Count -ne 2) { throw 'known_hosts contiene entradas no administradas; no se ha modificado.' }
        $endpoint = $pair[0]
        if ($endpoint -cmatch '^\[([0-9.]+)\]:([0-9]{1,5})$') {
            $p = [int]$Matches[2]; $ip = $Matches[1]
            if ($p -lt 1 -or $p -gt 65535 -or (Format-Host $ip $p) -cne $endpoint) { throw 'Entrada de puerto no válida.' }
        } elseif ((Format-Host $endpoint 22) -cne $endpoint) { throw 'Entrada IPv4 no válida.' }
        if ($seen.ContainsKey($endpoint)) { throw 'Hay un servidor duplicado en known_hosts.' }
        $seen[$endpoint] = $true
        $data = Read-Ed25519 $pair[1]
        [pscustomobject]@{ Endpoint=$endpoint; Key=$data.Key; Fingerprint=$data.Fingerprint }
    }
}
if (-not (Test-Path -LiteralPath $root)) { $null = [IO.Directory]::CreateDirectory($root) }
Assert-RegularPath $root
if ($Action -notin 'ShowPublic','ListHosts') { Set-PrivateAcl $root $true }
$lockPath = Join-Path $root '.basalt-identity.lock'
if (Test-Path -LiteralPath $lockPath) { Assert-RegularPath $lockPath }
$lock = [IO.File]::Open($lockPath,'OpenOrCreate','ReadWrite','None')
try {
    switch ($Action) {
        'NewKey' {
            if (-not (Test-Path -LiteralPath $sshKeygen -PathType Leaf)) { throw 'Falta OpenSSH Client en Windows.' }
            $name = 'key-' + [guid]::NewGuid().ToString('N')
            $dir = Join-Path $root $name
            $null = [IO.Directory]::CreateDirectory($dir)
            $key = Join-Path $dir 'id_ed25519'
            $ok = $false
            try {
                Set-PrivateAcl $dir $true
                Write-Host 'Introduce una frase de paso no vacía en OpenSSH.'
                & $sshKeygen -q -t ed25519 -a 64 -Z aes256-ctr -C 'BasaltOS' -f $key
                if ($LASTEXITCODE) { throw 'No se pudo generar la clave.' }
                Assert-Encrypted $key
                Set-PrivateAcl $key $false
                $null = Read-Ed25519 ([IO.File]::ReadAllText("$key.pub",$utf8).TrimEnd())
                $ok = $true
                [pscustomobject]@{ Identity=$name; PublicKey="$key.pub"; Active=$false }
            } finally {
                if (-not $ok) {
                    foreach ($file in $key,"$key.pub") {
                        if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file -Force }
                    }
                    if (-not (Get-ChildItem -LiteralPath $dir -Force)) { [IO.Directory]::Delete($dir) }
                }
            }
        }
        'ActivateKey' {
            $dir = Get-IdentityDirectory $Identity
            $key = Join-Path $dir 'id_ed25519'
            Assert-Encrypted $key
            Assert-RegularPath "$key.pub"
            $null = Read-Ed25519 ([IO.File]::ReadAllText("$key.pub",$utf8).TrimEnd())
            Set-PrivateAcl $dir $true
            Set-PrivateAcl $key $false
            Write-Atomic $pointer @($Identity)
            "Identidad activa: $Identity"
        }
        'ShowPublic' {
            if (-not $Identity) {
                Assert-RegularPath $pointer
                $Identity = [IO.File]::ReadAllText($pointer,$utf8).TrimEnd()
            }
            $pub = Join-Path (Get-IdentityDirectory $Identity) 'id_ed25519.pub'
            Assert-RegularPath $pub
            (Read-Ed25519 ([IO.File]::ReadAllText($pub,$utf8).TrimEnd())).Key
        }
        'ListHosts' {
            Read-Hosts | Select-Object Endpoint,Fingerprint
        }
        default {
            $endpoint = Format-Host $Address $Port
            $existing = @(Read-Hosts)
            $prior = @($existing | Where-Object { $_.Endpoint -ceq $endpoint })
            if ($Action -eq 'RemoveHost') {
                if ($prior.Count -ne 1 -or $prior[0].Fingerprint -cne $Fingerprint) { throw 'No coincide la huella registrada; no se ha retirado nada.' }
                $updated = @($existing | Where-Object { $_.Endpoint -cne $endpoint })
            } else {
                if (-not $PublicKeyFile) { throw 'Indica la clave pública obtenida de una fuente de confianza.' }
                if ((Get-Item -LiteralPath $PublicKeyFile).Length -gt 4096) { throw 'Archivo público demasiado grande.' }
                $data = Read-Ed25519 ([IO.File]::ReadAllText((Resolve-Path -LiteralPath $PublicKeyFile).Path,$utf8).TrimEnd())
                if ($Fingerprint -cnotmatch '^SHA256:[A-Za-z0-9+/]{43}$' -or $data.Fingerprint -cne $Fingerprint) {
                    throw 'La huella no coincide. No se ha modificado la confianza.'
                }
                if ($Action -eq 'TrustHost' -and $prior.Count) {
                    if ($prior[0].Fingerprint -ceq $Fingerprint) { return "Ya se confía en $endpoint." }
                    throw 'El servidor tiene otra huella. Verifícala por separado y usa ReplaceHost.'
                }
                if ($Action -eq 'ReplaceHost' -and -not $prior.Count) { throw 'El servidor aún no está registrado.' }
                $updated = @($existing | Where-Object { $_.Endpoint -cne $endpoint })
                $updated += [pscustomobject]@{ Endpoint=$endpoint; Key=$data.Key }
            }
            $lines = @('# Basalt OS SSH: huellas verificadas manualmente')
            $lines += @($updated | Sort-Object Endpoint | ForEach-Object { "$($_.Endpoint) $($_.Key)" })
            Write-Atomic $hostsFile $lines
            "Confianza actualizada: $endpoint"
        }
    }
} finally { $lock.Dispose() }
