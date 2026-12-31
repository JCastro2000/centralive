#pragma once

#include <QByteArray>
#include <QList>

// Un código QR propio, suficiente para una dirección de la red local: modo de bytes,
// corrección de errores M (recupera un 15 %) y versiones 1 a 10 (hasta 213 bytes).
struct Qr {
	int lado = 0; // 0: el texto no cabe.
	QList<bool> modulos; // Por filas; true es oscuro.
	bool oscuro(int x, int y) const { return modulos.at(y * lado + x); }
};

Qr codigoQr(const QByteArray &texto);
// Las palabras de corrección de Reed-Solomon de un bloque de datos.
QByteArray correccionQr(const QByteArray &datos, int cuantas);
