# Descarga lo que necesita el control de juego y que no va en Git: SDL 3.4.22 oficial para
# Visual C++ (licencia zlib, libsdl-org). Comprueba el SHA-256.
# Despues hay que volver a configurar y compilar.
#   scripts\descargar_mando.ps1 [-Descargas <carpeta>] [-Destino <carpeta>]
param(
    [string]$Descargas = "$env:TEMP\mando-descargas",
    [string]$Destino = "$PSScriptRoot\..\recursos\mando"
)
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$version = "3.4.22"
$nombre = "SDL3-devel-$version-VC.zip"
$sha = "8e2abf2c6a0d91593b1cc9af6da5368f916da7fc8defae1bb1921247ba30954b"
$url = "https://github.com/libsdl-org/SDL/releases/download/release-$version/$nombre"

New-Item -ItemType Directory -Force $Descargas, $Destino | Out-Null
$ruta = Join-Path $Descargas $nombre
if (-not (Test-Path $ruta)) {
    Write-Host "Descargando $nombre..."
    Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $ruta
}
$suyo = (Get-FileHash $ruta -Algorithm SHA256).Hash.ToLower()
if ($suyo -ne $sha) { throw "${nombre}: el SHA-256 no coincide ($suyo). Borralo y vuelve a intentarlo." }
$carpeta = Join-Path $Destino "SDL3-$version"
if (Test-Path $carpeta) { Remove-Item -Recurse -Force $carpeta }
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::ExtractToDirectory($ruta, (Resolve-Path $Destino).Path)
Write-Host "Listo en $carpeta"
