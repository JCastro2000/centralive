# Comprobaciones en el PC de la iglesia. No instala nada.
# Los parametros sirven para probarlo sin nadie delante.
param([string]$Ip, [int]$Puerto = 5678, [switch]$Mover, [int]$Memoria = -1,
      [int]$PuertoWeb = 8095, [int]$EsperaWeb = 120, [switch]$Auto, [string]$Informe)
$ErrorActionPreference = 'Stop'
if (-not $Informe) { $Informe = Join-Path $PSScriptRoot ("informe-{0:yyyyMMdd-HHmmss}.txt" -f (Get-Date)) }
function Anotar($t, $color = 'Gray') { Write-Host $t -ForegroundColor $color; Add-Content -LiteralPath $Informe -Value $t -Encoding UTF8 }
function Titulo($t) { Anotar ''; Anotar "=== $t ===" 'Cyan' }
function Preguntar($t) { if ($Auto) { return '' }; return (Read-Host $t).Trim() }
function Paso($nombre, [scriptblock]$que) {
    Titulo $nombre
    try { & $que } catch { Anotar "ERROR: $($_.Exception.Message)" 'Red' }
}

Anotar "Informe de comprobaciones - $(Get-Date -Format 'dd-MM-yyyy HH:mm')"

Paso '1. Equipo' {
    $so = Get-CimInstance Win32_OperatingSystem
    Anotar "Windows: $($so.Caption) $($so.Version)"
    Anotar "Procesador: $((Get-CimInstance Win32_Processor | Select-Object -First 1).Name)"
    Get-CimInstance Win32_VideoController | ForEach-Object { Anotar "Grafica: $($_.Name) (controlador $($_.DriverVersion))" }
    Anotar "Memoria: $([math]::Round((Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory/1GB)) GB"
    Anotar "Libre en C: $([math]::Round((Get-PSDrive C).Free/1GB)) GB"
    Add-Type -AssemblyName System.Windows.Forms
    foreach ($p in [Windows.Forms.Screen]::AllScreens) {
        Anotar "Pantalla: $($p.DeviceName) $($p.Bounds.Width)x$($p.Bounds.Height) en ($($p.Bounds.X),$($p.Bounds.Y)) principal=$($p.Primary)"
    }
}

Paso '2. Camaras y audio que ve Windows' {
    Get-PnpDevice -PresentOnly | Where-Object { $_.Class -in 'Camera', 'Image' } | ForEach-Object { Anotar "Camara: $($_.FriendlyName) [$($_.Status)]" }
    Get-PnpDevice -PresentOnly -Class AudioEndpoint | ForEach-Object { Anotar "Audio: $($_.FriendlyName) [$($_.Status)]" }
    $asio = @(Get-ChildItem 'HKLM:\SOFTWARE\ASIO' -ErrorAction SilentlyContinue)
    if ($asio) { $asio | ForEach-Object { Anotar "ASIO: $($_.PSChildName)" } } else { Anotar 'ASIO: ningun controlador instalado' 'Yellow' }
}

function Hex([byte[]]$b) { return (($b | ForEach-Object { $_.ToString('X2') }) -join ' ') }
function Enviar($udp, [byte[]]$b) { [void]$udp.Send($b, $b.Length) }
function Recibir($udp, [int]$ms) {
    $udp.Client.ReceiveTimeout = [math]::Max(1, $ms)
    $de = New-Object Net.IPEndPoint ([Net.IPAddress]::Any), 0
    try { return , $udp.Receive([ref]$de) } catch { return $null }
}
function Consultar($udp, $nombre, [byte[]]$b) {
    while ($udp.Available) { [void](Recibir $udp 50) }
    Enviar $udp $b
    $r = Recibir $udp 1000
    if ($r) { Anotar "$nombre -> $(Hex $r)" 'Green' } else { Anotar "$nombre -> sin respuesta" 'Yellow' }
    return , $r
}
# Espera la confirmacion de "movimiento terminado" (90 5x FF)
function EsperarFin($udp, [int]$ms) {
    $t = [Diagnostics.Stopwatch]::StartNew()
    while ($t.ElapsedMilliseconds -lt $ms) {
        $r = Recibir $udp ($ms - $t.ElapsedMilliseconds)
        if ($r) {
            Anotar ("  {0,5} ms: {1}" -f $t.ElapsedMilliseconds, (Hex $r))
            if ($r.Length -eq 3 -and ($r[1] -band 0xF0) -eq 0x50) { return $true }
        }
    }
    return $false
}

