#pragma once

#include <QList>
#include <QString>

// En qué monitor va la sala. Aparte de la ventana para poder probarlo sin monitores.

struct PantallaDisponible {
	QString id;
	bool principal = false;
};

struct EleccionSala {
	QString id; // Vacío: la sala no está pedida.
	// El operador la eligió sabiendo que era la principal.
	bool enPrincipal = false;
};

// Índice de la pantalla donde debe estar, o -1 si no debe mostrarse. Nunca salta a
// otra: la principal solo si se eligió siéndolo.
inline int pantallaDeSala(const EleccionSala &eleccion, const QList<PantallaDisponible> &pantallas)
{
	for (int i = 0; i < pantallas.size(); ++i) {
		const PantallaDisponible &p = pantallas.at(i);
		// Dos monitores iguales comparten id: se sigue buscando uno permitido.
		if (p.id == eleccion.id && (!p.principal || eleccion.enPrincipal))
			return i;
	}
	return -1;
}
