# Arma la carpeta que se reparte y el ZIP para llevar en un USB, y comprueba que un
# Windows recien instalado tenga todo lo que hace falta. No compila: se usa despues de
# compilar (docs/COMPILAR.md).
#
#   .\armar.ps1                        usa C:\dev\new-obs-build\app
#   .\armar.ps1 -Compilacion <carpeta> -Salida <carpeta>
#   .\armar.ps1 -Instalador <exe>      ademas escribe version.json para las actualizaciones
param(
    [string]$Compilacion = 'C:\dev\new-obs-build\app',
    [string]$Salida,
    [string]$Instalador,
    [switch]$SinZip
)
$ErrorActionPreference = 'Stop'
$raiz = Split-Path -Parent $PSScriptRoot
if (-not $Salida) { $Salida = Join-Path (Split-Path -Parent $Compilacion) 'distribucion' }
$version = [regex]::Match((Get-Content -Raw "$raiz\app\CMakeLists.txt"), 'project\(app VERSION ([\d.]+)').Groups[1].Value
if (-not $version) { throw 'No se encontro la version en app\CMakeLists.txt' }

if ($Instalador) {
    # Lo que se publica junto al instalador para que los PC lo encuentren.
    $f = Get-Item -LiteralPath $Instalador
    $json = [ordered]@{ version = $version; url = $f.Name; tamano = $f.Length
        sha256 = (Get-FileHash -LiteralPath $f.FullName -Algorithm SHA256).Hash.ToLower() } | ConvertTo-Json
    [IO.File]::WriteAllText((Join-Path $f.DirectoryName 'version.json'), $json)
    "version.json escrito junto a $($f.Name)"
    return
}

$programa = Join-Path $Compilacion 'programa'
$bin = Join-Path $programa 'bin\64bit'
if (-not (Test-Path "$bin\centralive.exe")) { throw "No esta compilado: falta $bin\centralive.exe" }

# Solo lo de esta version: se vacia lo que armo este mismo script la vez anterior.
$destino = Join-Path $Salida "Centralive-$version"
if (Test-Path $destino) {
    if (-not (Test-Path "$destino\VERSION.txt")) { throw "$destino existe y no lo armo este script: no se toca." }
    Remove-Item -Recurse -Force -LiteralPath $destino
}
$db = "$destino\bin\64bit"
New-Item -ItemType Directory -Force $db, "$destino\core", "$destino\data", "$destino\licencias" | Out-Null

# Los programas, segun programas.txt: nada entra ni se queda fuera sin estar declarado.
$lineas = Get-Content "$PSScriptRoot\programas.txt" | Where-Object { $_ -match '^\s*[^#\s]' } |
    ForEach-Object { $c, $n, $de = -split $_; [pscustomobject]@{ Clase = $c; Nombre = $n; De = $de } }
$compilados = @(Get-ChildItem -Recurse -File $programa -Filter *.exe)
$desconocidos = $compilados | Where-Object { $e = $_.Name; -not ($lineas | Where-Object { $e -like $_.Nombre }) }
if ($desconocidos) { throw "Ejecutables que no estan en instalador\programas.txt: $($desconocidos.Name -join ', ')" }
foreach ($l in $lineas | Where-Object { $_.Clase -in 'obligatorio', 'si-se-compila', 'opcional' }) {
    $exige = $l.Clase -eq 'obligatorio' -or
        ($l.Clase -eq 'si-se-compila' -and (Test-Path "$Compilacion\$([IO.Path]::GetFileNameWithoutExtension($l.Nombre)).vcxproj"))
    $hallado = $compilados | Where-Object Name -eq $l.Nombre | Select-Object -First 1
    if (-not $hallado) {
        if ($exige) { throw "Falta un programa obligatorio: $($l.Nombre)" }
        continue
    }
    # Los de core\ viajan con su modulo.
    if ($hallado.DirectoryName -eq (Get-Item $bin).FullName) { Copy-Item -LiteralPath $hallado.FullName $db }
}
# Las bibliotecas y los modelos que van junto a los programas.
Get-ChildItem -File $bin | Where-Object Extension -in '.dll', '.onnx', '.tflite', '.bin', '.dat' |
    Copy-Item -Destination $db
