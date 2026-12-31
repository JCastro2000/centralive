#pragma once

#include <QByteArray>
#include <QImage>
#include <QString>

// Las miniaturas de YouTube: comprobar que una imagen sirve y, si no, ajustarla sin tocar
// el archivo original. Son funciones sin ventana, para usarlas en otro hilo.

// Los límites, en un solo sitio. La API admite hoy 50 MB y la ayuda de YouTube ha dicho
// 2 MB: se trabaja con 2 MB, que vale en los dos casos.
struct LimitesMiniatura {
	static constexpr qint64 bytes = 2'000'000;
	static constexpr qint64 bytesDeReintento = 1'000'000; // Si aun así YouTube la rechaza.
	static constexpr int ancho = 1280, alto = 720;        // No se reduce por debajo.
	static constexpr int anchoMaximo = 3840;
	static constexpr int anchoMinimo = 640; // Menos: se avisa y se deja.
	static constexpr qint64 archivoMaximo = 100'000'000;
	static constexpr qint64 puntosMaximos = 120'000'000;
};

struct MiniaturaLeida {
	QImage imagen; // Ya derecha y en sRGB.
	QByteArray bytes;
	QString extension; // «jpg» o «png» si el archivo vale tal cual.
	qint64 peso = 0;
	bool sirve = false;    // Se usa sin tocar.
	bool apaisada = false; // Es 16:9.
	bool transparente = false;
	QString aviso;
	QString motivo; // Si no se puede usar.
};
MiniaturaLeida leerMiniatura(const QString &ruta);

struct Encuadre {
	bool recortar = false; // Si no: completa, con el fondo desenfocado.
	double x = 0.5, y = 0.5; // Dónde cae el recorte, de 0 a 1.
};

struct MiniaturaHecha {
	QByteArray datos;
	QString extension;
	QString nota; // «Ajustada: de 8,4 MB a 1,7 MB».
	QString aviso;
};
// Vacía si no se pudo.
MiniaturaHecha hacerMiniatura(const MiniaturaLeida &original, const Encuadre &encuadre,
							  qint64 tope = LimitesMiniatura::bytes);
// Cómo queda, sin codificar; para la vista previa, al ancho pedido.
QImage componerMiniatura(const QImage &original, const Encuadre &encuadre, int ancho = 0);
QString comoMB(qint64 bytes);
