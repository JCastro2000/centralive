# Funciones básicas: lista de control

Lo que cualquier operador de vMix u OBS da por hecho. Ninguna etapa se cierra, ni se pide una prueba en la iglesia, sin repasar aquí sus filas. **Estado:** ⬜ por hacer, 🟨 a medias o sin botón, 🟦 funciona en la ventana y pasa las pruebas automáticas, ✅ probado por una persona con equipos reales.

Comparado el 22-12-2026 con OBS 33.0.3 (sus 102 acciones de menú, 153 textos de configuración, fuentes y atajos, leídos del código) y con el manual de vMix 28 (entradas, controles de video, listas, fotos, triggers, mezclador, presets, pantalla completa y opciones). Del manual no se leyeron las subpáginas de grabación, transmisión y presets.

## Videos y audios (etapa 3)

| Función | Cómo será | Estado |
|---|---|---|
| Reproducir, pausar, volver al inicio | Bajo el previo y bajo cada salida cuando hay un video; también en su recuadro de la bóveda | 🟦 |
| Barra de posición | Arrastrar o clic; saltos de 10 s | 🟦 |
| Tiempo transcurrido, total y **restante** | En los monitores y en el recuadro; el restante se resalta en los últimos 10 s | 🟦 |
| Al ponerlo en previo | Queda en pausa en su punto de inicio y sin sonar | 🟦 |
| Al lanzarlo | Empieza solo, junto con la transición | 🟦 |
| Si ya está al aire y se lanza a otra salida | Sigue donde va, no se reinicia | 🟦 |
| Al quitarlo del aire | Se detiene y vuelve al inicio; opción de conservar la posición | 🟦 |
| Al terminar | Se queda en el último cuadro. Opciones: repetir, volver a lo anterior, ir a otra entrada o negro | 🟦 |
| Punto de inicio y de fin | Para usar solo un trozo | 🟦 |
| Volumen propio | En sus ajustes y en el mezclador | 🟦 |
| Lista de videos o canciones | Orden, avance automático, repetir la lista, saltar elementos | 🟦 falta probar solo con audios |

## Tipos de entrada (etapa 3, salvo indicación)

| Tipo | Uso | Estado |
|---|---|---|
| Cámara o capturadora | PTZ, webcam | 🟨 falta probar con una real |
| Seguimiento automático con la PTZ | Elegir a la persona y que la cámara la siga | 🟨 en la página de la cámara, con atajo para pausar; falta probar con la cámara real |
| Video, imagen, texto | | 🟦 |
| Fotos en secuencia | A mano o con tiempo | 🟦 |
| Audio | Música de fondo antes del culto. Suena sin quitar la imagen y se detiene aparte | 🟦 |
| Color | Fondo liso o negro | 🟦 |
| Pantalla o ventana | Mostrar otro programa | 🟨 falta probar con pantallas y programas reales |
| Página web | Dirección o archivo del PC, tamaño, CSS, fondo transparente, sonido por el mezclador, actualizar y qué hacer al dejar de verse. Sin cámara, micrófono ni control del programa. Si no carga, queda sin verse y se avisa. Si su proceso se cierra, se avisa y se recarga sola una vez (no se detecta una página colgada) | 🟦 |
| Cuenta regresiva y reloj | "Comenzamos en 5:00"; al llegar a cero puede pasar sola a la cámara | 🟦 falta la hora fija en marcha |
| Título con plantilla | Nombre y cargo del orador; se cambia el texto sin rehacer el diseño | 🟦 |
| Presentación PDF o PowerPoint | Avanzar láminas. PDF directo; PowerPoint se convierte al agregarlo y necesita PowerPoint instalado. Sin animaciones (etapa 6) | 🟨 falta probar la conversión con PowerPoint o LibreOffice reales |
| Cámara por red (RTSP, SRT) | | 🟨 falta probar RTSP real |
| Entrada de audio | Mesa, micrófono (etapa 4) | 🟨 falta probar con un micrófono y la mesa |

## Himnos y Biblia (etapa 6)

| Función | Estado |
|---|---|
| Himno por número, título o letra; avance con el teclado o un mando | 🟦 falta con un mando real |
| Pantalla completa en la sala y franja en YouTube, con estilo propio | 🟦 falta en el proyector |
| Corregir, agregar y quitar himnos sin tocar el original | 🟦 |
| Versículos por cita, rango o palabras; varias versiones | 🟦 |
| Importar Zefania, OpenSong, OSIS, USFM y USX | 🟨 falta un archivo real |
| Importar MyBible y MySword (y e-Sword sin cifrar) | 🟦 falta un archivo real |
| Micrófono ambiente automático en los himnos | 🟦 falta con la mesa real |

