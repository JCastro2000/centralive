# Requisitos

Versión ordenada de lo dictado. Lo marcado con **(?)** es interpretación y falta confirmarlo.

## Resumen

Programa de transmisión para una iglesia, basado en OBS pero con la forma de trabajar de vMix. Envía el culto a YouTube y, por separado, una imagen a la proyección de la sala. Integra himnos, versículos de la Biblia, avisos, recepción de medios y control de la cámara PTZ.

- **Nombre:** Centralive
- **Uso:** transmisión en vivo por YouTube y proyección en sala
- **Operación:** una persona desde un solo PC, con ayuda opcional desde otros teléfonos o PC

## Equipo

- **PC:** el de la iglesia, con Windows, y uno personal para pruebas. El de la iglesia ya ha transmitido con vMix y hecho el seguimiento a la vez.
- **Pantallas:** la del operador y una extendida para la sala. ClickShare comparte esa segunda pantalla; ya está resuelto y el programa solo tiene que enviar la imagen ahí.
- **Cámaras:** una PTZ (video por USB, control por red) y una webcam fija, que es la cámara general.
- **Sonido:** mesa Allen & Heath Qu-16 por USB, que mezcla todo, incluido el audio de los videos.

## Funciones

La prioridad es una propuesta: **1** imprescindible, **2** muy útil, **3** más adelante.

### F1. Bóveda de entradas (prioridad 1)

Zona inferior donde está todo lo que se va a usar, como las entradas de vMix.

- Las entradas pueden ser cámaras, videos, imágenes, textos, fotos en secuencia, audios, color, pantalla o ventana, página web, cuenta regresiva, títulos con plantilla, presentaciones y cámaras por red.
- **Composición:** varias entradas combinadas que se lanzan como una sola imagen, por ejemplo fondo + cámara pequeña + texto. Equivale a una escena de OBS.
- Al abrir una composición se ven dentro sus piezas. Esas piezas no aparecen sueltas en la bóveda principal.
- Cualquier entrada suelta se puede lanzar directamente, sin crearle antes una composición.
- No hacen falta carpetas que solo ordenen.
- **Cada entrada lleva sus propios controles debajo, como en vMix:** barra de color con número y nombre; botones YouTube, Sala y Ambas para lanzarla; y reproducir, audio, repetir, ajustes y quitar. Sin botones de superposición (los 1 a 4 de vMix): para eso están las composiciones. La previsualización no lleva botones de destino.
- Colores: naranja en previo y verde al aire, como en vMix; azul en la sala.
- Bocetos en [bocetos/](bocetos/).

**Listo cuando:** se puede armar un culto completo y en la bóveda solo se ven las composiciones y las entradas que se lanzan solas.

### F2. Arrastrar y lanzar (prioridad 1)

- Arrastrar archivos desde el Explorador a la bóveda o dentro de una composición.
- La imagen se ajusta sola al lienzo, completa y sin deformarse.
- De arrastrar a mostrar: dos clics como máximo.
- Hay una vista de previsualización y otra del directo. Un clic previsualiza; doble clic lanza.

- **Videos:** reproducir, pausar, volver al inicio, barra de posición y tiempo restante, bajo el previo, bajo cada salida y en la bóveda. En previo queda en pausa; al lanzarlo empieza solo; al quitarlo se detiene y vuelve al inicio; al terminar se queda en el último cuadro, salvo que se elija otra cosa.

**Listo cuando:** una foto vertical y una horizontal se ven bien en pantalla sin ajustar nada.

### F3. Salidas independientes (prioridad 1)

- YouTube y proyección en sala muestran cosas distintas o lo mismo, según se elija.
- Se pueden agregar más salidas y ponerles nombre.
- Iniciar y detener la transmisión y la grabación son botones separados, para que uno no afecte al otro.
- Al lanzar una entrada se elige el destino: YouTube, Pantalla 1, Pantalla 2 o varios a la vez.

**Listo cuando:** se cambia la proyección sin alterar YouTube, y al revés.

### F3b. Pantalla de retorno y ClickShare (prioridad 1)

Boceto: [retorno](bocetos/retorno.png).

