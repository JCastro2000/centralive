# Registro de cambios

Lo más reciente va arriba. Cada versión indica la versión de OBS en que se basa.

## [0.5.0] - 2026-12-31, versión de prueba

Base: OBS Studio 33.0.3

### Añadido
- Estructura inicial del proyecto.
- Conversión del himnario de Holyrics, con 55 himnos corregidos.
- Paquete de comprobaciones para la iglesia y cámara simulada.
- Diseño de la ventana y de la configuración completa.
- Núcleo del programa: bóveda, composiciones, número libre de salidas, ajustes y filtros por entrada, reproducción de videos y audios, deshacer y rehacer, y guardado con copias de seguridad.
- Primera ventana: bóveda con video real, previo, YouTube y Sala independientes, controles de video, sala a pantalla completa, grabación con NVENC o x264, guardado automático y archivos que faltan.
- Transmisión por RTMP, RTMPS y SRT con clave cifrada, reconexión constante, revisión previa y avisos. Probada solo contra un receptor local.
- Configuración con perfiles, filtros por entrada, transiciones, logo, imagen de prueba y captura de cada salida.
- Editor de composiciones: mover, escalar, recortar, girar, voltear, guías, plantillas y cambios que solo salen al aire al aplicar.
- Fotos en secuencia, listas de videos o audios, cuenta regresiva, reloj y títulos con varias personas.
- Bóveda: buscar, tres tamaños, plantillas de culto y llevar el proyecto a otro PC.
- Presentaciones en PDF, captura de pantalla y de ventana, entrada de audio y cámaras por red con la clave cifrada. Las entradas de audio nuevas empiezan silenciadas.
- Mezclador con medidores, volumen, silencio, audífonos, mono, balance y retraso por entrada, y control general.
- Salidas de sonido separadas hacia la mesa y los audífonos, con aviso si son el mismo aparato.
- Vigilancia de la mesa: reinicia la entrada a los 5 segundos sin señal y avisa si no vuelve. Probada solo con aparatos simulados.
- Aviso de patente en una esquina de la sala; nunca en YouTube ni en la grabación.
- Atajos de teclado configurables, también con el programa en segundo plano.
- Informe para soporte en un ZIP, sin claves, nombres ni rutas personales.
- Himnos: búsqueda, avance por partes, edición y letra con estilo propio en cada salida.
- Biblia: citas, rangos, búsqueda por palabras e importación de los formatos conocidos. Probada solo con textos inventados.
- Cámara PTZ por VISCA: búsqueda en la red, movimiento a mano, posiciones con nombre y parada garantizada aunque el programa se cierre de golpe. Probada solo con una cámara simulada.
- Control de Xbox, PlayStation y otros para mover la PTZ, sin programas aparte y conectándolo en cualquier momento. Probado solo con controles simulados.
- Seguimiento de una persona con la PTZ, dentro del programa; cede ante el operador y las automatizaciones.
- Orden del culto, también leído desde la foto de un programa impreso, roles y automatizaciones.
- Teléfonos por Wi-Fi con código QR y claves de Ayudante y Operador; «Recibidos» para fotos, videos y enlaces.
- Descarga de videos con yt-dlp, que se instala aparte. Probada con una herramienta fingida.
- Canal de YouTube: programas regulares y especial, título con la fecha, miniaturas que se ajustan solas y directo creado al transmitir. Probado solo con un YouTube simulado.
- Lista de preparación al abrir: YouTube, audio, cámaras, sala, control y disco.
- Pantalla de retorno para el escenario, igual a la Sala o con algo distinto, y Sala en una ventana para compartirla con ClickShare. Sin probar con ClickShare real.
- Página web, PowerPoint, repetición y cámara virtual.
- Asistente para preparar un PC, vista de todas las entradas, micrófono ambiente automático en los himnos y teclado MIDI.
- Paquete para USB y actualizaciones firmadas, estas últimas sin activar.
- El programa se llama Centralive (antes «Transmision», provisional): ejecutable, ícono, ventana, teléfonos, paquete y carpeta de ajustes, que se traen de la anterior la primera vez.

### Corregido
- El programa podía quedarse congelado al cambiar una composición con una pieza recortada.
- Posible chasquido al quitar un video con corte y el PC muy cargado.
- Última parte vacía al detener una grabación dividida justo en un corte.
- Un audio puesto dentro de una composición no llegaba a la mezcla.
- Al mover un proyecto se perdían las imágenes de los filtros.
- Volver a lanzar algo que ya terminó lo empieza desde el principio.
- El sonido ya no chasquea al entrar o salir una entrada.
