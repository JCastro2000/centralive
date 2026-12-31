# Compilar en Windows

Basado en las [instrucciones oficiales](https://github.com/obsproject/obs-studio/wiki/Build-Instructions-For-Windows) para OBS 33.0.3. Probado en este equipo el 24-12-2026: compila en unos 95 segundos sin avisos, abre y graba a 1080p.

## Requisitos

- Windows 10 1909 o posterior, o Windows 11
- Git
- CMake 4.4.4 (OBS pide 4.2 o posterior y desaconseja la 4.5.0-rc1)
- Visual Studio 2026, versión 18.7 o posterior, con:
  - MSVC v143, versión 14.44, para x64/x86, con su ATL. La guía de OBS menciona v145, pero la configuración de la 33.0.3 (`CMakePresets.json`) exige v143
  - SDK de Windows 11, 10.0.26100.0 o posterior

## Ubicación

El proyecto está en Google Drive, pero se compila en `C:\dev\new-obs-build`: la compilación genera miles de archivos y varios GB que Drive intentaría sincronizar. Todo lo que hay ahí se puede borrar y volver a generar.

- `app/`: compilación del programa propio.
- `motor/`: copia del motor de OBS, en la misma versión que `obs-studio/`.

## Pasos

```powershell
git clone --branch 33.0.3 --depth 1 --recurse-submodules --shallow-submodules https://github.com/obsproject/obs-studio.git C:\dev\new-obs-build\motor
```

Desde `C:\dev\new-obs-build\motor`:

```powershell
cmake --preset windows-x64
cmake --build --preset windows-x64 --config RelWithDebInfo
```

El primer comando descarga además las dependencias de OBS (Qt, FFmpeg, Chromium).

El programa queda en `build_x64\rundir\RelWithDebInfo\bin\64bit\obs64.exe`.

## Programa propio

Necesita el motor ya compilado (pasos anteriores). `MOTOR_DIR` es su carpeta; sin ella solo se compilan el núcleo y sus pruebas. Todo en PowerShell, desde la carpeta del proyecto:

```powershell
cmake -S app -B C:/dev/new-obs-build/app -G "Visual Studio 18 2026" -A x64 -T "v143,version=14.44" -DMOTOR_DIR=C:/dev/new-obs-build/motor -DCMAKE_PREFIX_PATH=C:/dev/new-obs-build/motor/.deps/obs-deps-qt6-2026-10-23-x64
cmake --build C:/dev/new-obs-build/app --config RelWithDebInfo --parallel 4 -- /nodeReuse:false
ctest --test-dir C:/dev/new-obs-build/app -C RelWithDebInfo --output-on-failure
C:/dev/new-obs-build/app/programa/bin/64bit/centralive.exe
```

Si el motor está en otro sitio o se compiló de otra forma: `MOTOR_COMPILACION` (predeterminada `MOTOR_DIR/build_x64`), `MOTOR_CONFIG`, `MOTOR_DEPS` y `MOTOR_DEPS_QT`.

El programa queda en `app\programa`, con la misma disposición que OBS (`bin\64bit`, `core`, `data`): se copian del motor sus bibliotecas y solo los módulos que se usan.

Las pruebas del motor (`pruebas_motor`) no abren ventanas ni dispositivos de sonido; generan sus medios con el `ffmpeg.exe` de las dependencias y duran unos 30 segundos. Necesitan una tarjeta gráfica con Direct3D 11.

Las pruebas de transmisión (`pruebas_transmision`, unos 40 segundos) envían a un `ffmpeg` que escucha en `127.0.0.1`; no salen del PC. Con la variable `CAPTURAS` puesta a una carpeta guardan imágenes de las pantallas.

Ninguna prueba muestra ventanas, quita el foco ni hace sonar los parlantes. Las que crean ventanas corren con `lanzador.exe` en un escritorio de Windows aparte, que nunca se muestra; `pruebas_ventana`, `pruebas_transmision`, `resistencia` y `centralive.exe --captura` o `--probar-sala` se niegan a arrancar (código 3) en el escritorio normal. CTest ya usa el lanzador y comprueba antes que los dos escritorios se distinguen.

### Cierres de golpe en las pruebas

Con `lanzador.exe --volcado <carpeta>` (o la variable `LANZADOR_VOLCADOS`, que `turno.ps1 probar` pone en `<compilación>\volcados`) el lanzador hace de depurador de lo que arranca y de sus hijos: si algo revienta, también por `abort` o memoria dañada, deja un `.dmp` y un `.txt` con la pila, y la escribe en la salida. `pruebas_cierres` (sin ventanas, unos 12 segundos) comprueba el volcado del programa, con el ayudante bien, muerto y colgado. `pruebas_cierre_programa` (unos 70 segundos, con `lanzador.exe`) hace caer `centralive.exe` entero y lo vuelve a abrir; usa la opción `--reventar`, que solo actúa con `--ejemplo` y fuera del escritorio del usuario.

No cortes una prueba con el `timeout` de Git Bash: manda salir al proceso desde fuera.

Para buscar memoria dañada: `turno.ps1 <rama>_asan configurar` y `compilar` (AddressSanitizer, `-DASAN=ON`, en su propia carpeta).

La prueba de resistencia no va en CTest. El lanzador necesita la ruta completa del programa:

```powershell
$bin = "C:\dev\new-obs-build\app\programa\bin\64bit"
& $bin\lanzador.exe $bin\resistencia.exe 10 | Out-Host
```

Las pruebas de la ventana (`pruebas_ventana`, unos 15 segundos) no usan la cámara. Como comparten la tarjeta gráfica con las del motor, CTest no las ejecuta a la vez.

Las pruebas del editor de composiciones (`pruebas_editor`, unos 12 segundos) tampoco usan la cámara. Las cuentas del editor (`lienzo`) se prueban sin el motor, dentro de `pruebas_nucleo`.

Las pruebas de los tipos de entrada y de la bóveda (`pruebas_tipos`, unos 30 segundos) generan sus fotos y videos en una carpeta temporal. El motor compila además `plugins/win-capture/cursor-capture.c` del código de OBS (el puntero en la captura de pantalla), y se generan `convertir_pdf.exe` y `guardian_ptz.exe` (para la cámara PTZ si el programa muere de golpe mientras la mueve), que tienen que ir junto a `centralive.exe`.

`pruebas_extras` (unos 80 segundos) cubre la página web, la cámara virtual, la repetición, la división y el corte de la grabación y las presentaciones. El navegador solo ve archivos locales y 127.0.0.1; la cámara virtual es una salida fingida (nada se registra) y el convertidor de PowerPoint lo hace la propia prueba. También prueba el navegador sin sus archivos, con sus procesos muertos a la fuerza y con páginas que no cargan (el certificado malo usa el `openssl.exe` de Git si está), y la repetición mientras se transmite. Con una carpeta como argumento guarda capturas.

Las pruebas de audio (`pruebas_audio`, unos 90 segundos) no abren micrófonos ni salidas de sonido: usan una fuente y unos dispositivos inventados.

`pruebas_himnos` usa letras y versículos inventados. Si está `recursos/himnario/himnos.json` (fuera de Git), además comprueba cuántos himnos trae y que se dividan sin perder texto, sin imprimir letras; si no está, se salta. Las capturas van a la carpeta que se le pase como argumento.

`pruebas_culto_nucleo` prueba sin pantalla el orden del culto, el análisis de programas mal leídos y el motor de las automatizaciones (con reloj falso). `pruebas_culto` lo prueba en la ventana; lee fotos que ella misma dibuja con el lector de Windows (`leer_foto.exe`, junto a `centralive.exe`) y se salta esa parte si el PC no tiene ningún idioma de lectura.

`pruebas_red` (sin ventanas ni motor) prueba el código QR, el servidor de los teléfonos con sus ataques, el filtro de las descargas y las actualizaciones; `pruebas_telefonos` lo prueba con la ventana. Las dos escuchan solo en `127.0.0.1` y usan `ytdlp_falso.exe`, sin internet. No necesitan el yt-dlp real.

Junto al programa se copian `ffmpeg.exe`, `ffprobe.exe` (de las dependencias, para unir los videos descargados) y `tls/qschannelbackend.dll` (para consultar y bajar las actualizaciones por HTTPS). `yt-dlp` y `Deno` no van en Git ni junto al programa: quedan en `herramientas/`, dentro de la carpeta de datos. Se instalan desde «Teléfonos», «Instalar o actualizar», o con `scripts\descargar-herramientas.ps1` (versiones fijas y SHA-256).

`pruebas_inicio` (asistente, vista de entradas, micrófono ambiente, MIDI y actualizaciones) usa cámaras, micrófono, teclado MIDI y salidas inventados, y un servidor en `127.0.0.1`.

Para repartir el programa, `instalador\armar.ps1` arma la carpeta y el ZIP para USB y comprueba que no falte ninguna dependencia; ver [instalador/README.md](../instalador/README.md).

El himnario no se copia al programa: se importa desde el panel «Himnos» y queda en la carpeta de datos (`himnos/`), igual que las Biblias (`biblias/`).

SQLite 3.55.0 (amalgama oficial de sqlite.org, dominio público) va en `app/terceros/sqlite` y solo se usa para leer Biblias de otros programas.

El módulo `obs-browser` con Chromium agrega unos 400 MB al programa instalado (sin los `.pdb`) y unos 200 MB de memoria con una página abierta; no se carga hasta que se usa la primera. `convertir_oficina.exe`, `vigilante.exe` y `salida_navegador.dll` tienen que ir junto a `centralive.exe`. `vigilante.exe` duerme mientras el programa corre, sin conectarse a él; si el programa falla, este le avisa y el ayudante guarda en `volcados/`, dentro de la carpeta de datos, los tres últimos (volcado pequeño y pila, sin descargar símbolos). Si el ayudante no está o se atasca, el programa se cierra igual (espera 5 segundos como mucho). **Sin volcado:** los fallos rápidos de Windows (`__fastfail`, como memoria dañada 0xc0000374 o los 0xc0000409 que no vienen de `abort` del programa) no pasan por el programa; al volver a abrir sí se avisa del cierre inesperado. `salida_navegador.dll` evita que el módulo del navegador acabe en `abort` si el proceso sale sin apagar el motor. El registro de la cámara virtual está en `instalador/CAMARA_VIRTUAL.md`.

CTest completo tarda unos 175 segundos: las de transmisión, cambios, fuentes, tipos, audio, apoyo (aviso de patente, atajos e informe), himnos (himnos y Biblia), extras, cámara e inicio corren a la vez (`lanzador.exe --juntos`), y por eso aparecen como una sola.

`pruebas_retorno` (con `lanzador.exe`, dentro de las que corren a la vez) prueba el retorno y la sala en una ventana para ClickShare: píxeles de cada salida, monitor que desaparece y vuelve, ventana tapada y minimizada; la pantalla del escritorio oculto hace de segundo monitor. Con una carpeta como argumento guarda capturas.

`pruebas_canal` (unos 15 segundos, sin ventanas ni motor) prueba la conexión con el canal de YouTube, los horarios y las miniaturas contra un Google y un YouTube fingidos en `127.0.0.1` (`app/pruebas/youtube_falso.h`): nada sale del PC ni abre el navegador. `pruebas_preparacion` (con `lanzador.exe`, dentro de las que corren a la vez) prueba la página de preparación y la del canal en la ventana; con una carpeta como argumento guarda capturas.

`pruebas_camara` (unos 80 segundos) maneja la cámara PTZ contra una cámara inventada en `127.0.0.1` (`app/pruebas/camara_falsa.h`), que puede callarse, tardar, perder paquetes o responder errores: la conexión, la parada garantizada, la página, las posiciones y el cambio a la cámara general. La búsqueda se prueba con una lista de direcciones puesta por la prueba: ningún paquete sale del PC. Como las demás con ventana, corre con `lanzador.exe`, y con una carpeta como argumento guarda capturas. Los mensajes VISCA y el ritmo de las órdenes se prueban sin red dentro de `pruebas_nucleo`.

Para probar a mano sin cámara queda `pruebas/simuladores/camara_visca.py` (`python -I camara_visca.py`; en el programa, IP `127.0.0.1` y puerto 5678).

`medir_arrastre.exe` (también con `lanzador.exe`) envía 1000 movimientos de ratón por segundo al editor durante 5 segundos mientras graba, y muestra cuánto se retuvieron los gráficos y los cuadros atrasados.

Para revisar el aspecto sin usar el programa (también en el escritorio aparte):

```powershell
& $bin\lanzador.exe $bin\centralive.exe --ejemplo --captura C:\dev\new-obs-build\capturas\principal.png | Out-Host
& $bin\lanzador.exe $bin\centralive.exe --ejemplo --escena menu --captura C:\dev\new-obs-build\capturas\menu.png | Out-Host
& $bin\lanzador.exe $bin\centralive.exe --ejemplo --escena video --captura C:\dev\new-obs-build\capturas\video-al-aire.png --probar-sala C:\dev\new-obs-build\capturas\sala.png | Out-Host
```

`--probar-sala` abre la sala dos segundos en ese escritorio y guarda su imagen; no comprueba cómo se ve en los monitores de verdad.

El programa guarda sus ajustes en `%APPDATA%\Centralive` (cambiable con `--config`) y no usa la configuración de OBS.

Antes se llamaba «Transmision»: si `%APPDATA%\Centralive` todavía no tiene ajustes y `%APPDATA%\Transmision` existe, al abrir sin `--config` se copian una sola vez (`nucleo/anteriores`), con las rutas guardadas cambiadas a la carpeta nueva. La anterior no se toca.

El ícono y los datos de versión de cada `.exe` salen de `cmake/recursos.cmake`; la versión, de `project(app VERSION …)` en `app/CMakeLists.txt`.

## Control de juego (cámara PTZ)

Antes de configurar, descargar SDL 3.4.22 oficial, que no va en Git (unos 17 MB, a `recursos/mando`); el paquete lo exige:

```
powershell -ExecutionPolicy Bypass -File scripts/descargar_mando.ps1
```

Licencia zlib. `SDL3.dll` y `SDL3-LICENSE.txt` se copian junto al programa y van en el paquete. La biblioteca se carga al usarla: si falta o falla, el programa abre igual y Configuración, «Control de juego», lo dice. Sin la descarga, todo lo demás compila igual. `pruebas_mando_nucleo` es la lógica sin pantalla; `pruebas_mando` (con `lanzador.exe`) lo prueba unido al programa con mandos virtuales de SDL, sin leer nunca los controles del PC, y la cámara inventada.

## Seguimiento de cámara (opcional)

Antes de configurar, descargar lo que no va en Git (unos 36 MB, a `recursos/seguimiento`):

```powershell
powershell -ExecutionPolicy Bypass -File scripts/descargar_seguimiento.ps1
```

Son ONNX Runtime 1.24.4 con DirectML (MIT) y los pesos YOLOX tiny y nano (repositorio de Megvii, Apache 2.0). Con ellos se compila `seguimiento.exe` y se copian junto al programa la biblioteca, el modelo y los avisos de sus licencias (`onnxruntime-LICENSE.txt`, `onnxruntime-avisos.txt`, `seguimiento-LICENCIA-YOLOX.txt`), que deben ir con el programa al instalarlo; sin ellos todo lo demás compila igual y el programa dice que el seguimiento no está instalado. DirectML.dll es la de Windows; si falta o es antigua, se analiza con el procesador. Si aun así el ayudante se cae con la tarjeta (antes de estar listo, o dos veces en un minuto), el programa lo relanza con el procesador hasta que se cierre y la página lo dice («Usando el procesador»).

`pruebas_seguimiento` (unos 5 segundos) usa un simulador y un ayudante sin detector. `pruebas_seguimiento_camara` (menos de 30 segundos, con `lanzador.exe`) lo prueba unido al programa: la ventana, la cámara inventada y ese ayudante, incluidas las paradas con la ventana colgada, el ayudante muerto y el programa muerto. `pruebas_detector` usa la imagen de ejemplo de YOLOX (`-ConFotoDePrueba`) y, sin ella, se salta.

## Probar el motor sin tocar tu OBS

`--portable` guarda la configuración junto al programa compilado y `--multi` permite abrirlo aunque haya otro. Desde `build_x64\rundir\RelWithDebInfo\bin\64bit`:

```powershell
.\obs64.exe --portable --multi --disable-updater
```

Los avisos de `aja.dll`, `decklink.dll` y NVIDIA Audio/Video Effects en el registro son normales: buscan equipos o programas que este PC no tiene.

## Si el PC se apaga o se cuelga al compilar

Pueden quedar archivos vacíos aunque tengan el tamaño correcto. Pasó el 22-12-2026 con dos archivos de Chromium en `motor/.deps`. Conviene compararlos con los `.zip` originales de esa carpeta, o borrar `.deps` y volver a configurar. En `build_x64` y `build_x86` quedaron vacíos casi 800 archivos: se borran las dos carpetas y se configura de nuevo.