## Teléfonos, enlaces y descargas

| Función | Estado |
|---|---|
| Página para el teléfono en el Wi-Fi, con código QR; claves de Ayudante y Operador; ver, expulsar y bloquear | 🟨 falta probar con teléfonos, Wi-Fi y cortafuegos reales |
| Recibir fotos, videos y enlaces en «Recibidos»; nada sale al aire solo | 🟨 falta probar con un teléfono real |
| Pegar una imagen o un enlace con Ctrl+V | 🟦 |
| Himnos, versículos, patente, lanzar, negro, logo y controles de video desde el teléfono | 🟨 falta probar con un teléfono real |
| Posiciones de la PTZ y detener desde el teléfono | 🟨 falta probar con la cámara real |
| Orden del culto en el teléfono (Siguiente, Anterior, tocar un punto) y automatizaciones con «Detener»; el Ayudante solo lo ve | 🟨 falta probar con un teléfono real |
| Leer como orden del culto una foto recibida, con la revisión de siempre | 🟨 falta probar con la foto real de un programa |
| Botón «General / PTZ» (poner la general para mover la PTZ sin que se vea) | 🟦 en la página de la cámara, control de juego, atajo, MIDI, automatizaciones y teléfono; falta con cámaras reales |
| Control de Xbox, PlayStation u otro para la cámara PTZ, sin x360ce | 🟨 probado con mandos virtuales; falta con un control real y la cámara |
| Pausar el seguimiento desde el teléfono | 🟦 con la cámara PTZ configurada; falta probarlo con la cámara real |
| Descargar videos de enlaces con yt-dlp: porcentaje, cancelar, reintentar, cola y actualización comprobada | 🟨 probado con un yt-dlp fingido; falta con el real y YouTube |

## Bóveda y edición (etapa 3)

| Función | Estado |
|---|---|
| Nuevo, abrir, guardar, guardar como, recientes y plantillas de culto | 🟦 |
| Guardado automático y abrir el último al iniciar | 🟦 |
| Copias anteriores y recuperación si el archivo se daña | 🟦 |
| Deshacer y rehacer | 🟦 |
| Renombrar, mover, quitar | 🟦 |
| Duplicar; copiar y pegar filtros | 🟦 |
| Cambiar el archivo o la cámara conservando ajustes | 🟦 |
| Aviso de archivos que faltan y buscarlos | 🟦 |
| Llevar el proyecto a otro PC con todos sus archivos | 🟦 falta probar en otro PC |
| Buscar en la bóveda y tamaño de los recuadros | 🟦 |
| En composiciones: mover, escalar, recortar, girar, voltear, centrar, ajustar o llenar, alinear con guías, ocultar y bloquear piezas | 🟦 falta con ratón real |

## Salidas y transiciones (etapa 2)

| Función | Estado |
|---|---|
| Fundido, corte y otras transiciones; duración ajustable (inicio: 0,5 s) | 🟦 faltan las que usan archivos |
| Negro y logo por salida, sin cortar la transmisión | 🟦 |
| Elegir monitor de cada salida, con botón que muestra un número en cada pantalla | 🟦 |
| Imagen de prueba para ajustar el proyector | 🟦 |
| Abrir la sala sola al iniciar; sin ratón ni ventanas encima | 🟨 falta probar en un segundo monitor |
| Sala en una ventana normal para compartirla con la aplicación de ClickShare: no se minimiza, no quita el foco y sigue dibujando tapada | 🟨 falta probar con ClickShare |
| Retorno para el escenario: sigue a la Sala o enseña otra cosa sin cambiar lo que ve la sala | 🟦 falta en un segundo monitor |
| Vista de todas las cámaras y entradas a la vez | 🟦 falta en un segundo monitor |
| Captura de imagen de una salida | 🟦 |
| Cámara virtual para Zoom o Meet, con la salida que se elija (etapa 4) | 🟨 falta registrarla con el instalador y probar en Zoom o Meet |

## Transmitir y grabar (etapa 2)

