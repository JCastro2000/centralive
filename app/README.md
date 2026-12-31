# Programa

La ventana propia y sus funciones, sobre el motor de OBS sin modificar. Ver [docs/ARQUITECTURA.md](../docs/ARQUITECTURA.md).

- `nucleo/`: la lógica, sin ventana ni motor de OBS: bóveda, composiciones, edición y lista de salidas (`proyecto`), qué se ve en cada salida y cuándo se reproduce (`sesion`), deshacer y rehacer (`historial`), ajuste de imágenes (`encajar`), las cuentas de fotos, listas, cuenta regresiva y títulos (`tipos`), las cuentas del editor de composiciones (`lienzo`) y guardado con copias (`almacen`).
- `pruebas/`: comprobaciones automáticas del núcleo.
- `motor/`: la conexión con libobs: arranque, fuentes y escenas, una salida por lienzo, reproducción, sonido y grabación.
- `ventana/`: el programa (`transmision`): monitores, bóveda, salidas a pantalla completa, ajustes de entrada y filtros, «Antes de transmitir» y Configuración.
- `pruebas/pruebas_motor.cpp`: lee los píxeles y el audio reales de cada lienzo.
- `pruebas/pruebas_ventana.cpp`: maneja la ventana de verdad, con una configuración temporal.
- `pruebas/lanzador.cpp`: corre las pruebas y capturas en un escritorio de Windows que no se ve.
- `pruebas/pruebas_transmision.cpp`: transmite a un receptor local (`ffmpeg`) y comprueba lo recibido, la configuración campo por campo, la clave, los filtros y las salidas.
- `pruebas/pruebas_editor.cpp`: maneja el editor de composiciones con el ratón y el teclado y lee los píxeles de la copia y de lo que está al aire.
- `pruebas/pruebas_tipos.cpp`: crea desde la ventana fotos, listas, cuenta regresiva, reloj y títulos, mide sus tiempos y prueba buscar, plantillas y «Llevar a otro PC».
- `pruebas/pruebas_cambios.cpp` y `pruebas/pruebas_fuentes.cpp`: relanzar, deshacer, la copia en marcha; y PDF, ventana, entrada de audio y cámara por red (contra un `ffmpeg` local).
- `pruebas/pruebas_audio.cpp`: niveles en la mezcla y en la grabación, a dónde va cada cosa, la vigilancia de la mesa y las transiciones, con una entrada y unas salidas inventadas.
- `pruebas/pruebas_apoyo.cpp`: el aviso de patente (que no llegue a YouTube ni a la grabación), los atajos de teclado y el informe para soporte.
- `pruebas/medir_arrastre.cpp`: cuánto retiene los gráficos arrastrar en el editor mientras se graba; se corre a mano.
- `pruebas/resistencia.cpp`: diez minutos transmitiendo y grabando; se corre a mano.

