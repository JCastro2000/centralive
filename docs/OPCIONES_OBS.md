# Opciones de OBS 33.0.3 frente a las de este programa (F11)

Comparación con la ventana de configuración de OBS (`frontend/forms/OBSBasicSettings.ui`).

## Están en el programa

| Opción de OBS | Dónde está aquí |
|---|---|
| Confirmar al detener la transmisión o la grabación | General |
| Grabar al transmitir | General |
| Repetición al grabar o transmitir; duración y memoria máxima | Grabación, grupo «Repetición» |
| Prioridad del proceso | General, «Rendimiento» |
| Aceleración por tarjeta gráfica del navegador | General, «Rendimiento» |
| Servicio, servidor, clave, usuario y contraseña | Emisión |
| Reconectar, intentos y espera | Emisión, «Si se corta internet» |
| Retraso de la emisión | Emisión, «Red». Siempre conserva el punto de corte al reconectar |
| Tasa de bits dinámica, optimizaciones de red e IP de salida | Emisión, «Red» (solo RTMP) |
| Codificador, tasa de bits, escala y ajustes del codificador | Emisión y Grabación |
| Carpeta, formato, división por tiempo y tamaño, nombre de archivo | Grabación |
| Pasar a MP4 al terminar (remux) | Grabación |
| Lienzo, resolución de salida, escalado y cuadros por segundo | Video |
| Formato, espacio y rango de color | Video |
| Frecuencia, canales, dispositivo de escucha | Audio |
| Atajos de teclado | Atajos |
| Avisos de disco y de cuadros perdidos | General y barra de estado |

## Se resuelven de otra forma

| Opción de OBS | Cómo |
|---|---|
| Confirmar al empezar la transmisión | La comprobación previa a transmitir ya pide confirmación |
| Avisar al salir con salidas activas | El programa avisa si hay grabación o transmisión, sin poder quitarlo |
| Dispositivos globales de audio (escritorio y micrófonos) | Cada audio es una entrada que se agrega y se silencia en el mezclador |
| Seguir grabando o la repetición al parar la transmisión | Cada una se detiene con su botón; parar la transmisión no las toca |
| Modo estudio, etiquetas de previo y programa, multivista | El programa siempre trabaja con previo y salidas |
| Ajuste de fuentes a bordes, zonas seguras, guías | La edición de la entrada tiene su propio encaje |

## No se ponen

| Opción de OBS | Motivo |
|---|---|
| Idioma | El programa es solo en español |
| Tema, tipo de letra, densidad | Un solo aspecto, probado a 1366x768 y 1440x900 |
| Canal y búsqueda de actualizaciones | Las actualizaciones tienen su propio diseño (`ACTUALIZACIONES.md`) |
| Bandeja del sistema, proyectores, ocultar ventanas a la captura | No hay proyectores de OBS; las pantallas son salidas del programa. La bandeja no hace falta en un culto |
| Importadores de colecciones | No se importan colecciones de OBS |
| Cuentas conectadas, chat de Twitch, multipista, simulcast, lienzo adicional, prueba de ancho de banda | Funciones de Twitch y de servicios que no se usan; se transmite con servidor y clave |
| Volcado FLV de la transmisión y JSON de ajustes | Diagnóstico para desarrolladores |
| Varias pistas de audio al grabar (1 a 6) | Se graba una sola mezcla, la de la salida |
| Salida FFmpeg personalizada y ajustes del multiplexor | Sin protección contra errores; los formatos normales bastan |
| Sobrescribir archivos, sufijo y prefijo de la repetición | No se sobrescribe nunca; el nombre se elige en «Nombre de los archivos» |
| Preset y texto libre de ajustes del codificador | El preset va en los ajustes del codificador elegido; el texto libre se presta a errores |
| Nombres sin espacios, abrir las estadísticas al empezar | El nombre se elige en «Nombre de los archivos»; las estadísticas importantes ya están a la vista |
| Familia de IP, TCP pacing | Casos raros de red; vale la elección automática |
| Adaptador y motor de video, niveles HDR y SDR | Solo Direct3D 11 y video SDR |
| Velocidad de caída y tipo de medidor | Los medidores usan una sola escala, pensada para voluntarios |
| Atenuación de audio de Windows, búfer de baja latencia | El programa no usa Decklink ni NDI; la atenuación no le afecta |
| Comportamiento de atajos con foco | Los atajos globales se declaran uno a uno |
| Ajustes de macOS (V-Sync) | Solo Windows |
