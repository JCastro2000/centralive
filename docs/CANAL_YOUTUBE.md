# Conectar el canal de YouTube

Se hace **una sola vez**, con la cuenta de Google que administra el canal. Toma unos 15
minutos. Al terminar, el programa pondrá solo el título y la miniatura de cada transmisión.

Antes de empezar, en YouTube:

- El canal tiene que tener activadas las transmisiones en vivo.
- Para poder poner miniaturas propias, el canal tiene que estar **verificado** (con un
  teléfono): [youtube.com/verify](https://www.youtube.com/verify).

## 1. Crear un proyecto en Google Cloud

1. Entra en [console.cloud.google.com](https://console.cloud.google.com/) con la cuenta del canal.
2. Arriba, abre el selector de proyectos y elige **Proyecto nuevo**. Nombre, por ejemplo:
   `Transmisión de la iglesia`. Pulsa **Crear** y deja ese proyecto elegido.

No hace falta tarjeta de crédito: lo que usa el programa es gratuito.

## 2. Encender la API de YouTube

1. En el menú, **APIs y servicios**, **Biblioteca**.
2. Busca **YouTube Data API v3**, ábrela y pulsa **Habilitar**.

## 3. La pantalla de consentimiento

1. En el menú, **Google Auth Platform**, **Branding**, y pulsa **Comenzar**.
2. Nombre de la aplicación: `Transmisión`. Correo de asistencia: el tuyo.
3. Público (Audience): **Externo**.
4. Correo de contacto: el tuyo. Acepta la política y pulsa **Crear**.
5. Ve a **Audience** (Público) y pulsa **Publish app** (Publicar aplicación), para que
   quede **In production** (En producción).

**Este paso es importante:** si la dejas en «Testing» (En pruebas), el permiso caduca a
los **7 días** y tendrás que volver a conectar el canal cada semana.

No hace falta pedir la verificación de Google: la aplicación es tuya y la usas solo tú.

## 4. Crear el cliente y descargar el archivo

1. **Google Auth Platform**, **Clients** (Clientes), **Create client** (Crear cliente).
2. Tipo de aplicación: **App de escritorio** (Desktop app). Nombre: `Programa`.
3. Pulsa **Crear** y, en la ventana que sale, **Descargar JSON**.

Descárgalo **en ese momento**: Google solo deja ver el secreto al crearlo. Si lo pierdes,
crea otro cliente. Ese archivo es privado: no lo compartas ni lo subas a ningún sitio.

## 5. Conectar el programa

1. En el programa: **Configuración**, **Canal de YouTube**.
2. **Importar archivo de Google…** y elige el archivo descargado. Después puedes borrarlo
   de Descargas: el programa guarda una copia cifrada que solo sirve en este PC.
3. **Conectar**. Se abre tu navegador.
4. Elige la cuenta del canal. Si tiene varios canales, Google pregunta cuál.
5. Saldrá **«Google no ha verificado esta aplicación»**. Es normal, porque la aplicación
   la creaste tú: pulsa **Configuración avanzada** y **Ir a Transmisión**.
6. Permite el acceso a YouTube. El navegador dirá que ya puedes volver al programa.

Comprueba que el nombre del canal que muestra el programa es el correcto. Si no lo es,
**Desconectar** y vuelve a conectar eligiendo el otro.

## 6. Los programas

En la misma página, pulsa **Editar** en cada programa (sábado en la mañana, sábado en la
tarde y miércoles en la tarde), escribe su **nombre**, elige su **miniatura** y pulsa
**Aplicar**. Mientras no tengan las dos cosas, no hacen nada.

Para que el programa reconozca la transmisión, en **Configuración**, **Emisión** tiene que
estar la misma **clave de transmisión** que usa el canal.

## Cómo se usa cada culto

Se trabaja como siempre: la misma clave para todo, y nada se programa antes.

1. **Al abrir** el programa elige el programa por el día y la hora y muestra su título y
   miniatura. No crea nada en YouTube.
2. **Al pulsar «Transmitir a YouTube»** crea el directo con ese título, la hora de ahora y su
   privacidad, lo une a tu clave, sube la miniatura y empieza. Si YouTube tarda más de unos
   segundos o falla, se transmite igual y el título y la miniatura se ponen después.
3. En la página de preparación queda el enlace del directo, con **Copiar enlace**.

## Qué hace y qué no hace

- Si ya hay una transmisión en espera **con tu clave** para ese horario, usa esa.
- Si se corta y vuelves a transmitir, o reinicias el programa, sigue en el mismo directo.
  Si el de hoy ya terminó, crea otro y lo avisa antes.
- Lo que esté en vivo y no sea de esta emisión no se toca sin preguntarte; lo terminado y lo
  de otros días, nunca.
- La primera vez que prepara una transmisión que ya existía, cambia el título que tuviera. En
  la lista se ve el de antes y **Volver al anterior** lo devuelve. La miniatura anterior no se
  puede recuperar.
- Después de esa primera vez, si cambias a mano el título en YouTube, lo respeta.
- Si hay varias transmisiones posibles, no elige: te pregunta. Si hay varias esperando con la
  misma clave, avisa de que podrían salir juntas.
- Si con tu clave solo hay transmisiones sin hora, o con una ya pasada (por ejemplo, de
  «Emitir ahora»), no elige ni crea otra sola: las ofrece en la lista.
- Fuera de horario y sin programa elegido, transmite sin tocar nada.
- En **Si no hay transmisión en espera** puedes elegir **No crear**.

## Si algo falla

- **El permiso caducó:** pulsa **Volver a conectar**. Si pasa cada semana, revisa que la
  aplicación esté «In production» (paso 3).
- **No deja poner la miniatura:** verifica el canal en youtube.com/verify.
- **Para quitar el permiso del todo:** **Desconectar**, o desde
  [myaccount.google.com/permissions](https://myaccount.google.com/permissions).
