#pragma once

// Lo común a las pruebas de tipos de entrada. Solo la incluye el archivo con main().

#include "programa.h"

#include "captura.h"
#include "editor.h"
#include "escritorio.h"
#include "nuevos.h"
#include "tipos.h"

#include <QSpinBox>

#include <thread>

namespace {

const QColor rojo(220, 0, 0), verde(0, 200, 0), azul(0, 0, 220), negro(0, 0, 0), blanco(255, 255, 255);

// Un himnario con letras inventadas: dos estrofas de una parte y un coro repetido.
QString himnarioInventado(const QString &carpeta, int cuantos)
{
	QJsonArray himnos;
	for (int n = 1; n <= cuantos; ++n) {
		const QString coro = u"Coro de prueba del himno %1,\nsegunda línea del coro."_s.arg(n);
		himnos.append(QJsonObject{
			{u"numero"_s, n},
			{u"titulo"_s, u"Canción inventada %1"_s.arg(n)},
			{u"autor"_s, u""_s},
			{u"diapositivas"_s,
			 QJsonArray{u"1. Primera línea de ensayo %1,\ny su compañera."_s.arg(n), coro,
						u"2. Tercera línea de ensayo %1,\ncuarta línea de ensayo."_s.arg(n), coro}}});
	}
	const QString ruta = carpeta + u"/himnario inventado.json"_s;
	escribir(ruta, QJsonDocument(himnos).toJson());
	return ruta;
}

void foto(QWidget *w, const char *nombre)
{
	const QString carpeta = qEnvironmentVariable("CAPTURAS");
	if (carpeta.isEmpty() || !w)
		return;
	// Lo que queda fuera de la pantalla no se pinta: la captura saldría con una franja.
	w->window()->move(0, 0);
	esperar(700);
	QDir().mkpath(carpeta);
	if (!imagenDeVentana(w->window()).save(carpeta + u'/' + QString::fromUtf8(nombre) + u".png"_s))
		comprobar(false, nombre, __FILE__, __LINE__);
}

bool color(const QImage &imagen, const QColor &quiero, int x = 960, int y = 540)
{
	if (imagen.isNull())
		return false;
	const QColor c = imagen.pixelColor(x * imagen.width() / 1920, y * imagen.height() / 1080);
	return std::abs(c.red() - quiero.red()) < 60 && std::abs(c.green() - quiero.green()) < 60 &&
		   std::abs(c.blue() - quiero.blue()) < 60;
}

bool sale(Motor &motor, const QColor &quiero, int ms = 3000, int x = 960, int y = 540)
{
	return llega([&] { return color(motor.capturar(YT), quiero, x, y); }, ms);
}

// Cuántos puntos claros hay: el texto blanco sobre negro.
int claros(const QImage &imagen)
{
	int n = 0;
	for (int y = 0; y < imagen.height(); y += 2)
		for (int x = 0; x < imagen.width(); x += 2)
			n += imagen.pixelColor(x, y).red() > 180;
	return n;
}

// El rectángulo donde dos imágenes del mismo tamaño difieren; vacío si son iguales.
QRect distinto(const QImage &a, const QImage &b)
{
	COMPROBAR(!a.isNull() && a.size() == b.size());
	int x1 = a.width(), y1 = a.height(), x2 = -1, y2 = -1;
	for (int y = 0; y < a.height(); ++y)
		for (int x = 0; x < a.width(); ++x)
			if (a.pixel(x, y) != b.pixel(x, y)) {
				x1 = std::min(x1, x), x2 = std::max(x2, x);
				y1 = std::min(y1, y), y2 = std::max(y2, y);
			}
	return x2 < 0 ? QRect() : QRect(QPoint(x1, y1), QPoint(x2, y2));
}

QImage cuadroGrabado(Motor &motor, const QString &base, const QString &nombre)
{
	const QString carpeta = base + u'/' + nombre;
	QDir().mkpath(carpeta);
	COMPROBAR(motor.grabar(carpeta).isEmpty());
	COMPROBAR(llega([&] { return motor.cuadrosGrabados() > 30; }, 6000));
	const QString archivo = motor.archivoGrabacion();
	motor.detenerGrabacion();
	COMPROBAR(llega([&] { return !motor.grabando(); }, 6000));
	const QString png = carpeta + u"/cuadro.png"_s;
	COMPROBAR(hecho(QString::fromUtf8(FFMPEG),
					{u"-v"_s, u"error"_s, u"-ss"_s, u"0.6"_s, u"-i"_s, archivo, u"-frames:v"_s, u"1"_s, png}));
	return QImage(png);
}

// El mayor desvío entre dos cuadros comprimidos.
int desvio(const QImage &a, const QImage &b)
{
	COMPROBAR(!a.isNull() && a.size() == b.size());
	int peor = 0;
	for (int y = 0; y < a.height(); y += 2)
		for (int x = 0; x < a.width(); x += 2) {
			const QColor p = a.pixelColor(x, y), q = b.pixelColor(x, y);
			peor = std::max({peor, std::abs(p.red() - q.red()), std::abs(p.green() - q.green()),
							 std::abs(p.blue() - q.blue())});
		}
	return peor;
}

template<class T> T *campo(QDialog *d, const char *nombre)
{
	T *t = d->findChild<T *>(QString::fromLatin1(nombre));
	if (!t) {
		std::printf("No hay «%s» en el diálogo\n", nombre);
		std::fflush(stdout);
		std::_Exit(1);
	}
	return t;
}

// Agrega desde el menú de la bóveda, contestando su ventana.
void agregar(Programa &p, TipoContenido tipo, std::function<void(QDialog *)> con)
{
	bool visto = false;
	p.alDialogo([&](QDialog *d) {
		visto = true;
		con(d);
		d->accept();
	});
	p.accion(p.ventana.get(), nombreDeTipoNuevo(tipo) + u"…"_s)->trigger();
	esperar(60);
	COMPROBAR(visto);
}

void lanzar(Programa &p, const QString &nombre)
{
	p.dobleClic(nombre);
	esperar(100);
}

void monitor(Programa &p, const char *boton)
{
	for (QPushButton *b : p.ventana->findChildren<QPushButton *>(QString::fromLatin1(boton)))
		if (b->isVisible()) {
			b->click();
			esperar(40);
			return;
		}
	comprobar(false, boton, __FILE__, __LINE__);
}

// Un PDF de verdad escrito a mano (esta compilación de Qt no trae QPdfWriter):
// una lámina de 960x540 puntos de cada color; la última lleva rayas finas.
QString crearPdf(const QString &ruta, const QList<QColor> &colores)
{
	QList<QByteArray> objetos{"<</Type/Catalog/Pages 2 0 R>>", {}};
	QByteArray hijos;
	for (int i = 0; i < colores.size(); ++i) {
		const QColor c = colores.at(i);
		QByteArray dibujo = QByteArray::number(c.redF()) + ' ' + QByteArray::number(c.greenF()) + ' ' +
							QByteArray::number(c.blueF()) + " rg 0 0 960 540 re f\n";
		if (i == colores.size() - 1)
			for (int x = 200; x < 760; x += 4)
				dibujo += "1 1 1 rg " + QByteArray::number(x) + " 90 2 50 re f\n";
		const int pagina = int(objetos.size()) + 1;
		hijos += QByteArray::number(pagina) + " 0 R ";
		objetos.append("<</Type/Page/Parent 2 0 R/MediaBox[0 0 960 540]/Contents " + QByteArray::number(pagina + 1) +
					   " 0 R>>");
		objetos.append("<</Length " + QByteArray::number(dibujo.size()) + ">>stream\n" + dibujo + "\nendstream");
	}
	objetos[1] = "<</Type/Pages/Kids[" + hijos + "]/Count " + QByteArray::number(colores.size()) + ">>";
	QByteArray pdf = "%PDF-1.4\n";
	QList<qsizetype> donde;
	for (int i = 0; i < objetos.size(); ++i) {
		donde.append(pdf.size());
		pdf += QByteArray::number(i + 1) + " 0 obj\n" + objetos.at(i) + "\nendobj\n";
	}
	const qsizetype tabla = pdf.size();
	pdf += "xref\n0 " + QByteArray::number(objetos.size() + 1) + "\n0000000000 65535 f \n";
	for (const qsizetype d : donde)
		pdf += QByteArray::number(d).rightJustified(10, '0') + " 00000 n \n";
	pdf += "trailer\n<</Size " + QByteArray::number(objetos.size() + 1) + "/Root 1 0 R>>\nstartxref\n" +
		   QByteArray::number(tabla) + "\n%%EOF\n";
	escribir(ruta, pdf);
	return ruta;
}

} // namespace
