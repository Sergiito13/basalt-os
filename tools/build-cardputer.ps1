#requires -Version 7.0
[CmdletBinding()]
param([string]$BuildDirectory, [switch]$WifiPrototype)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath (Split-Path $PSScriptRoot)).Path
$buildRoot = Join-Path $root 'build'
if (-not $BuildDirectory) { $BuildDirectory = Join-Path $buildRoot 'cardputer-esp32s3' }
$out = [IO.Path]::GetFullPath($BuildDirectory)
if (-not $out.StartsWith($buildRoot+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)) {
    throw 'La salida debe estar dentro de build/ del repositorio.'
}
if ($root.Contains(',') -or $out.Contains(',')) { throw 'Docker no admite comas en esta ruta de montaje.' }
$null = [IO.Directory]::CreateDirectory($out)
# Do not flash, access hardware or modify the source checkout from the container.
$image = 'espressif/idf:v5.5.4'
docker image inspect --format '{{.Id}}' $image
if ($LASTEXITCODE) { throw 'Falta la imagen oficial espressif/idf:v5.5.4. Descárgala con docker pull.' }
$args = @('run','--rm','--network','none',
          '--mount',"type=bind,source=$root,target=/src,readonly",
          '--mount',"type=bind,source=$out,target=/out",
          $image,'idf.py','-C','/src/firmware/cardputer-adv','-B','/out',
          '-DIDF_TARGET=esp32s3','-DSDKCONFIG=/out/sdkconfig',
          ('-DBASALT_WIFI_PROTOTYPE=' + $(if ($WifiPrototype) { 'ON' } else { 'OFF' })), 'build','size')
docker @args
if ($LASTEXITCODE) { throw "La compilación ESP32-S3 terminó con código $LASTEXITCODE." }
$artifact = Join-Path $out 'basalt_sd_smoke.bin'
if (-not (Test-Path -LiteralPath $artifact -PathType Leaf)) { throw 'No se encontró el binario compilado.' }
Get-Item -LiteralPath $artifact | Select-Object Name,Length
Get-FileHash -LiteralPath $artifact -Algorithm SHA256