| Función | Estado |
|---|---|
| Iniciar y detener por separado, con confirmación al detener | 🟦 falta con YouTube real |
| Opción de grabar siempre que se transmite | 🟦 |
| Pausar la grabación (en el menú de «Grabando») y dividirla por tiempo o tamaño | 🟦 |
| Formato que no se pierde si el PC se apaga | 🟦 probado cortando quien escribe el archivo; falta un apagón de verdad |
| Estado a la vista: tiempo, tasa de bits, cuadros perdidos, procesador y espacio en disco | 🟦 |
| Avisos: poco disco, conexión inestable, equipo sobrecargado | 🟦 |
| Reconexión automática | 🟦 |
| Comprobación previa: clave, internet, audio, disco, cámaras y sala, con botón de prueba | 🟦 falta con la mesa y cámaras reales |
| Canal de YouTube: conectar con la cuenta propia y crear el directo al transmitir con su título y miniatura, o ponérselos al que ya espera ([guía](CANAL_YOUTUBE.md)) | 🟦 probado con un YouTube fingido; falta con una cuenta real |
| Programa especial elegido a mano, ahora o preparado para una fecha | 🟦 falta con una cuenta real |
| Miniatura que se comprueba y se ajusta sola, con recorte o fondo desenfocado | 🟦 falta probar una foto HEIC de un teléfono |
| Lista de preparación al abrir e indicador «Preparado» en la barra; cada cámara con imagen, sin ella, congelada o en negro | 🟦 falta con cámaras reales |
| No dejar cerrar el programa al aire sin confirmar | 🟦 |
| Impedir que el PC o las pantallas se suspendan | 🟦 |
| Si se cierra de golpe: reabre el proyecto, avisa, guarda un volcado para soporte y ofrece seguir transmitiendo (nunca solo) | 🟨 falta probar un cierre real |
| Guardar los últimos segundos (repetición) (etapa 9) | 🟦 |

## Audio (etapa 4, lo mínimo en la 2)

| Función | Estado |
|---|---|
| Volumen, silencio y medidor por entrada y general | 🟦 |
| Las cámaras entran silenciadas: el sonido viene de la mesa | 🟦 |
| Un video suena solo cuando está al aire, con entrada y salida suaves | 🟦 falta oírlo |
| Escuchar en audífonos sin que salga al aire | 🟨 falta oírlo en un aparato real |
| Enviar los videos a la mesa y que vuelvan en su mezcla, sin sonar dos veces | 🟨 falta la mesa real |
| Vigilancia de la mesa: a los 5 s sin señal reinicia la entrada y, si sigue igual, avisa | 🟨 falta la mesa real |
| Retraso de audio para cuadrarlo con la imagen | 🟦 falta medirlo con la mesa |
| Elegir dispositivos; mono o estéreo; filtros (ruido, compresor, limitador, ecualizador) | 🟨 falta probar con aparatos reales |
| Aviso de saturación | 🟦 |

## Manejo (etapas 2 a 4)

| Función | Estado |
|---|---|
| Atajos configurables, también con el programa en segundo plano, y lista de atajos a la vista | 🟨 falta probar en segundo plano |
| Aviso de patente solo en la sala | 🟦 falta en un monitor real |
| Teclado MIDI o botonera (etapa 9) | 🟦 falta con un aparato real |
| Recordar ventana, monitor y tamaño | 🟦 |
| Primer inicio con asistente: cámaras, mesa, sala y clave | 🟦 falta con los equipos reales |
| Informe de errores para soporte, sin claves ni datos personales | 🟦 |
| Todo en español | 🟦 |

## Orden del culto y automatizaciones

| Función | Estado |
|---|---|
| Orden del culto: crear, ordenar, duplicar, notas, copiar otra fecha, varios por fecha y avance con una tecla o un mando | 🟦 falta en un culto real |
| Leer el programa desde una foto o un texto pegado, con revisión antes de agregar | 🟨 falta con fotos de programas reales |
| Roles de cámara general, PTZ (los mismos de la página de la cámara) y pantalla principal | 🟦 |
| Automatizaciones con botón, atajo, detener y Escape | 🟦 con la cámara PTZ: falta probarlo con la cámara real; activar y pausar el seguimiento, igual |

## Fuera por ahora

Varias cámaras grabadas por separado, repetición deportiva, videollamadas internas, marcadores y scripts de vMix; paneles, temas y conexión con Twitch de OBS. No se usan en el culto y se pueden añadir después.
