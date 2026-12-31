#pragma once

#include "dialogos.h"
#include "proyecto.h"

#include <optional>

class QWidget;

// Los tipos de entrada que se arman en una ventana propia: fotos en secuencia,
// lista, cuenta regresiva, reloj y título.

bool tieneVentanaPropia(TipoContenido tipo);
// Los que se ofrecen en «Agregar» además de los de siempre, en orden.
QList<TipoContenido> tiposNuevos();
// Devuelve falso si se cancela; entonces «contenido» queda como estaba.
bool editarContenidoDeTipo(QWidget *parent, const Dialogos &dialogos, Contenido &contenido);
// Pide lo necesario y devuelve la entrada nueva, o nada si se cancela.
std::optional<Entrada> crearDeTipo(QWidget *parent, const Dialogos &dialogos, TipoContenido tipo);
// «Fotos en secuencia», «Reloj»…
QString nombreDeTipoNuevo(TipoContenido tipo);