- **Hoy:** la pantalla extendida (HDMI) es el retorno que ve el escenario. La aplicación de escritorio de ClickShare copia esa misma pantalla a la principal de la iglesia, así que las dos muestran siempre lo mismo.
- **Se quiere:** lo mismo en las dos casi siempre y, en momentos concretos, algo distinto solo en el retorno. Con un botón se vuelve a lo mismo.
- **Sala** sale en una ventana propia que se elige en ClickShare con su opción de compartir una aplicación. **Retorno** va a pantalla completa por HDMI y sigue a la Sala.
- El aviso de patente sale en la Sala, no en el retorno.
- ClickShare no se modifica ni se incluye.

**Listo cuando:** se manda un reloj solo al retorno mientras la iglesia sigue viendo el himno, y con un botón vuelven a mostrar lo mismo.

### F4. Himnos (prioridad 1)

Módulo propio, similar a Holyrics.

- Himnario de 614 números, ya convertido a `recursos/himnario/himnos.json` (613 himnos). Se corrigieron erratas; falta el 414. Con búsqueda por número, título o parte de la letra.
- Avance con el teclado, de dos en dos líneas, como viene dividido en el archivo.
- Permite corregir y agregar himnos desde el programa.
- Destino a elegir, con aspecto propio en cada uno: pantalla completa en la sala y franja inferior en YouTube.

**Listo cuando:** se escribe un número, se pulsa Enter y aparece la primera estrofa.

### F4b. Versículos de la Biblia (prioridad 1)

Usa el mismo panel y los mismos destinos que los himnos.

- Buscar por cita ("Juan 3:16", "Sal 23:1-4") o por palabras.
- Versión principal: Reina-Valera 1960. Se pueden instalar otras y cambiar en el momento.
- Avanzar al versículo siguiente con el teclado; los textos largos se dividen solos.
- Funciona sin internet.
- **Importar Biblias propias** desde el programa: se elige el archivo, se detecta el formato y se muestra una vista previa antes de agregarla. Formatos:
  - Primero: Zefania XML, OpenSong XML, OSIS XML y USFM/USX.
  - Después: MyBible y MySword (SQLite), y e-Sword en sus versiones sin cifrar.
- Si a la Biblia importada le faltan libros o capítulos, el programa avisa.

**Listo cuando:** se escribe una cita, se pulsa Enter y aparece el texto con su referencia.

### F5. Aviso de patente (prioridad 1)

- Campo rápido: escribir la patente y pulsar Enter.
- Aparece en una esquina, notorio, encima de lo que se esté mostrando y sin cubrirlo todo.
- Se retira solo tras un tiempo configurable.
- Sale solo en la sala, en la pantalla principal. Nunca en YouTube.

**Listo cuando:** el aviso sale y se va sin cambiar lo que había debajo.

### F6. Recibir fotos y enlaces (prioridad 2)

- Pegar un enlace o una imagen en el PC, o enviarlos desde un teléfono en el mismo Wi-Fi.
- El teléfono usa una página web local, que se abre con un código QR; no instala nada.
- Lo recibido entra en un apartado "Recibidos" de la bóveda. Nunca se muestra solo.
- Los videos se descargan dentro del programa, mostrando el porcentaje. Se propone yt-dlp, una herramienta de terminal que también existe para Windows; el programa la ejecutaría por detrás y debe poder actualizarla, porque deja de funcionar cuando YouTube cambia.
- La página pide una clave, para que no pueda enviar cualquiera que esté en el Wi-Fi.

**Listo cuando:** una foto enviada desde el teléfono aparece en la bóveda sin tocar el PC.

### F6b. Control desde el Wi-Fi (prioridad 2)

La misma página de F6, abierta en el navegador de un teléfono o de otro PC.

- **Ayudante:** lanzar himnos, versículos y avisos de patente.
- **Operador:** además, cambiar de cámara o de entrada, llamar posiciones de la PTZ y pausar el seguimiento. Sirve para manejar un programa sencillo sentado entre el público.
- Cada nivel tiene su propia clave.
- El PC principal ve quién está conectado y puede bloquearlo.

**Listo cuando:** desde un teléfono se lanza un himno y se ve en la sala.

### F6c. Orden del culto (prioridad 2)

- Lista con himnos, lecturas, videos y otras partes, para avanzar con una tecla.
- Se puede crear a mano, copiar de la semana anterior o cargar desde una foto del programa impreso.
- De la foto se reconocen los números de himno y las citas bíblicas. Siempre se muestra para revisar antes de usarla, porque la lectura puede equivocarse.

