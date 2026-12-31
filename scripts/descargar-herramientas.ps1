# Descarga yt-dlp y Deno, que el programa usa para bajar videos, de sus publicaciones
# oficiales en GitHub, y comprueba su SHA-256. No van a Git. El programa también puede
# instalarlos y actualizarlos desde «Teléfonos», «Instalar o actualizar».
#
#   .\scripts\descargar-herramientas.ps1 [-Destino <carpeta>]
#
# yt-dlp: Unlicense (el .exe incluye componentes GPLv3+). Deno: MIT.
param([string]$Destino = "$env:APPDATA\Centralive\herramientas")

$ErrorActionPreference = "Stop"
# Con ajustes del nombre anterior sin traer, crear la carpeta aqui impediria copiarlos.
if (-not $PSBoundParameters.ContainsKey("Destino") -and (Test-Path "$env:APPDATA\Transmision") -and
    -not (Test-Path "$env:APPDATA\Centralive")) { throw "Abre Centralive una vez antes, para que traiga tus ajustes anteriores." }
$ProgressPreference = "SilentlyContinue"
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$piezas = @(
    @{ Nombre = "yt-dlp"; Version = "2026.12.12"; Archivo = "yt-dlp.exe"; Ejecutable = "yt-dlp.exe"
       Url = "https://github.com/yt-dlp/yt-dlp/releases/download/2026.12.12/yt-dlp.exe"
       Sha256 = "4ecf269cf8d492df9a1e5c8b52658a2b531bb18cb7739045229707fa3d8c76b6" },
    @{ Nombre = "deno"; Version = "v2.9.10"; Archivo = "deno-x86_64-pc-windows-msvc.zip"; Ejecutable = "deno.exe"
       Url = "https://github.com/denoland/deno/releases/download/v2.9.10/deno-x86_64-pc-windows-msvc.zip"
       Sha256 = "a450f28de01bcad49005eb4a1963883e871c19a0a1f642292882e5d079f3482d" }
)

New-Item -ItemType Directory -Force $Destino | Out-Null
foreach ($p in $piezas) {
    $temporal = Join-Path ([IO.Path]::GetTempPath()) ([Guid]::NewGuid().ToString("N"))
    New-Item -ItemType Directory $temporal | Out-Null
    try {
        $descarga = Join-Path $temporal $p.Archivo
        Write-Output "Descargando $($p.Nombre) $($p.Version)..."
        Invoke-WebRequest -Uri $p.Url -OutFile $descarga -UseBasicParsing
        $real = (Get-FileHash $descarga -Algorithm SHA256).Hash
        if ($real -ne $p.Sha256) { throw "$($p.Nombre): el SHA-256 no coincide ($real). No se instala." }
        if ($p.Archivo.EndsWith(".zip")) {
            Expand-Archive $descarga $temporal
            $descarga = Join-Path $temporal $p.Ejecutable
        }
        Copy-Item $descarga (Join-Path $Destino $p.Ejecutable) -Force
        [IO.File]::WriteAllText((Join-Path $Destino "$($p.Nombre).version"), $p.Version)
    } finally {
        Remove-Item $temporal -Recurse -Force
    }
}
Write-Output "Listo en $Destino"