Cómo compilar: [docs/COMPILAR.md](../docs/COMPILAR.md#programa-propio).

## Primera versión con ventana

Funciona: bóveda (cámara, video, audio, imagen, color, texto), previo, YouTube y Sala con fundido, corte y negro, controles de video, arrastrar archivos y reordenar, deshacer, guardado automático, sala a pantalla completa y grabación a MKV.

Además: menú del botón derecho en cada recuadro (renombrar, duplicar, cambiar archivo o cámara, mover, mostrar en la carpeta, quitar), volumen con el botón derecho en el altavoz, buscar archivos que faltan, proyectos recientes, identificar monitores, abrir la sala al iniciar (apagado al principio y nunca sola en el monitor principal), se recuerdan la ventana y el monitor de sala, el PC no se suspende con la sala abierta o grabando, y solo se abre una copia por carpeta de configuración. Las miniaturas solo se redibujan si se ven y cambian.

Todavía no: micrófono ambiente, ASIO, himnos, PowerPoint y página web (salen como un recuadro con su nombre).

Límites conocidos: al saltar en un video se cae en el fotograma clave anterior (así lo hace el módulo de OBS); no se cargan `rtmp-services` ni `win-capture`, que al arrancar descargan archivos.

## Composiciones

«Nueva composición» pregunta por una plantilla y abre el editor; el botón de ajustes de una composición también lo abre.

- Se trabaja con una copia. Lo que está al aire cambia al pulsar «Aplicar» (o «Previsualizar» o «Listo»), y cada vez es un solo paso de deshacer. Dentro del editor, deshacer y rehacer son los suyos.
- El motor monta la copia aparte (`Motor::editar`), con sus propias fuentes, sin sonido y con los videos en bucle.
- Las cámaras no se pueden abrir dos veces: la copia comparte la fuente. Si está al aire, sus filtros y opciones no se ven en el editor hasta aplicar.
- El recorte se guarda en píxeles del original; el giro, en grados alrededor del centro. Los proyectos anteriores abren con las piezas derechas.

## Fotos, listas, cuenta regresiva, reloj y títulos

Se agregan desde «Agregar» (o como pieza de una composición) y todos tienen su ventana.

- Fotos y listas: orden, activar o desactivar elementos, anterior y siguiente en el recuadro y bajo el monitor, repetir. Las fotos cambian a mano o cada cierto tiempo, con fundido.
- Cuenta regresiva: por duración o hasta una hora, texto al llegar a cero. Empieza al lanzarla, se pausa en el previo y avisa al terminar como un video. Una hora que ya pasó no dispara nada.
- Título: tres diseños, color de la franja y varias personas guardadas; se cambia de persona con el botón derecho sin tocar el diseño.
- Volver a lanzar algo que ya terminó (video, audio, lista, fotos o cuenta) lo empieza de nuevo, también si terminó en negro. Lo pausado a medias sigue donde estaba. Sin «empezar al lanzar» queda al principio y en pausa.

## La bóveda

Buscar por nombre (sin distinguir tildes), tres tamaños de recuadro y, en «Proyecto»: «Guardar como plantilla», «Nuevo desde plantilla» y «Llevar a otro PC», que copia el proyecto y sus archivos (también las máscaras y tablas de color de los filtros) a una carpeta nueva con rutas relativas. Mientras copia se puede seguir usando el programa; no se deja cerrar ni cambiar de proyecto, y al cancelar se borra solo lo que creó.

## Presentaciones, capturas, audio y red

- PDF: `convertir_pdf.exe` (lo que trae Windows) pasa cada lámina a una imagen de hasta 1920x1080 en segundo plano. Va en otro proceso porque el lector de PDF de Windows puede fallar al cerrarse. Las imágenes quedan en la carpeta de configuración (`motor/pdf`); al abrir el programa se borran las de PDF que no estén en el proyecto abierto y lleven más de 30 días sin usarse.
- Pantalla y ventana: fuentes propias (`motor/pantallas`), sobre el duplicador de libobs y `libobs-winrt`, con el mismo ciclo de vida que en OBS (se liberan en el hilo de gráficos; en portátiles con dos tarjetas la pantalla usa el método de Windows 10; se respetan las pantallas giradas). Solo capturan mientras se enseñan. Sin sonido de la ventana. El puntero no se enseña si estás trabajando en otro programa.
- Entrada de audio: está siempre en la mezcla, pero nace silenciada (también al duplicarla o ponerla como pieza). Se abre con el botón de su recuadro, que dice «Silenciado» o «ABIERTO: al aire». Nunca se escucha por los parlantes del PC. Si no está conectada, avisa.
- Cámara por red (RTSP, SRT…): reconecta sola cada 2 segundos. El usuario va en el proyecto; la clave y los parámetros `token`, `password`, `passphrase`, `pass`, `pwd`, `key`, `auth` y `secret` van cifrados con la cuenta de Windows (en otro PC hay que escribirlos otra vez). En la dirección guardada se ven como `***` y el registro los tacha.
- Página web: `obs-browser` está compilado pero enlaza con `obs-frontend-api`; el tipo queda oculto. Para tenerlo habría que copiar esa biblioteca y CEF junto al programa y decidir si se cargan.

## Audio

- Mezclador a la derecha de la bóveda (se pliega): la transmisión y una tira por entrada con sonido, lo abierto o al aire primero y las cámaras silenciadas al final (su tira no desaparece). Los niveles los calculan los hilos de audio; la ventana solo los lee 20 veces por segundo. Un arrastre del volumen es un solo paso de deshacer.
- Cada cosa va a la transmisión, a la mesa o a ambas (`Contenido::recorrido`), y aparte se puede escuchar en los audífonos. «Solo a la mesa» quita la fuente de las pistas de la mezcla (`audio_mixers = 0`).
- libobs tiene un único dispositivo de monitorización, así que no se usa: `motor/sonido` abre dos salidas WASAPI propias (mesa y audífonos) alimentadas con `obs_source_add_audio_capture_callback`, y aplica ahí volumen, silencio, rampas y retraso. Cada fuente tiene su colchón (60 ms, o 1,5 veces el trozo que entrega si es mayor) y se lee hasta un 0,5 % más rápido o lento para seguir el reloj del dispositivo. Retraso aproximado hasta el dispositivo: colchón más 40 ms de búfer de Windows. Un dispositivo que falta se reintenta cada 2 s; nunca se cambia por otro. Cada salida se abre, se escribe y se cierra en su propio hilo, y los dispositivos conectados se preguntan en otro (`Consultas`): la ventana no espera a ningún controlador.
- Sin «salida hacia la mesa» configurada, lo que está al aire se oye además en el equipo (dispositivo de audífonos), como antes, y «La mesa» se comporta como «La transmisión» sin cambiar lo guardado.
- Si los audífonos son el mismo aparato que la salida de la mesa (incluido el predeterminado de Windows, que se vuelve a mirar) no se abren y sale un aviso de acople.
- La entrada que es la mesa se guarda en el proyecto; la salida hacia ella y el umbral, en el perfil. Con las dos cosas puestas, un video nuevo va solo a la mesa.
- Vigilancia (`nucleo/audio`): 5 s por debajo del umbral reinicia la entrada; 4 s después, aviso, y reintenta cada 10 s (si llega audio pero muy bajo, solo una vez). Hasta la primera señal buena dice «comprobando». Sin transmitir ni grabar, el aviso se puede ocultar hasta que se transmita.
- Entradas y salidas suaves: un filtro propio en cada archivo (`motor/sonido`, `fundir`) sube y baja su sonido con la duración de la transición. Las transiciones de libobs no bastan para el sonido: al acabar pueden dejar pasar un bloque a todo volumen. Un corte de imagen dura dos cuadros. Como la rampa no alcanza al audio que ya había llegado, al final de ella la fuente queda además con el volumen en cero (libobs lo aplica al mezclar).
- El retraso se pone con un nanosegundo de más: libobs no mueve el sonido al cambiarlo si el anterior era cero.

## Aviso de patente, atajos e informe

- El aviso (`motor/aviso`, `ventana/patente`) se dibuja encima de las pantallas de la sala (su monitor y su pantalla completa). No está en ningún lienzo: no puede salir en YouTube, en la grabación, en otras salidas ni en las capturas. Las patentes solo viven en memoria.
- Atajos (`nucleo/atajos`, `ventana/teclado`): de fábrica Espacio (transición), F1 a F12 (previo), Ctrl+Z, Ctrl+Y, Ctrl+S, Ctrl+P (patente) y Ctrl+Mayús+A (lista). Se cambian en Configuración; con «En segundo plano» usan `RegisterHotKey`, solo con Ctrl, Alt, Windows o F1–F24 (una tecla suelta dejaría sin ella a todo Windows). Escape o un clic fuera de un campo devuelven el teclado a los atajos.
- Proyecto, «Guardar informe para soporte…»: un ZIP sin claves, direcciones, nombres ni textos (`nucleo/informe`). En los registros también se quita lo que va entre comillas y toda ruta fuera de la carpeta del programa. El programa no lo envía.

## Transmitir y configurar

- Transmite a YouTube (RTMPS) o a un servidor propio (RTMP, RTMPS o SRT), con un codificador aparte del de la grabación y reconexión automática: si se corta, el motor reintenta a ritmo constante (sin usar la espera creciente de libobs) hasta que se detenga. Lo que se detiene solo queda avisado arriba hasta que se cierre. Antes pasa por «Antes de transmitir».
- La clave se guarda cifrada con la cuenta de Windows (`perfiles/<nombre>.clave`, en la carpeta de configuración). No va en el proyecto, el registro ni los perfiles exportados.
- La configuración es por perfiles (`perfiles/<nombre>.json`). Con algo transmitiendo o grabando, lo que no se puede cambiar queda bloqueado con el motivo.
- Las opciones de cada codificador, entrada y filtro las dibuja `ventana/propiedades` a partir de lo que declara libobs. No se usa `shared/properties-view` de OBS porque depende de `obs-frontend-api`, de sus envoltorios de Qt y de sus traducciones.
- El servicio de emisión es propio; no se carga `rtmp-services`.

## Reglas para la ventana

- Las entradas se quitan con `Sesion::quitar`: `Proyecto::quitar` no sabe qué está al aire.
- Las salidas extra se quitan con `Sesion::quitarSalida`, por el mismo motivo.
- `Sesion::alCambiar` solo avisa de cambios en lo que se ve y en el previo: tras cambiar la bóveda o la lista de salidas, la ventana se actualiza ella.
- Al cargar otro proyecto se crea una `Sesion` nueva, y un `Historial` nuevo.
- Las entradas nuevas se crean con `nuevaEntrada`, que deja las cámaras sin audio.
- El sonido (`audio`, `volumen`, `retrasoAudioMs`), el recorte de tiempo y `repetir` van en cada `Contenido`, también en las piezas. En una composición, los de la entrada son el control general.
- `ponerEnPrevio` y `lanzar` distinguen lo que solo es audio (`soloAudio`): no ocupa salidas ni previo. Se ve con `suena` y se para con `detenerAudio`. Las entradas de audio no se lanzan: están siempre en el mezclador.
- Para poder deshacer: guardar una copia del `Proyecto` antes de cada acción y pasarla después a `Historial::anotar`.
- Si al editar solo cambia la geometría se actualizan los elementos existentes; el editor monta como mucho 60 veces por segundo.
- Las escenas se rehacen con `obs_enter_graphics` tomado antes que la escena. Sin eso, quitar una pieza recortada puede dejar esperándose para siempre al hilo de la ventana y al que dibuja.
- `reemplazar` y `reubicar` no saben qué está al aire: el motor debe reabrir las fuentes que cambien.

## Motor: órdenes de reproducción

- `Sesion::alReproducir` da las órdenes; `Sesion::termino` se llama cuando algo acaba. Desde los avisos de la sesión no se llama a sus operaciones.
- Repetir, puntos de inicio y fin, volumen, retraso y el avance dentro de una lista los hace el motor. Lo que repite no termina.
- En una composición manda su primer video visible que no repita: el motor llama a `termino` con la composición cuando acaba ese.
- Una cuenta regresiva se reproduce como un video: al llegar a cero el motor llama a `termino`.
- Un audio no empieza solo por `empezarAlLanzar`: lanzarlo es pedir que suene. Al terminar solo cuenta «ir a otra entrada», y si es otro audio.
- Desde un video, «ir a otra entrada» hacia un audio lo pone a sonar sin cambiar la imagen.
- Al salir del previo sin haber estado al aire se da `Pausar`, por si el operador la puso a reproducir allí.
- Las órdenes de parar miran todas las piezas de una composición; las de empezar, solo las visibles.
- Para que dos videos no se devuelvan sin fin: al volver a lo anterior la salida queda sin anterior. Al ir a otra entrada se hereda el anterior que había, así «introducción y luego anuncio que vuelve» regresa a lo que se veía antes de la introducción.
- Lo que pasa solo (al terminar) no mueve el previo ni quita un negro.

## Pendiente

- Faltan pruebas con fallos reales de disco (lleno, sin permiso, corte de luz).

## Orden del culto y automatizaciones

- Pestaña «Orden» del panel lateral (`ventana/culto_panel`). Todo se guarda en el proyecto, en la clave `culto` (`nucleo/culto`), y entra en deshacer.
- Avance: Ctrl+Flecha derecha o izquierda (configurable). Las teclas del mando (AvPág, RePág) siguen con el orden mientras lo que está al aire sea lo último que él puso.
- El motor de las automatizaciones (`nucleo/automatizacion`) no tiene pantalla. La cámara PTZ se maneja con `ventana.camara()` (`ControlPtz`). El seguimiento sigue sin conectar (`ventana.culto().seguimiento`): sus pasos salen como no disponibles y la automatización no empieza.
- Las cámaras PTZ y general son las del proyecto (`camaraPtz`, `camaraGeneral`), las mismas de «Ajustes de la cámara» y de «Roles».
- La PTZ no se enseña mientras va de camino: antes de moverla se pone la general con corte (si está encendido «Mostrar la cámara general mientras cambia de posición») y, si acababa de salir con un fundido, se espera a que termine. Si la cámara responde error o deja de contestar, la automatización se detiene; si nunca contesta, se da por llegada por tiempo.
- Durante una automatización que usa la cámara manda ella. Moverla a mano, llamar una posición o «Detener cámara» la detienen.
- Lectura de fotos: `motor/foto` mejora y endereza en otro hilo, y `leer_foto.exe` (junto a `transmision.exe`) lee con `Windows.Media.Ocr`.
