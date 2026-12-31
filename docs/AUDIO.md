# Audio

Cómo se maneja el sonido con la mesa Allen & Heath Qu-16, conectada por USB. Es el mismo recorrido que ya se usa con vMix.

## Recorrido

```
videos del programa ──USB──> canal de la mesa ─┐
micrófonos e instrumentos ────────────────────┤ mezcla en la mesa
                                               └──USB──> programa ──> YouTube y grabación
micrófono ambiente ──salida propia de la mesa──USB──> programa (solo en himnos)
```

- **El audio de los videos nunca va directo a la transmisión.** Sale hacia la mesa y vuelve en la mezcla. En OBS es la opción "Solo monitorización", con la mesa como dispositivo; aquí debe ser lo predeterminado para todo video nuevo.
- **La mesa no debe devolver su propia mezcla al canal de los videos**, para no crear un bucle.
- La sala recibe el sonido desde la mesa, no desde el programa.

## A1. Micrófono ambiente automático (prioridad 2)

- Entrada propia para el micrófono ambiente, separada de la mezcla.
- Sube suavemente cuando hay un himno en pantalla y baja al quitarlo o pasar a otra cosa.
- Ajustes: nivel durante el himno, nivel en reposo y duración de la subida y la bajada. Inicio propuesto: 1 segundo para subir y 2 para bajar.
- Botón para forzarlo encendido o apagado.
- Usa los roles de F9: se define una vez qué entrada es "micrófono ambiente".

**En la mesa:** la salida debe tomarse antes del fader, para que no dependa de que alguien lo suba. El micrófono no debería ir además en la mezcla que vuelve por USB, porque se sumaría dos veces.

**Listo cuando:** al lanzar un himno se oye el ambiente en la transmisión y al quitarlo desaparece, sin tocar la mesa.

## A2. Vigilancia del audio (prioridad 1)

1. Si pasan 5 segundos sin señal de la mesa, el programa reinicia la entrada solo.
2. Si unos segundos después sigue sin señal, muestra un aviso grande y persistente en la pantalla del operador y en los teléfonos conectados. Nunca en la sala ni en YouTube.
3. Sigue reintentando y quita el aviso cuando vuelve el sonido.

También avisa, sin reiniciar nada, si la entrada está silenciada o con el volumen a cero en el programa durante una transmisión. El aviso trae un botón para activarla.

**Silencio no es lo mismo que fallo.** En una oración puede haber varios segundos callados. Con los micrófonos abiertos siempre queda algo de ruido de fondo, así que el límite será muy bajo y se ajustará con la mesa real.

**Listo cuando:** al desconectar el USB aparece el aviso, al reconectarlo se recupera solo, y una oración en silencio no lo activa.

## Lo que hay que resolver

**Separar el micrófono ambiente.** Según los foros de Allen & Heath, Windows normal (WDM) solo ofrece un par estéreo de la Qu hacia el PC; los demás canales requieren ASIO. OBS captura con WASAPI y no incluye ASIO. Opciones:

| Opción | A favor | En contra |
|---|---|---|
| **Añadir ASIO** | Canales separados y mezcla en estéreo | Más trabajo; hay que revisar licencias y si convive con la salida de los videos |
| **Repartir el par estéreo:** mezcla a la izquierda, ambiente a la derecha | Sencillo, sin ASIO | La transmisión queda en mono |

Propuesta: probar ASIO primero y dejar el reparto como alternativa. Las dos necesitan una prueba con la mesa.

**Reinicio de la entrada.** OBS ya reconecta si el dispositivo desaparece, pero no si sigue conectado y solo entrega silencio. Esa vigilancia es la parte nueva.
