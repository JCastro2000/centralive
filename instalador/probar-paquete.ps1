# Descomprime el ZIP en una carpeta nueva con espacios y tildes, abre el programa desde
# alli en un escritorio que no se ve, con un PATH minimo, y comprueba que ninguna
# biblioteca venga de la compilacion ni de Visual Studio. Se lanza con el turno:
#   C:\dev\ramas\turno.ps1 <rama> paquete
param(
    [Parameter(Mandatory)][string]$Compilacion,
    [string]$Capturas
)
$ErrorActionPreference = 'Stop'
$salida = Join-Path $Compilacion 'distribucion'
& "$PSScriptRoot\armar.ps1" -Compilacion $Compilacion -Salida $salida
$zip = Get-ChildItem "$salida\Transmision-*-USB.zip" | Sort-Object LastWriteTime | Select-Object -Last 1
# Con las letras por su numero: este archivo lo lee PowerShell como ANSI.
$prueba = Join-Path $env:TEMP "Prueba de paquete $([char]0xF1)and$([char]0xFA) $PID"
$lanzador = "$Compilacion\programa\bin\64bit\lanzador.exe"
$path = $env:PATH
try {
    Expand-Archive -LiteralPath $zip.FullName -DestinationPath $prueba
    $programa = (Get-ChildItem $prueba -Directory | Select-Object -First 1).FullName
    $png = Join-Path $prueba 'captura.png'
    $lista = Join-Path $prueba 'modulos.txt'
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    Push-Location $env:SystemRoot
    try {
        & $lanzador "$programa\bin\64bit\transmision.exe" --config "$prueba\datos" --ejemplo --captura $png --modulos $lista |
            Out-Host
        $codigo = $LASTEXITCODE
    } finally { Pop-Location }
    if ($codigo -ne 0) { throw "El programa del paquete salio con codigo $codigo" }
    if (-not (Test-Path -LiteralPath $png)) { throw 'No hay captura del programa del paquete.' }
    $modulos = Get-Content -LiteralPath $lista -Encoding UTF8
    $propios = @($modulos | Where-Object { $_.StartsWith("$programa\", [StringComparison]::OrdinalIgnoreCase) })
    foreach ($necesario in 'obs.dll', 'Qt6Core.dll', 'qwindows.dll', 'image-source.dll') {
        if (-not ($propios | Where-Object { (Split-Path -Leaf $_) -eq $necesario })) { throw "$necesario no se cargo desde el paquete." }
    }
    $ajenos = @($modulos | Where-Object { $_ -match '^[A-Za-z]:\\dev\\|Visual Studio|\\Windows Kits\\' })
    if ($ajenos) { $ajenos; throw 'El programa del paquete carga bibliotecas de fuera.' }
    # Las de Visual C++ tienen que ser las que van en el paquete, no las de Windows.
    $sueltas = @($modulos | Where-Object { (Split-Path -Leaf $_) -match '^(msvcp140|vcruntime140)' -and $_ -notlike "$programa\*" })
    "Modulos cargados: $($modulos.Count), $($propios.Count) del paquete."
    if ($sueltas) { "Aviso: cargadas de Windows: $($sueltas -join ', ')" }
    if ($Capturas) {
        New-Item -ItemType Directory -Force $Capturas | Out-Null
        Copy-Item -LiteralPath $png (Join-Path $Capturas 'paquete.png')
    }
    'El paquete arranca desde una carpeta con espacios y tildes.'
} finally {
    $env:PATH = $path
    # La carpeta que creo este script.
    if (Test-Path -LiteralPath $prueba) { Remove-Item -Recurse -Force -LiteralPath $prueba }
}
