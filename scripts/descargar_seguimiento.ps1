# Descarga lo que necesita el seguimiento de cámara y que no va en Git: ONNX Runtime con
# DirectML (MIT, Microsoft, del NuGet oficial) y los pesos de YOLOX tiny y nano
# (Megvii-BaseDetection/YOLOX, Apache 2.0). Comprueba el SHA-256 de cada archivo.
# Después hay que volver a configurar y compilar.
#   scripts\descargar_seguimiento.ps1 [-Descargas <carpeta>] [-Destino <carpeta>] [-ConFotoDePrueba]
param(
    [string]$Descargas = "$env:TEMP\seguimiento-descargas",
    [string]$Destino = "$PSScriptRoot\..\recursos\seguimiento",
    [switch]$ConFotoDePrueba
)
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$yolox = "https://github.com/Megvii-BaseDetection/YOLOX"
$archivos = @(
    @{ nombre = "onnxruntime-directml-1.24.4.zip"; sha = "57e9f11b73437bef7a309496135d4c1f96b1a8e9ddba60013fa27bfc1d788681"
       url = "https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime.directml/1.24.4/microsoft.ml.onnxruntime.directml.1.24.4.nupkg" },
    @{ nombre = "yolox_tiny.onnx"; sha = "427cc366d34e27ff7a03e2899b5e3671425c262ea2291f88bb942bc1cc70b0f7"
       url = "$yolox/releases/download/0.1.1rc0/yolox_tiny.onnx" },
    @{ nombre = "yolox_nano.onnx"; sha = "c789161ed43c8269fcd4e67c67eeeb4e80c622da2eb296a20bc6007bd18a0b7d"
       url = "$yolox/releases/download/0.1.1rc0/yolox_nano.onnx" }
)
# Solo para pruebas_detector: la imagen de ejemplo del repositorio de YOLOX.
if ($ConFotoDePrueba) {
    $archivos += @{ nombre = "demo.png"; sha = "5930d019f0f4bbdbc66a702a2309d4a9c115f47366009d87dec6a80e7774c12e"
        url = "https://raw.githubusercontent.com/Megvii-BaseDetection/YOLOX/0.1.1rc0/assets/demo.png" }
}

New-Item -ItemType Directory -Force $Descargas, $Destino | Out-Null
foreach ($a in $archivos) {
    $ruta = Join-Path $Descargas $a.nombre
    if (-not (Test-Path $ruta)) {
        Write-Host "Descargando $($a.nombre)..."
        Invoke-WebRequest -UseBasicParsing -Uri $a.url -OutFile $ruta
    }
    $suyo = (Get-FileHash $ruta -Algorithm SHA256).Hash.ToLower()
    if ($suyo -ne $a.sha) { throw "$($a.nombre): el SHA-256 no coincide ($suyo). Bórralo y vuelve a intentarlo." }
    if ($a.nombre -like "*.zip") {
        $onnx = Join-Path $Destino "onnxruntime"
        if (Test-Path $onnx) { Remove-Item -Recurse -Force $onnx }
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        [IO.Compression.ZipFile]::ExtractToDirectory($ruta, $onnx)
    } else {
        Copy-Item $ruta $Destino -Force
    }
}
Write-Host "Listo en $Destino"
