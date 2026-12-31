#pragma once

#include "seguimiento.h"

namespace Seguimiento {

// Pone a cada persona detectada el mismo número de un cuadro al siguiente, mirando dónde
// iba, su tamaño y el color de su ropa.
class Rastreador {
public:
	static constexpr int olvidoMs = 1500;
	// Devuelve las de «detectadas» con su número.
	QList<Persona> actualizar(const QList<Persona> &detectadas, qint64 ahora);

private:
	struct Pista {
		Persona persona;
		QPointF velocidad;
		qint64 visto = 0;
	};
	QList<Pista> pistas_;
	int ultimo_ = 0;
};

// El color de la ropa en una imagen BGRA: la franja del pecho de la caja.
Firma firmaDe(const uchar *bgra, int ancho, int alto, int paso, const QRectF &caja);

} // namespace Seguimiento
