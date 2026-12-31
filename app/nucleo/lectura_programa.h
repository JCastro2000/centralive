#pragma once

#include "culto.h"

#include <QList>
#include <QRectF>
#include <QString>
#include <QStringList>

#include <functional>

// Lo que se entiende de un programa impreso, ya leído de una foto o pegado como texto.

struct LineaLeida {
	QString texto;
	// Dónde está en la foto; vacía en un texto pegado.
	QRectF caja;
};

struct Propuesta {
	// Como se escribiría a mano: «Himno 25», «Juan 3:16-18», «Oración».
	QString texto;
	TipoPunto tipo = TipoPunto::Texto;
	int himno = 0;
	// Lo que se leyó, tal cual, y dónde.
	QString leido;
	QRectF caja;
	// Por qué hay que mirarlo; vacío si no hay dudas.
	QString duda;
	// Falso en lo que no parece una parte del culto: fechas y encabezados.
	bool incluir = true;
};

// El título del himno de ese número, o vacío si no está.
using TituloDeHimno = std::function<QString(int)>;

// Un himno, una cita o un texto escrito a mano o corregido al revisar. Aquí no se
// corrigen letras por números.
Propuesta puntoDeTexto(const QString &texto);

QList<Propuesta> analizarPrograma(const QList<LineaLeida> &lineas, const TituloDeHimno &titulo = {});
QList<LineaLeida> lineasDeTexto(const QString &texto);

// Verdadero si la cita no dice versículo: es el capítulo entero.
bool citaDeCapitulo(const QString &cita);