**Listo cuando:** la foto de un programa real produce una lista que solo necesita retoques.

### F7. Seguimiento con la cámara PTZ (prioridad 2)

Integrar por completo el programa anterior. Detalle y mejoras en [SEGUIMIENTO_CAMARA.md](SEGUIMIENTO_CAMARA.md).

**Listo cuando:** se elige a la persona dentro del programa y la cámara la sigue sin abrir nada más.

### F8. Posiciones predefinidas de la cámara (prioridad 2)

- Guardar y llamar posiciones: músicos, centro, púlpito.
- Llamar una posición pausa el seguimiento automático.

**Listo cuando:** con un botón la cámara va a la posición guardada y el seguimiento no la mueve de ahí.

### F8b. Control de Xbox o PlayStation para la PTZ (prioridad 2)

Hoy la cámara se mueve con un control (casi siempre de PlayStation o alternativo) a través de x360ce, que hay que abrir antes que vMix. Si se olvida, hay que cerrar vMix y empezar de nuevo.

- El programa lee el control directamente, por cable o Bluetooth, sin x360ce ni otro programa. No se incluye ni se usa x360ce.
- Se puede conectar antes o después de abrir el programa, desconectar y volver a conectar.
- Palanca para girar con velocidad según cuánto se incline, gatillos para el zoom y botones para posiciones y otras acciones. Todo se puede cambiar.
- Botón superior izquierdo (L1): intercambia lo que está en vivo con lo que está en Previo.
- Botón superior derecho (R1): cambia en la transmisión entre la cámara general y la PTZ, para hacer los movimientos grandes sin que se vean. Con un video u otra cosa al aire no hace nada.
- Un control que no se reconozca se enseña una vez, botón por botón, y se recuerda.
- Si el control se desconecta o se queda sin batería, la cámara se detiene.

**Listo cuando:** se abre el programa, se conecta el control en cualquier momento y la cámara se mueve sin abrir nada más.

### F9. Roles y automatizaciones (prioridad 3)

- **Roles:** indicar qué entrada es la cámara general, cuál la PTZ y qué pantalla es la principal. Hoy la general es la webcam. Las automatizaciones usan el rol; si cambia el equipo, se reasigna una sola vez.
- **Acciones encadenadas** con un atajo de teclado. Ejemplo, "Himno":
  1. Pasar a la cámara general.
  2. Mover la PTZ a los músicos.
  3. Esperar a que termine de moverse.
  4. Volver a la PTZ.
  5. Mostrar la letra del himno.

**Listo cuando:** el público nunca ve la PTZ moviéndose de una posición a otra.

### F10. Audio con la mesa (prioridad 1 y 2)

Detalle en [AUDIO.md](AUDIO.md).

- El audio de los videos sale a la mesa y vuelve en la mezcla; nunca va directo a la transmisión.
- **Vigilancia (prioridad 1):** tras 5 segundos sin señal se reinicia la entrada; si no vuelve, aviso al operador.
- **Micrófono ambiente (prioridad 2):** sube solo durante los himnos y baja al terminar.

### F11. Configuración completa (prioridad 1)

La pantalla principal es simple, pero toda la configuración normal de OBS está disponible en dos lugares:

- **Botón Configuración:** general, emisión, codificación, grabación, video, audio, atajos de teclado, complementos, red y avanzado, además de lo propio de la iglesia.
- **Ajustes de cada entrada** (engranaje): todas las opciones de su dispositivo o archivo, filtros, audio y posición.

Además:
- Buscador de opciones y botón para restablecer cada sección.
- Perfiles, para tener una configuración por PC, con importar y exportar. La clave de transmisión no se exporta.
- Durante la transmisión se bloquea lo que podría cortarla, y se explica por qué.
- Desde los teléfonos no se accede a la configuración.

**Listo cuando:** cada opción de la configuración de OBS 33.0.3 está disponible, o anotada con el motivo por el que no aplica.

### F12. Lo básico de cualquier mezclador (prioridad 1)

Todo lo que un operador de vMix u OBS da por hecho está en [FUNCIONES_BASICAS.md](FUNCIONES_BASICAS.md), con su etapa y su estado.

**Listo cuando:** todas sus filas de las etapas 2 a 4 están probadas antes del primer ensayo en la iglesia.

