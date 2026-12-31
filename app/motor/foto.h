#pragma once

#include "lectura_programa.h"

#include <QImage>
#include <QObject>

#include <functional>

class QThread;

// La lectura de la foto de un programa impreso: la mejora, la endereza y la pasa por
// leer_foto.exe, todo fuera del hilo de la ventana.

struct IdiomaLectura {
	QString etiqueta; // «es-ES».
	QString nombre;
};

struct LecturaFoto {
	// Por qué no se pudo; vacío si se leyó.
	QString error;
	// No se pidió idioma y no está el español: estos son los que hay.
	bool faltaEspanol = false;
	QList<IdiomaLectura> otros;
	// Derecha y sin mejorar, para verla al lado; las cajas de las líneas son sobre ella.
	QImage imagen;
	QList<LineaLeida> lineas;
};

// En grises, sin sombras y con el contraste subido; el texto queda oscuro sobre claro.
QImage mejorarFoto(const QImage &foto);
// Cuántos grados está inclinado el texto (positivo: baja hacia la derecha).
double inclinacionDe(const QImage &mejorada);

// Los idiomas que Windows puede leer aquí. Se llama desde cualquier hilo y tarda poco.
QList<IdiomaLectura> idiomasDeLectura();
// El español si está; si no, vacío.
QString idiomaEspanol(const QList<IdiomaLectura> &idiomas);
// Cómo agregar el español a Windows.
QString ayudaDeIdioma();

// Lee en el hilo que llama: solo para las pruebas y para «LectorFoto». Sin idioma, en
// español.
LecturaFoto leerFoto(const QString &ruta, const QString &idioma);

class LectorFoto : public QObject {
public:
	using QObject::QObject;
	~LectorFoto() override;
	bool leyendo() const { return hilo_ != nullptr; }
	// «listo» se llama en el hilo de este objeto. Con otra lectura en marcha no hace nada.
	void leer(const QString &ruta, const QString &idioma, std::function<void(const LecturaFoto &)> listo);

private:
	QThread *hilo_ = nullptr;
};
