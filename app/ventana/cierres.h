#pragma once

#include <QString>

// Verdadero si el mensaje de Windows («MSG») dice que la sesión se está cerrando ya.
bool esFinDeSesion(const void *mensaje);

// Saber si la vez anterior el programa se cerró de golpe, y dejar esta vez un ayudante
// dormido (motor/vigilante.cpp) que escriba un volcado si vuelve a pasar. El ayudante no
// se conecta al programa: solo espera a que este le avise.
class Cierres {
public:
	// Con «vigilante» se arranca ese programa; vacío, solo se lleva la marca.
	Cierres(const QString &carpeta, const QString &vigilante);
	~Cierres() { terminarBien(); }
	Cierres(const Cierres &) = delete;

	bool anteriorInesperado() const { return inesperado_; }
	// El programa se está cerrando como es debido.
	void terminarBien();

	static QString carpetaVolcados(const QString &carpeta);

private:
	QString marca_;
	bool inesperado_ = false;
};

// Los fallos del programa avisan al ayudante antes de cerrarse. Va después de arrancar el
// motor y se puede repetir, por si alguna biblioteca puso después su propio manejador.
void atraparCierres();
// Un fallo sin excepción que alguien más detecta (libobs, por ejemplo).
void avisarCierre(unsigned codigo);