Paso '3. Camara PTZ' {
    if (-not $Ip) {
        $Ip = Preguntar 'IP de la camara (Enter = 192.168.1.50, "no" = saltar)'
        if ($Ip -eq 'no' -or $Auto) { Anotar 'Saltado'; return }
        if (-not $Ip) { $Ip = '192.168.1.50' }
        $p = Preguntar "Puerto (Enter = $Puerto)"; if ($p) { $Puerto = [int]$p }
    }
    Anotar "Camara en ${Ip}:$Puerto"
    $udp = New-Object Net.Sockets.UdpClient
    $udp.Connect($Ip, $Puerto)
    [byte[]]$parar = 0x81, 1, 6, 1, 3, 3, 3, 3, 0xFF
    try {
        [void](Consultar $udp 'Version' (0x81, 9, 0, 2, 0xFF))
        [void](Consultar $udp 'Zoom' (0x81, 9, 4, 0x47, 0xFF))
        $pos = Consultar $udp 'Posicion' (0x81, 9, 6, 0x12, 0xFF)
        $sabePos = $pos -and $pos.Length -eq 11
        Anotar "Informa de su posicion: $(if ($sabePos) {'SI'} else {'NO'})"

        if (-not $Mover -and -not $Auto) {
            Anotar 'La prueba siguiente gira la camara 1 segundo. Cierra vMix y el seguimiento.'
            $Mover = (Preguntar 'Escribe SI para mover la camara') -eq 'SI'
        }
        if (-not $Mover) { Anotar 'Movimiento: saltado'; return }

        Anotar 'Giro lento a la derecha durante 1 segundo:'
        Enviar $udp (0x81, 1, 6, 1, 5, 3, 2, 3, 0xFF)
        Start-Sleep -Milliseconds 1000
        Enviar $udp $parar
        Start-Sleep -Milliseconds 400
        $pos2 = Consultar $udp 'Posicion despues' (0x81, 9, 6, 0x12, 0xFF)
        if ($sabePos -and $pos2) { Anotar "La posicion cambio: $(if ((Hex $pos) -ne (Hex $pos2)) {'SI'} else {'NO'})" }

        if ($sabePos) {
            Anotar 'Vuelta a la posicion inicial:'
            [byte[]]$ir = @(0x81, 1, 6, 2, 5, 5) + $pos[2..9] + 0xFF
            Enviar $udp $ir
            Anotar "Avisa al terminar de moverse: $(if (EsperarFin $udp 15000) {'SI'} else {'NO'})"
            [void](Consultar $udp 'Posicion final' (0x81, 9, 6, 0x12, 0xFF))
        } else {
            Anotar 'Vuelve a encuadrar la camara a mano: no informa de su posicion.' 'Yellow'
        }

        if ($Memoria -lt 0 -and -not $Auto) {
            $m = Preguntar 'Memorias: numero de una posicion que NO uses, se sobrescribira (Enter = saltar)'
            if ($m) { $Memoria = [int]$m }
        }
        if ($Memoria -ge 0 -and $Memoria -le 127) {
            Anotar "Guardar y llamar la posicion ${Memoria}:"
            Enviar $udp (0x81, 1, 4, 0x3F, 1, $Memoria, 0xFF)
            Anotar "  Guardar confirmado: $(EsperarFin $udp 3000)"
            Enviar $udp (0x81, 1, 6, 1, 5, 3, 2, 3, 0xFF); Start-Sleep -Milliseconds 1000; Enviar $udp $parar
            Start-Sleep -Milliseconds 400; while ($udp.Available) { [void](Recibir $udp 50) }
            Enviar $udp (0x81, 1, 4, 0x3F, 2, $Memoria, 0xFF)
            Anotar "  Llamar confirmado: $(EsperarFin $udp 15000)"
        } else { Anotar 'Memorias: saltado' }
    } finally {
        # Pase lo que pase, la camara queda quieta
        try { if ($Mover) { Enviar $udp $parar; Start-Sleep -Milliseconds 50; Enviar $udp $parar } } catch {}
        $udp.Close()
    }
}

Paso '4. Telefono por Wi-Fi' {
    $ips = @([Net.NetworkInformation.NetworkInterface]::GetAllNetworkInterfaces() | Where-Object { $_.OperationalStatus -eq 'Up' -and $_.GetIPProperties().GatewayAddresses.Count } |
        ForEach-Object { $_.GetIPProperties().UnicastAddresses } | Where-Object { $_.Address.AddressFamily -eq 'InterNetwork' } | ForEach-Object { $_.Address.ToString() })
    $srv = New-Object Net.Sockets.TcpListener ([Net.IPAddress]::Any), $PuertoWeb
    $srv.Start()
    try {
        Anotar 'Conecta el telefono al mismo Wi-Fi y abre en su navegador:' 'White'
        $ips | ForEach-Object { Anotar "    http://${_}:$PuertoWeb" 'White' }
        Anotar "Si Windows pregunta por el cortafuegos, permite redes privadas. Espero $EsperaWeb segundos."
        $propias = $ips + '127.0.0.1'
        $t = [Diagnostics.Stopwatch]::StartNew(); $visto = $false; $local = $false
        while (-not $visto -and $t.Elapsed.TotalSeconds -lt $EsperaWeb) {
            if (-not $srv.Pending()) { Start-Sleep -Milliseconds 100; continue }
            $c = $srv.AcceptTcpClient()
            try {
                $c.ReceiveTimeout = 2000; $c.SendTimeout = 2000
                $s = $c.GetStream(); $buf = New-Object byte[] 4096; [void]$s.Read($buf, 0, 4096)
                $html = '<!doctype html><meta charset=utf-8><meta name=viewport content="width=device-width"><h1>Funciona</h1><p>El telefono llega al PC. Ya puedes cerrar esta pagina.</p>'
                $r = [Text.Encoding]::UTF8.GetBytes("HTTP/1.1 200 OK`r`nContent-Type: text/html; charset=utf-8`r`nContent-Length: $($html.Length)`r`nConnection: close`r`n`r`n$html")
                $s.Write($r, 0, $r.Length)
                $de = $c.Client.RemoteEndPoint.Address.ToString()
                if ($propias -contains $de) { if (-not $local) { Anotar 'Abierto desde este mismo PC (no cuenta: usa el telefono)' 'Yellow' }; $local = $true } else { $visto = $true }
            } catch {} finally { $c.Close() }
        }
        Anotar "Un telefono pudo entrar: $(if ($visto) {'SI'} else {'NO'})" $(if ($visto) { 'Green' } else { 'Yellow' })
        Get-NetConnectionProfile -ErrorAction SilentlyContinue | ForEach-Object { Anotar "Tipo de red en Windows: $($_.NetworkCategory)" }
    } finally { $srv.Stop() }
}

Titulo 'Listo'
Anotar "Informe guardado en: $Informe" 'Green'
Anotar 'Falta a mano: fotos de la configuracion de audio y salidas de vMix, y de la pantalla USB de la mesa; y un video de unos minutos de la PTZ.'
