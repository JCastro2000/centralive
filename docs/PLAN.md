# Plan de trabajo

Cada etapa termina con algo que se puede probar y no se pasa a la siguiente sin cumplir su condición ni sin repasar sus filas en [FUNCIONES_BASICAS.md](FUNCIONES_BASICAS.md). vMix sigue siendo el programa del culto hasta la etapa 9.

## Cómo se trabaja

Al PC de la iglesia solo se accede algunos días. Todo se desarrolla en el PC personal, sin cámaras ni mesa, usando simuladores. Lo que necesita el equipo real se junta en un **paquete de pruebas para la iglesia**: se ejecuta con doble clic, guía paso a paso y deja un informe en un archivo para revisarlo después.

Mientras una comprobación esté pendiente, la función correspondiente se construye con sus dos opciones previstas o con un ajuste que se pueda cambiar sin recompilar.

## Etapas

| # | Etapa | Termina cuando |
|---|---|---|
| 0 ✅ | **Preparación:** instalar herramientas, iniciar Git y compilar OBS sin cambios | El OBS compilado aquí abre y graba |
| 1 | **Comprobaciones en la iglesia** con herramientas pequeñas (ver abajo) | Se sabe qué opción usar en cada duda |
| 2 | **Base:** ventana propia, previsualización, directo, salidas YouTube y sala, grabación, y configuración de emisión, codificación, grabación, video y audio | 2 horas transmitiendo en privado sin cortes ni aumento continuo de memoria |
| 3 | **Bóveda:** entradas, composiciones, arrastrar y soltar, guardado, ajustes y filtros de cada entrada | Se arma un culto completo solo con el programa |
| 4 | **Audio y patentes:** recorrido por la mesa, vigilancia, avisos. Se completa la configuración: atajos, perfiles, red y avanzado, revisada contra la lista de OBS | Pasa las pruebas de fallo de audio |
| 5 | **Instalador y actualizaciones** | Una versión nueva llega sola al PC personal |
| 6 | **Himnos, Biblia y micrófono ambiente** | Se proyectan los himnos de un culto real desde el mismo PC |
| 7 | **Cámara:** posiciones, seguimiento, movimiento oculto | Sigue al locutor 30 minutos sin intervención |
| 8 | **Teléfonos:** fotos, enlaces, control remoto y descargas | Una persona maneja un ensayo sencillo desde el teléfono |
| 9 | **Orden del culto y automatizaciones** | Un ensayo completo sin usar vMix |

La etapa 1 no detiene a las demás: su paquete se prepara pronto y se ejecuta el primer día con acceso al PC de la iglesia. Una etapa que dependa del equipo real queda como "lista en simulador" hasta probarla allí. Las etapas 6, 7 y 8 no dependen entre sí y se pueden reordenar, salvo que controlar himnos o la cámara desde el teléfono necesita la etapa correspondiente.

## Etapa 1: qué comprobar en la iglesia

Una visita, fuera del culto. El paquete no instala nada ni cambia la configuración; la prueba de la cámara sí la mueve.

1. **PC:** procesador, tarjeta gráfica y memoria.
2. **Cámara:** si informa de su posición y de cuándo terminó de moverse, y si guarda posiciones.
3. **Mesa:** qué canales USB ve Windows, con y sin ASIO, y el nivel de ruido en silencio.
4. **Wi-Fi:** si un teléfono puede abrir una página servida por el PC.
5. **vMix:** fotos de su configuración de audio y salidas, para copiarla.
6. **Video de muestra:** unos minutos de la PTZ, para ajustar el seguimiento sin estar allí.

## Pruebas

**En cada cambio, automáticas**
- Búsqueda de himnos y citas bíblicas, importación de Biblias, ajuste de imágenes, órdenes a la cámara, guardado y recuperación del proyecto.

**Con simuladores, en el PC personal**
- Cámara falsa que responde VISCA, para probar movimientos y paradas sin la real.
- Entrada de audio falsa que se queda muda o se desconecta.
- Video grabado para el seguimiento, siempre el mismo, para comparar versiones.

**De fallo, antes de cada versión**

| Se provoca | Debe pasar |
|---|---|
| Desconectar el USB de la mesa | Aviso y recuperación sola |
| Oración en silencio | Ningún aviso |
| Desconectar la segunda pantalla | YouTube no se altera |
| Cortar internet 30 segundos | Reconecta y la grabación continúa |
| Cerrar a la fuerza el seguimiento | La cámara se detiene |
| Cerrar a la fuerza el programa | Al abrir recupera el proyecto |

**De resistencia:** 2 horas con todo funcionando, vigilando memoria, cuadros perdidos y sincronía de audio.

## Entrada en uso

1. **PC personal:** todas las etapas, con transmisiones privadas.
2. **Ensayo en la iglesia sin público**, desde la etapa 5.
3. **Culto con respaldo:** el programa en uso y vMix instalado y configurado para volver a él. vMix y el programa pueden no poder abrir las mismas cámaras a la vez, así que el cambio se ensaya antes.
4. **Uso normal:** tras varios cultos seguidos sin fallos.

Las actualizaciones nunca se instalan durante una transmisión y siempre se puede volver a la versión anterior.