### F13. Canal de YouTube y preparación al abrir (prioridad 2)

Bocetos: [preparación](bocetos/preparacion.png) y [canal](bocetos/canal-youtube.png).

- Conectar el canal de YouTube una vez, con la cuenta de Google, desde el navegador del PC.
- **Programas regulares:** sábado en la mañana, sábado en la tarde y miércoles en la tarde. Cada uno con su nombre, día, hora y miniatura. Se pueden agregar otros.
- **Programa especial:** cuarta opción, que se elige a mano, con su propio nombre y miniatura. Nunca se elige sola y vale solo para esa transmisión.
- **El directo se crea al transmitir:** se usa siempre la misma clave. Al abrir se prepara el título y la miniatura; al pulsar «Transmitir», se crea el directo con ellos. No se programa nada con anticipación.
- **Miniaturas:** se arrastran o se eligen con el explorador. El programa comprueba si cumplen lo que pide YouTube y, si no, las reduce y comprime solo, sin tocar la imagen original.
- **Título automático:** nombre del programa, un guion y la fecha. El formato se puede cambiar.
- Al abrir el programa, según el día y la hora, cambia el título y la miniatura de la transmisión en YouTube.
- **Lista de preparación a la vista al abrir:** título cambiado, miniatura cambiada, llega audio, cada cámara da imagen, sala, control de juego y disco. Se sigue revisando sola y dice qué hacer si algo falla.
- Fuera del horario de un programa no cambia nada solo. Una transmisión que ya está en vivo no se toca sin confirmarlo.
- Sin internet o sin YouTube, el resto del programa funciona igual.

**Listo cuando:** se abre el programa un sábado, se pulsa transmitir y el directo sale con el título y la miniatura correctos, y la lista lo confirma.

## Cómo encaja en OBS

Revisado en el código de OBS 33.0.3.

| Función | Qué trae OBS | Qué hay que hacer |
|---|---|---|
| F1 | Escenas y fuentes | Bóveda propia; es la parte más grande |
| F2 | Acepta archivos arrastrados | Llevarlos a la bóveda y ajustarlos al lienzo |
| F3 | Lienzos independientes | Salida de sala a pantalla completa y sus controles |
| F4, F4b | Fuentes de texto y de navegador | Módulo y base de datos propios |
| F5 | Composición por capas | Capa de avisos por salida |
| F6, F6b | Fuentes de imagen y video; control remoto con obs-websocket | Servidor local, página web, permisos y descargas |
| F6c | Nada | Lista propia y lectura de texto en fotos |
| F7, F8, F8b | Nada para PTZ | Plugin propio |
| F9 | Atajos de teclado | Motor de acciones propio |
| F11 | Cada fuente, filtro y codificador describe sus opciones, y hay un componente que las muestra (`shared/properties-view`) | Ventana de configuración propia; las opciones generales se hacen a mano |
| F10 | Captura de audio, medidores y salida a un dispositivo elegido | Vigilancia, subida automática y quizá ASIO |

Todo se construye en un programa propio sobre el motor de OBS, sin modificarlo. Ver [ARQUITECTURA.md](ARQUITECTURA.md).

## Orden de trabajo

Ver [PLAN.md](PLAN.md).

## A tener en cuenta

- **Videos de YouTube:** sus condiciones restringen la descarga y el contenido ajeno puede generar reclamos en la transmisión. Conviene usar la descarga con videos propios o autorizados.
- **Himnos:** hay que confirmar que las letras se pueden transmitir. Si el repositorio es público, el archivo de himnos no debe subirse sin permiso.
- **Biblias:** la Reina-Valera 1960, que es la que se usa, tiene derechos de autor: no se puede incluir en el instalador ni subir a GitHub sin permiso. El programa traerá la Reina-Valera 1909, de dominio público, y cada PC podrá importar la 1960 desde un archivo obtenido legalmente.
- **Holyrics** es un programa aparte y no se puede incluir dentro de este; por eso se propone un módulo propio.

## Por responder

1. Himnario: confirmar con el impreso los himnos 13, 207, 346 y 478, y agregar la letra del 414.
2. Mesa: ¿está instalado el controlador de Allen & Heath para Windows? ¿Por qué canales USB van hoy la mezcla y los videos?
