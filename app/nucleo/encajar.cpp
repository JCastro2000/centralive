#include "encajar.h"

#include <algorithm>

QRect encajar(const QSize &tamano, const QSize &lienzo)
{
	if (tamano.width() <= 0 || tamano.height() <= 0 || lienzo.width() <= 0 || lienzo.height() <= 0)
		return {};

	// En 64 bits para que los productos no desborden.
	const qint64 ancho = tamano.width();
	const qint64 alto = tamano.height();
	qint64 w = lienzo.width();
	qint64 h = lienzo.height();
	if (ancho * h >= w * alto)
		h = std::max<qint64>(1, (alto * w + ancho / 2) / ancho);
	else
		w = std::max<qint64>(1, (ancho * h + alto / 2) / alto);

	return QRect(static_cast<int>((lienzo.width() - w) / 2), static_cast<int>((lienzo.height() - h) / 2),
				 static_cast<int>(w), static_cast<int>(h));
}
