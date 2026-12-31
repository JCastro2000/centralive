#pragma once

#include "culto.h"

#include <QList>
#include <QString>

#include <functional>

// El motor de las automatizaciones, sin pantalla. Lo que hace cada paso lo pone quien
// implementa «Mandos».

class Mandos {
public:
	virtual ~Mandos() = default;

	// Antes de empezar: por qué no se puede hacer ese paso ahora, o vacío.
	virtual QString revisar(const Paso &paso) = 0;
	// Hace el paso (todos menos las esperas, la cámara y el seguimiento). Vacío, o el
	// motivo del fallo.
	virtual QString hacer(const Paso &paso) = 0;
	// Una huella de lo que está al aire: si cambia sin que sea un paso, fue el operador.
	virtual QString alAire() = 0;
	// Si la PTZ se ve ahora en alguna salida.
	virtual bool ptzAlAire() = 0;
	// Pone la cámara general donde se veía la PTZ. Vacío o el motivo.
	virtual QString taparPtz() = 0;
	// Si el paso enseña la PTZ sin nombrarla por su rol (la entrada o una composición).
	virtual bool muestraPtz(const Paso &) { return false; }

	// La cámara y el seguimiento los conecta quien los tenga; vacías: no disponibles.
	// Manda la PTZ a una posición guardada.
	std::function<QString(const QString &posicion)> irAPosicion;
	// Si la PTZ ya terminó de moverse.
	std::function<bool()> camaraQuieta;
	// Reanudar (true) o pausar el seguimiento.
	std::function<QString(bool reanudar)> seguimiento;
	// Empieza una automatización que usa la cámara.
	std::function<void()> tomarCamara;
	// Las posiciones guardadas, para elegirlas en el editor.
	std::function<QStringList()> posiciones;
	// Por qué no hay cámara a la que mandar (sin configurar), o vacío.
	std::function<QString()> camaraAusente;
	// Si la cámara respondió error o dejó de contestar, el motivo.
	std::function<QString()> falloCamara;
	// Lo más que puede tardar en darse por llegada; el tope nunca es menor que eso.
	std::function<qint64()> topeCamara;
};

// El texto de por qué un paso necesita algo sin conectar, o vacío.
QString noDisponible(const Mandos &mandos, const Paso &paso);
// Si el paso enseña la PTZ.
bool lanzaPtz(const Paso &paso);

// Los pasos con los de las automatizaciones llamadas en su sitio. Vacío y el motivo si
// falta alguna o se llaman en círculo.
QList<Paso> pasosSeguidos(const Culto &culto, const QUuid &id, QString *motivo);

class Ejecutor {
public:
	// La cámara tarda en empezar a moverse: antes de esto no se le pregunta si llegó.
	static constexpr qint64 arranqueCamaraMs = 500;
	static constexpr qint64 topeCamaraMs = 20000;

	// «reloj» en milisegundos.
	Ejecutor(Mandos &mandos, std::function<qint64()> reloj);

	// Vacío si empezó (o ya terminó); si no, el motivo, sin haber tocado nada.
	QString empezar(const Culto &culto, const QUuid &id);
	// Cada poco mientras corre.
	void pulso();
	void cancelar();
	// Se detiene por algo que hizo el operador, sin tocar lo que hay al aire.
	void interrumpir(const QString &motivo);
	// Un cambio de lo que está al aire que no es del operador ni de un paso.
	void ajeno(const std::function<void()> &cambio);
	// Si la que corre mueve o enseña la PTZ.
	bool usaCamara() const { return corriendo_ && usaCamara_; }

	bool corriendo() const { return corriendo_; }
	// El paso que corre, desde 0, y cuántos son.
	int paso() const { return indice_; }
	int total() const { return int(pasos_.size()); }
	const QList<Paso> &pasos() const { return pasos_; }
	const QString &nombre() const { return nombre_; }

	// Cambió el paso o se detuvo.
	std::function<void()> alCambiar;
	// Terminó (motivo vacío) o se detuvo sola.
	std::function<void(const QString &motivo)> alTerminar;

private:
	void seguir();
	void terminar(const QString &motivo);
	// Se detuvo por un fallo: la PTZ no se queda al aire a medio mover.
	void fallar(const QString &motivo);
	bool camaraLlego(qint64 ahora) const;

	Mandos &mandos_;
	std::function<qint64()> reloj_;
	QList<Paso> pasos_;
	QString nombre_;
	QString huella_;
	int indice_ = 0;
	bool corriendo_ = false;
	bool dentro_ = false;
	bool usaCamara_ = false;
	// Cuándo empezó la espera del paso; -1 si no espera.
	qint64 desde_ = -1;
	// Cuándo se mandó la cámara; -1 si no está en camino.
	qint64 enviada_ = -1;
};
