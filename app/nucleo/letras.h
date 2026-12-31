#pragma once

#include <QJsonObject>
#include <QString>

// La letra de un himno o un versículo tal como se proyecta: el texto y su referencia.
struct Letra {
	QString texto;
	QString pie; // «Himno 1 · 1 de 6», «Juan 3:16».
	// El número, si es de un himno: con él sube el micrófono ambiente.
	int himno = 0;
	bool operator==(const Letra &) const = default;
};

// El aspecto de la letra en una salida. Las medidas son sobre una imagen de 1920x1080.
struct EstiloLetra {
	bool franja = false; // Franja inferior semitransparente; si no, pantalla completa.
	QString fuente = QStringLiteral("Segoe UI");
	int tamano = 80;
	bool negrita = true;
	QString color = QStringLiteral("#ffffff");
	int contorno = 0;
	bool sombra = true;
	QString posicion = QStringLiteral("centro"); // arriba, centro, abajo
	int margen = 100;
	QString fondo = QStringLiteral("color"); // color, imagen, video
	QString colorFondo = QStringLiteral("#1a3350");
	QString archivoFondo;
	int opacidad = 72; // La de la franja, en tanto por ciento.
	bool referencia = true;

	bool operator==(const EstiloLetra &) const = default;
	QJsonObject aJson() const;
	// Lo que falte o no valga queda como estaba en «base».
	static EstiloLetra deJson(const QJsonObject &o, EstiloLetra base);
	// De fábrica: franja en YouTube y pantalla completa en las demás.
	static EstiloLetra deFabrica(bool youtube);
};