foreach ($carpeta in 'platforms', 'styles', 'imageformats', 'iconengines', 'tls') {
    if (-not (Test-Path "$bin\$carpeta")) { throw "Falta la carpeta de Qt $carpeta" }
    New-Item -ItemType Directory -Force "$db\$carpeta" | Out-Null
    Copy-Item "$bin\$carpeta\*.dll" "$db\$carpeta"
}
# Solo los modulos que carga el programa.
$lista = [regex]::Match((Get-Content -Raw "$raiz\app\motor\motor.cpp"), 'modulos\[\] = \{([^}]*)\}').Groups[1].Value
$modulos = [regex]::Matches($lista, '"([^"]+)"') | ForEach-Object { $_.Groups[1].Value }
if (-not $modulos) { throw 'No se encontro la lista de modulos en motor.cpp' }
foreach ($m in $modulos) { Copy-Item -Recurse "$programa\core\$m" "$destino\core\$m" }
foreach ($l in $lineas | Where-Object Clase -eq 'modulo') {
    if ((Test-Path "$programa\core\$($l.Nombre)") -and $l.Nombre -notin $modulos) {
        Copy-Item -Recurse "$programa\core\$($l.Nombre)" "$destino\core\$($l.Nombre)"
    }
}
Copy-Item -Recurse -Force "$programa\data\*" "$destino\data"
Get-ChildItem -Recurse -File $destino -Include *.pdb, *.lib, *.exp, *.ilk | Remove-Item -Force
# Las versiones de depuracion de los complementos de Qt (nombre acabado en «d»).
'platforms', 'styles', 'imageformats', 'iconengines', 'tls' | ForEach-Object { Get-ChildItem -File "$db\$_" -Filter *d.dll } |
    Where-Object { Test-Path (Join-Path $_.DirectoryName ($_.BaseName.Substring(0, $_.BaseName.Length - 1) + '.dll')) } |
    Remove-Item -Force

# Visual Studio: las bibliotecas de C++ (van junto al programa) y dumpbin.
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath
$redist = Get-ChildItem "$vs\VC\Redist\MSVC" -Directory | Where-Object Name -like '14.4*' | Sort-Object Name | Select-Object -Last 1
if (-not $redist) { $redist = Get-ChildItem "$vs\VC\Redist\MSVC" -Directory | Where-Object Name -match '^\d' | Sort-Object Name | Select-Object -Last 1 }
Copy-Item "$($redist.FullName)\x64\Microsoft.VC*.CRT\*.dll" $db
$dumpbin = Get-ChildItem "$vs\VC\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe" | Select-Object -Last 1

