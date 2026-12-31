#pragma once

#include "camara_control.h"
#include "mando_lector.h"

#include <QObject>
#include <QTimer>

#include <functional>
#include <memory>

// Si ese mensaje de Windows avisa de que el PC se va a suspender.
bool esSuspension(const void *mensaje);

struct EntornoMando {
	std::function<const Configuracion &()> configuracion;
	// Falso en las pantallas donde el control no debe mover la cámara.
	std::function<bool()> puedeMover;
	// Una acción de los atajos; quien la recibe decide si se admite ahora.
	std::function<void(const QString &accion)> ejecutar;
	std::function<void(const QString &)> avisar;
	// Si el programa es la ventana que está delante.
	std::function<bool()> enPrimerPlano;
};

// El control de juego unido a la cámara. Todo en el hilo de la ventana, mirando a menudo
// la foto que deja el hilo de lectura. La cámara se mueve solo por «ControlPtz», como
// mano del operador, y se para en el acto al soltar, al desconectar o si algo impide
// saber lo que hace el control.
class ControlMando : public QObject {
public:
	static constexpr int cadaMs = 16;
	static constexpr int separacionMs = 50; // Entre dos cambios de velocidad.
	static constexpr int reboteMs = 250;    // Dos toques más juntos cuentan uno.
	static constexpr int sinDatosMs = 300;  // Sin foto nueva, el hilo se da por colgado.

	ControlMando(std::unique_ptr<FuenteMandos> fuente, ControlPtz &control, EntornoMando entorno);
	~ControlMando() override;

	// Tras cambiar la configuración.
	void configurar();
	// El PC se suspende o el programa se cierra: parar y volver a exigir el centro.
	void suspender();

	const Mando::Ajustes &ajustes() const { return ajustes_; }
	const FotoMandos &foto() const { return foto_; }
	// El que manda o, si ninguno se ha tocado, el que mandaría; nulo si no hay.
	const MandoConectado *mandoActual() const;
	// «Nombre, batería 80 %»; vacío sin control.
	QString texto() const;
	// Lo que conviene decir en los ajustes; vacío si todo va bien.
	QString problema() const;
	bool moviendo() const { return moviendo_; }
	// El siguiente botón va a «con» en vez de actuar; vacío lo cancela.
	void aprender(std::function<void(int boton)> con) { aprender_ = std::move(con); }

	void atender();

private:
	void parar();
	void anunciar(const FotoMandos &antes);

	std::unique_ptr<FuenteMandos> fuente_;
	ControlPtz &control_;
	EntornoMando entorno_;
	Mando::Ajustes ajustes_;
	Mando::Reparto reparto_;
	Mando::Conversor conversor_;
	FotoMandos foto_;
	QTimer reloj_;
	std::function<void(int)> aprender_;
	quint64 mandando_ = 0;
	bool sinLatido_ = false;
	bool moviendo_ = false;
	bool esperaCentro_ = false;
	Visca::Movimiento orden_;
	qint64 enviada_ = 0;
	qint64 sinCentroDesde_ = 0;
	qint64 tocado_[Mando::botones] = {};
};
