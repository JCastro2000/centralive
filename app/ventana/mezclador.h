#pragma once

#include "motor.h"

#include <QFrame>
#include <QHash>

#include <functional>

class QLabel;
class QPushButton;
class QScrollArea;
class QSlider;
class QVBoxLayout;

// Una barra de nivel en dBFS, de -60 a 0.
class Medidor : public QWidget {
public:
	Medidor();
	void poner(const Nivel &nivel);
	double db() const { return visto_; }
	bool saturado() const { return saturado_; }

protected:
	void paintEvent(QPaintEvent *) override;

private:
	double visto_ = silencioDb;
	bool saturado_ = false;
};

struct AccionesMezclador {
	std::function<void(const QString &, const std::function<void(Proyecto &)> &)> cambiar;
	std::function<void(const QUuid &)> ajustes;
	std::function<void(const QUuid &)> filtros;
	std::function<void(bool)> plegado;
};

// El mezclador, a la derecha de la bóveda: la transmisión y una tira por entrada con
// sonido.
class Mezclador : public QFrame {
public:
	Mezclador(Motor &motor, AccionesMezclador acciones);
	// Pone al día las tiras; solo las rehace si cambian las entradas o su orden.
	void mostrar(const Sesion &sesion, const Proyecto &proyecto);
	void plegar(bool plegado);
	bool plegado() const { return plegado_; }

private:
	struct Tira {
		QFrame *marco = nullptr;
		QLabel *nombre = nullptr;
		QLabel *estado = nullptr;
		QLabel *cifra = nullptr;
		Medidor *medidor = nullptr;
		QSlider *volumen = nullptr;
		QPushButton *silencio = nullptr;
		QPushButton *audifonos = nullptr;
		// Solo en la del micrófono ambiente: automático, encendido o apagado.
		QPushButton *ambiente = nullptr;
	};
	Tira crear(const QUuid &id);
	void abrirMenu(const QUuid &id, const QPoint &punto);
	void cambiarContenido(const QString &accion, const QUuid &id, const std::function<void(Contenido &)> &poner);
	void ponerVolumen(const QUuid &id, double volumen);
	void leer();
	void ajustarPie();

	Motor &motor_;
	AccionesMezclador acciones_;
	const Proyecto *proyecto_ = nullptr;
	QHash<QUuid, Tira> tiras_; // La general, con id nulo.
	QList<QUuid> orden_;
	QWidget *cuerpo_ = nullptr;
	QScrollArea *zona_ = nullptr;
	QVBoxLayout *filas_ = nullptr;
	QPushButton *abrir_ = nullptr;
	QWidget *cabecera_ = nullptr;
	QLabel *pie_ = nullptr;
	bool plegado_ = false;
};
