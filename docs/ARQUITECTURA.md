# Arquitectura

## Decisión: programa propio sobre el motor de OBS

OBS tiene dos partes: el **motor** (`libobs` y sus plugins: captura, mezcla, codificación, transmisión) y la **ventana** que lo maneja. Este proyecto usa el motor sin modificar y tiene su propia ventana, hecha desde cero.

| Opción | Resultado |
|---|---|
| Paneles sobre la ventana de OBS | Depende de una ventana pensada para otra forma de trabajar |
| Modificar la ventana de OBS | Son unas 88.000 líneas que cambian mucho: 243 cambios en el último año |
| **Ventana propia sobre el motor (elegida)** | El motor se maneja por su interfaz pública, cuyo archivo principal tuvo 9 cambios en ese año |

Para actualizar se cambia la versión del motor, se compila y se repiten las pruebas. No hay parches que rehacer.

**Lo que cuesta:** hay que construir lo que daba la ventana de OBS: configuración, transmisión, grabación y guardado. Se toma como referencia su código, que es GPL.

**Consecuencias**
- Los plugins de OBS que solo añaden fuentes o filtros deberían servir. Los que añaden paneles a su ventana, no.
- La vinculación con la cuenta de YouTube usa claves privadas de OBS que no vienen en el código. Se transmite con la clave de transmisión de YouTube, igual que permite OBS. Vincular la cuenta se puede añadir después con claves propias de Google.

## Salidas

Un solo motor con dos lienzos independientes, función que OBS ya incluye:

- **YouTube:** lienzo principal; se codifica, se transmite y se graba.
- **Sala:** segundo lienzo, mostrado a pantalla completa en el monitor que comparte ClickShare. No se codifica, así que consume poco.

Las cámaras y videos se abren una sola vez y se usan en ambos.

Comportamiento, parecido al *Fullscreen* de vMix:
- Un botón decide si la sala **sigue a YouTube** o va **independiente**.
- Cada entrada recuerda su destino; se puede cambiar antes de lanzar.
- La salida recuerda su monitor. Si se desconecta, no salta a la pantalla del operador: se cierra, avisa y vuelve sola al reconectarlo.
- En la sala nunca aparecen el ratón, avisos del programa ni ventanas.
- Botón para dejar la sala en negro o con el logo.
- Los avisos de patente son una capa superior que solo existe en el lienzo de la sala.

Se pueden añadir más salidas del mismo modo: YouTube y Sala existen siempre, y cada salida extra tiene nombre, contenido, negro y modo «sigue a YouTube» propios. El destino de una entrada es un conjunto de salidas.

## Bóveda

Panel propio, con su modelo de datos propio:
- **Entrada:** imagen, video, cámara o texto.
- **Composición:** por dentro es una escena de OBS; sus piezas solo se ven al abrirla.
- El proyecto se guarda en un archivo, con guardado automático y copias anteriores.

## Diseño de la ventana

Aprobado el 22-12-2026; ese mismo día se añadieron, a petición del usuario, los controles de video, el mezclador, deshacer y la barra de estado. La referencia es [principal.png](bocetos/principal.png); las demás pantallas de `bocetos/` son orientativas (`composicion.png` es anterior al cambio de colores).

## Configuración

- **Fuentes, filtros, codificadores y servicios:** el motor entrega la lista de opciones de cada uno (`obs_properties`). Se muestran con el componente de OBS `shared/properties-view`, así que las opciones nuevas o de plugins aparecen solas. Ese componente depende de `obs-frontend-api`: hay que comprobar en la etapa 2 que funciona sin la ventana de OBS.
- **Opciones generales** (video, audio, grabación, red, atajos): el motor las aplica, pero la pantalla se hace aquí.
- **No aplica:** lo que solo existe para la ventana de OBS, como sus paneles y temas.

Bocetos: [configuracion.png](bocetos/configuracion.png) y [ajustes-entrada.png](bocetos/ajustes-entrada.png).

## Reglas de lanzamiento

- Un clic pone la entrada en previo. Doble clic la lanza a su destino habitual.
- Al lanzar a YouTube lo que está en previo, lo que estaba en YouTube pasa a previo, como en vMix.
- Si la sala sigue a YouTube, muestra lo mismo. Lanzar algo solo a la sala la vuelve independiente.
- Lanzar a una salida que está en negro la saca del negro.
- Una salida se puede vaciar. Vaciar YouTube vacía también las que lo siguen; las salidas extra solo se quitan si están vacías.
- No se puede quitar de la bóveda una entrada que está al aire.
- Cada pieza de una composición guarda su propio contenido: quitar de la bóveda la entrada original no la rompe.

## Reglas de reproducción

- Cada video se abre una sola vez: su posición es la misma en todas las salidas.
- Entrar al aire es pasar de ninguna salida a alguna: empieza a reproducirse. Salir es dejar de estar en todas: se detiene y vuelve a su punto de inicio, salvo que se elija conservar la posición.
- Al terminar actúa en cada salida donde está: último cuadro, repetir, volver a lo anterior, ir a otra entrada o negro. Eso no cambia si la sala sigue a YouTube.
- Si no hay nada anterior o la entrada elegida ya no existe, se queda en el último cuadro.
- En una composición manda su primer video visible que no se repita. Así puede llevar un fondo en bucle.
- Volumen, silencio y trozo elegido van con el contenido: se conservan al meterlo en una composición. Una cámara silenciada sigue silenciada.
- Un audio no es una imagen: lanzarlo lo hace sonar sin cambiar lo que se ve en ninguna salida.
- Un video que se estaba probando en previo se detiene al poner otra cosa en previo.
- La cuenta regresiva empieza al lanzarla y puede pasar sola a otra entrada al llegar a cero.

## Procesos separados

Lo que puede fallar o tardar corre fuera del programa principal. Si se cae, la transmisión sigue y el proceso se reinicia.

| Proceso | Si falla |
|---|---|
| Seguimiento de cámara | El programa principal ordena parar a la cámara |
| Página web para teléfonos | Se pierde el control remoto, no el del PC |
| Descargas | Se cancela esa descarga |

## Carpetas

- `obs-studio/`: motor, sin modificar.
- `app/`: ventana, bóveda, salidas, himnos, Biblia, avisos y audio.
- `ayudantes/`: procesos separados.
- `plugins/`: fuentes o filtros propios, si hacen falta.

## Nombre e identidad

El programa se llama **Centralive** (`centralive.exe`). Ante Windows usa el identificador `Centralive.Centralive` (barra de tareas y accesos) y el cerrojo `CentraliveAbierta`, que mira el instalador. Sus ajustes van en `%APPDATA%\Centralive`; los del nombre anterior se copian una vez al abrir, sin tocar la carpeta vieja.

Lo que queda guardado en proyectos y perfiles no lleva el nombre nuevo: los identificadores de fuentes (`transmision_pantalla`, `transmision_ventana`, `transmision_fundido`) siguen igual para que todo lo anterior se abra.
