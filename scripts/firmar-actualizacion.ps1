# Crea las claves con las que se firman las actualizaciones y firma version.json
# (ECDSA P-256 con SHA-256, con lo que trae Windows). Ver docs/ACTUALIZACIONES.md.
#
#   .\firmar-actualizacion.ps1 -CrearClaves                  una sola vez
#   .\firmar-actualizacion.ps1 -Firmar <version.json>        en cada publicacion
#
# La clave privada vive FUERA del proyecto. Guarda una copia en un lugar seguro: sin ella
# los programas ya instalados no aceptaran ninguna version mas.
param(
    [switch]$CrearClaves,
    [string]$Firmar,
    [string]$ClavePrivada = (Join-Path $env:USERPROFILE 'Transmision-claves\actualizaciones.clave-privada')
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Core

$proyecto = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$ruta = [IO.Path]::GetFullPath($ClavePrivada)
if (-not $ruta.EndsWith('.clave-privada')) { throw 'El archivo de la clave privada tiene que terminar en .clave-privada' }
if ($ruta.StartsWith($proyecto.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase)) {
    throw "La clave privada no puede estar dentro del proyecto ($proyecto)."
}
# Tampoco dentro de ninguna otra copia de un proyecto de Git.
for ($d = [IO.Path]::GetDirectoryName($ruta); $d; $d = [IO.Path]::GetDirectoryName($d)) {
    if (Test-Path -LiteralPath (Join-Path $d '.git')) { throw "La clave privada quedaria dentro de un proyecto de Git ($d)." }
}
if (-not ((Get-Content -LiteralPath (Join-Path $proyecto '.gitignore')) -contains '*.clave-privada')) {
    throw 'Falta *.clave-privada en .gitignore'
}

if ($CrearClaves) {
    if (Test-Path -LiteralPath $ruta) { throw "Ya hay una clave en $ruta. No se reemplaza: apartala tu si de verdad quieres otra." }
    # Sin nombre: la clave no se guarda en el almacen de Windows, solo en el archivo.
    $p = New-Object Security.Cryptography.CngKeyCreationParameters
    $p.ExportPolicy = [Security.Cryptography.CngExportPolicies]::AllowPlaintextExport
    $clave = [Security.Cryptography.CngKey]::Create([Security.Cryptography.CngAlgorithm]::ECDsaP256, [NullString]::Value, $p)
    $blob = $clave.Export([Security.Cryptography.CngKeyBlobFormat]::EccPrivateBlob)
    New-Item -ItemType Directory -Force (Split-Path -Parent $ruta) | Out-Null
    [IO.File]::WriteAllText($ruta, [Convert]::ToBase64String($blob))
    $publica = [Convert]::ToBase64String([byte[]]$blob[8..71])
    "Clave privada guardada en $ruta (no la subas ni la envies)."
    "Pon esta clave publica en app\ventana\clave_actualizaciones.h y vuelve a compilar:"
    "PUBLICA=$publica"
}

if ($Firmar) {
    if (-not (Test-Path -LiteralPath $ruta)) { throw "No esta la clave privada: $ruta" }
    $archivo = (Resolve-Path -LiteralPath $Firmar).Path
    $blob = [Convert]::FromBase64String([IO.File]::ReadAllText($ruta).Trim())
    $clave = [Security.Cryptography.CngKey]::Import($blob, [Security.Cryptography.CngKeyBlobFormat]::EccPrivateBlob)
    $ecdsa = New-Object Security.Cryptography.ECDsaCng($clave)
    $ecdsa.HashAlgorithm = [Security.Cryptography.CngAlgorithm]::Sha256
    $firma = $ecdsa.SignData([IO.File]::ReadAllBytes($archivo))
    [IO.File]::WriteAllText("$archivo.firma", [Convert]::ToBase64String($firma))
    "Firmado: $archivo.firma"
}
