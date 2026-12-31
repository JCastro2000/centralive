#pragma once

#include "dialogos.h"
#include "motor.h"

// Las dos ventanas enseñan los cambios al momento con Motor::probarContenido y
// devuelven falso si se cancela; entonces queda como estaba.

// La lista de filtros de una entrada y las opciones del elegido.
bool editarFiltros(QWidget *parent, Motor &motor, const Dialogos &dialogos, const Entrada &entrada,
				   Contenido &contenido);
// Las opciones propias de la fuente: resolución de una cámara, decodificación de un video…
bool editarOpciones(QWidget *parent, Motor &motor, const Dialogos &dialogos, const Entrada &entrada,
					Contenido &contenido);