# Licencias.
Copy-Item -LiteralPath "$raiz\LICENSE" "$destino\licencias\GPL-2.0.txt"
$cache = Get-Content "$Compilacion\CMakeCache.txt"
foreach ($v in 'MOTOR_DEPS', 'MOTOR_DEPS_QT') {
    $deps = ($cache | Select-String "^${v}:[^=]*=(.+)$" | Select-Object -First 1).Matches.Groups[1].Value
    if (-not $deps -or -not (Test-Path "$deps\licenses")) { throw "No se encuentran las licencias de $v" }
    Copy-Item -Recurse -Force "$deps\licenses\*" "$destino\licencias"
}
# Chromium va con la página web: su licencia y los créditos de lo que lleva dentro.
if (Test-Path "$destino\core\obs-browser\libcef.dll") {
    $motor = ($cache | Select-String '^MOTOR_DIR:[^=]*=(.+)$' | Select-Object -First 1).Matches.Groups[1].Value
    $cef = Get-ChildItem "$motor\.deps" -Directory -Filter 'cef_binary_*' | Sort-Object Name | Select-Object -Last 1
    if (-not $cef) { throw 'No se encuentran las licencias de Chromium (cef_binary_*)' }
    New-Item -ItemType Directory -Force "$destino\licencias\cef" | Out-Null
    Copy-Item -LiteralPath "$($cef.FullName)\LICENSE.txt" "$destino\licencias\cef"
    # La lista de lo que lleva Chromium dentro pesa casi 20 MB sin comprimir.
    Compress-Archive -LiteralPath "$($cef.FullName)\CREDITS.html" -DestinationPath "$destino\licencias\cef\CREDITS.zip"
}
foreach ($necesario in 'core\win-dshow\data\obs-virtualcam-module64.dll', 'bin\64bit\tls\qschannelbackend.dll',
    'bin\64bit\salida_navegador.dll') {
    if (-not (Test-Path "$destino\$necesario")) { throw "Falta en el paquete: $necesario" }
}
Copy-Item -LiteralPath "$PSScriptRoot\TERCEROS.txt" "$destino\licencias"
# Lo que acompana a los programas que van.
foreach ($l in $lineas | Where-Object { $_.Clase -in 'junto', 'licencia' }) {
    if (-not (Test-Path "$db\$($l.De)")) { continue }
    if (-not (Test-Path "$bin\$($l.Nombre)")) { throw "Falta $($l.Nombre), que acompana a $($l.De)" }
    $a = if ($l.Clase -eq 'licencia') { "$destino\licencias" } else { $db }
    Copy-Item -LiteralPath "$bin\$($l.Nombre)" $a
}
Copy-Item -LiteralPath "$PSScriptRoot\LEEME.txt" $destino
[IO.File]::WriteAllText("$destino\VERSION.txt", "$version`r`n")
[IO.File]::WriteAllText("$destino\Abrir Centralive.bat", "@start `"`" `"%~dp0bin\64bit\centralive.exe`"`r`n")

# Cada importacion tiene que estar en el paquete o venir con Windows.
$propias = @{}
Get-ChildItem -Recurse -File $destino -Include *.dll | ForEach-Object { $propias[$_.Name.ToLower()] = $true }
$faltan = @()
$binarios = Get-ChildItem -Recurse -File $destino -Include *.exe, *.dll
foreach ($f in $binarios) {
    $deps = & $dumpbin.FullName /nologo /dependents $f.FullName | ForEach-Object { $_.Trim() } | Where-Object { $_ -match '^[\w.+-]+\.dll$' }
    foreach ($d in $deps) {
        $n = $d.ToLower()
        # ICU viene con Windows desde la 1903, aunque no la firme como suya.
        if ($propias[$n] -or $n -match '^(api|ext)-ms-' -or $n -in 'icu.dll', 'icuuc.dll', 'icuin.dll') { continue }
        $enWindows = Join-Path $env:SystemRoot "System32\$n"
        # Las de Visual C++ pueden estar en este PC y no en uno recien instalado.
        if ($n -notmatch '^(msvcp|vcruntime|concrt|vccorlib|vcomp|mfc|ucrtbased)\d*' -and (Test-Path $enWindows) -and
            (Get-Item $enWindows).VersionInfo.CompanyName -match 'Microsoft') { continue }
        $faltan += "$($f.Name) necesita $d"
    }
}
if ($faltan) { $faltan | Sort-Object -Unique; throw "Faltan dependencias: el paquete no sirve para un Windows limpio." }
"Dependencias: $($binarios.Count) binarios revisados, ninguna falta."

# Nada de este PC ni del culto.
$sobran = Get-ChildItem -Recurse -File $destino | Where-Object {
    $_.Name -match '\.(pdb|clave)$|^pruebas|^lanzador|^resistencia|^medir_|himnos\.json|biblia' -and $_.DirectoryName -notmatch '\\licencias' }
if ($sobran) { $sobran.FullName; throw 'Hay archivos que no deben ir.' }
$latin = [Text.Encoding]::GetEncoding(28591)
$prohibido = @($env:USERPROFILE, ($env:USERPROFILE -replace '\\', '/'), 'Mi unidad', 'dev\ramas', 'dev/ramas',
    'new-obs-build\app', 'new-obs-build/app') | Select-Object -Unique
$malos = @(); $delMotor = @()
foreach ($f in Get-ChildItem -Recurse -File $destino) {
    $bytes = [IO.File]::ReadAllBytes($f.FullName)
    $textos = $latin.GetString($bytes), [Text.Encoding]::Unicode.GetString($bytes)
    foreach ($p in $prohibido) {
        if ($textos[0].IndexOf($p, [StringComparison]::OrdinalIgnoreCase) -ge 0 -or
            $textos[1].IndexOf($p, [StringComparison]::OrdinalIgnoreCase) -ge 0) { $malos += "$($f.Name): $p" }
    }
    if ($textos[0] -match 'new-obs-build[\\/]motor') { $delMotor += $f.Name }
}
if ($delMotor) { "Aviso: llevan la carpeta donde se compilo el motor (sin datos personales): $($delMotor -join ', ')" }
if ($malos) { $malos; throw 'Hay rutas de este PC dentro del paquete.' }

$mb = [math]::Round((Get-ChildItem -Recurse -File $destino | Measure-Object Length -Sum).Sum / 1MB)
"Carpeta: $destino ($mb MB)"
if (-not $SinZip) {
    $zip = Join-Path $Salida "Centralive-$version-USB.zip"
    Compress-Archive -Path $destino -DestinationPath $zip -Force
    "ZIP: $zip ($([math]::Round((Get-Item $zip).Length / 1MB)) MB)"
    "SHA-256: $((Get-FileHash $zip -Algorithm SHA256).Hash.ToLower())"
}
