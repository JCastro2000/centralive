# Seguimiento de cámara

Análisis del programa anterior de seguimiento, propio y en Python, leyendo el código. No se ha ejecutado ni probado con la cámara.

## La cámara

El control usa VISCA por IP, un protocolo común a muchas marcas, y ya funciona con la cámara actual. No se programa nada específico de un modelo: la IP y el puerto son configurables. El video entra por USB y el control va por Ethernet.

El seguimiento propio de la cámara está apagado y debe seguir así, para que no compita con el del programa.

## Qué se conserva

### Comunicación

VISCA directo sobre UDP, sin cabecera adicional, a `192.168.1.50:5678` (configurable).

| Acción | Bytes |
|---|---|
| Mover | `81 01 06 01 VV WW PP TT FF` |
| Detener | `81 01 06 01 03 03 03 03 FF` |
| Acercar / alejar / parar zoom | `81 01 04 07 02 FF` / `03` / `00` |
| Leer zoom | `81 09 04 47 FF` |
| Fijar zoom | `81 01 04 47 0p 0q 0r 0s FF` |

- `VV`: velocidad horizontal, 1 a 24. `WW`: velocidad vertical, 1 a 20.
- `PP`: 01 izquierda, 02 derecha, 03 quieto. `TT`: 01 arriba, 02 abajo, 03 quieto.
- Envía al cambiar la orden, con al menos 50 ms de separación, y la repite cada 300 ms. La repetición compensa los paquetes UDP perdidos.

### Parámetros iniciales

| Parámetro | Valor |
|---|---|
| Zona muerta horizontal y vertical | 0,21 |
| Desplazamiento vertical | 0,0 |
| Suavizado | 0,85 |
| Curva de arranque | 1,25 |
| Sensibilidad | 1,80 |
| Velocidad máxima | 12 |
| Límite inferior de captación | 0,60 |

El zip no trae `config.json`: son los valores de fábrica, no los ajustados en la iglesia.

### Forma de uso

Clic sobre la persona para fijarla, perfiles Rostro y Cuerpo con su zoom, y pausa del seguimiento.

## Fallos que no hay que heredar

1. **La cámara puede quedar moviéndose sola.** Si se pierde el video o se cierra el programa durante un movimiento, no se envía la orden de parar.
2. **No baja con los valores de fábrica.** El límite de captación (0,60) descarta a la persona justo antes de salir de la zona muerta (0,605).
3. **Se detiene en seco** al entrar en la zona muerta o al perder a la persona un solo cuadro. La espera prevista de 0,6 s no tiene efecto.
4. **Puede pasarse a otra persona.** Si pierde al objetivo, toma la primera que encuentre cerca en horizontal, no la más cercana ni la más parecida.
5. **La suavidad depende del PC.** Las rampas avanzan por cuadro y no por tiempo: en un equipo más lento la cámara responde distinto.
6. **El suavizado de posición está fijo en el código**; el control "Suavizado" solo afecta a la aceleración.
7. **No avisa si la cámara no responde**: los errores de red se ignoran.

## Mejoras propuestas

**Primero**
- Parada garantizada al cerrar, perder el video, pausar o si el análisis se cuelga.
- Frenado progresivo y espera real antes de dar por perdida a la persona.
- Movimiento calculado por tiempo, igual en cualquier PC.
- Indicador de conexión con la cámara.

**Después**
- Velocidad según el zoom: con mucho acercamiento, el mismo movimiento se ve más brusco.
- Reconocer a la persona también por su ropa y trayectoria, para no confundirla en un cruce.
- Encuadre con aire hacia donde camina o mira.
- Zonas límite, para que no siga a nadie fuera del escenario.
- Si se pierde a la persona, volver a una posición predefinida.
- Posiciones predefinidas (F8), con las órdenes de memoria de VISCA. Hay que probarlas en la cámara.

## Cómo integrarlo

El programa abre la cámara una sola vez y pasa la imagen a un proceso separado, que la analiza y devuelve dónde está la persona. Las órdenes a la cámara las da el programa principal: si el análisis falla, la detiene. No haría falta instalar Python.

**Imagen analizada:** la de la propia PTZ, que entra al PC por USB. Es lo que supone el cálculo actual: al girar la cámara, la persona vuelve al centro, así que el método se conserva.

**Conexión:** video por USB y control por Ethernet, así que hay que conocer la IP de la cámara. El programa tendrá un botón "Buscar cámara" que consulte la red local por VISCA y muestre las que respondan, además de la opción de escribir la IP a mano. No todas las cámaras responden a la búsqueda. Conviene fijar la IP en la cámara o en el router para que no cambie.

**Modelo de detección:** el actual usa YOLOv8 de Ultralytics, con licencia AGPL-3.0 (o comercial), que añade obligaciones a todo el programa. Propuesta: un modelo con licencia permisiva, como YOLOX o RTMPose (Apache 2.0), ejecutado con ONNX Runtime (MIT). Hay que confirmar la licencia de los pesos concretos y comparar la precisión.
