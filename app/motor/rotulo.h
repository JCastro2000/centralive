#pragma once

#include "letras.h"

#include <QImage>

typedef struct obs_source obs_source_t;

// La letra dibujada a ese tamaño, con las medidas del estilo llevadas desde 1920x1080.
// El texto se achica para no salirse. Sin «conFondo» queda transparente detrás, para
// ponerla sobre un video; la franja lleva siempre la suya.
QImage pintarLetra(const EstiloLetra &estilo, const Letra &letra, const QSize &tamano, bool conFondo = true);

// El tipo de fuente que enseña una imagen ya pintada.
void registrarFuenteDeImagen();
// Referencia nueva.
obs_source_t *crearFuenteDeImagen(const QImage &imagen);
// Cuántas hay sin destruir: las pruebas miran que no se acumulen.
int imagenesDeLetraVivas();
