#pragma once

#include "camara.h"
#include "motor.h"
#include "seguimiento_panel.h"

#include <QDeadlineTimer>
#include <QHash>
#include <QObject>
#include <QElapsedTimer>
#include <QTimer>

#include <functional>

struct EntornoPtz {
	std::function<Sesion *()> sesion;
	std::function<const Proyecto *()> proyecto; // Nulo al arrancar.
	std::function<const Configuracion &()> configuracion;
	std::function<void(const QString &)> avisar;
	// Los ajustes del seguimiento que hay que guardar en la configuración.
	std::function<void(const QJsonObject &)> guardarSeguimiento;
};

// El manejo de la cámara PTZ desde la ventana, esté o no abierta su página: movimiento a
// mano, posiciones y el cambio a la cámara general mientras la PTZ viaja. Es la puerta
// para todo lo que maneje la cámara (la página, los atajos y lo que venga), siempre desde
// el hilo de la ventana. Quien llama a «mover» tiene que llamar después a «detener» o a
// «mover» quieto: aquí se renueva solo, y si el que manda puede desaparecer (otro
// aparato por la red), es él quien vigila que siga ahí.
//
// El seguimiento de una persona también vive aquí. Cualquier otra orden (mover, detener,
// ir, guardar, zoom, cambiar de cámara o de dirección) lo pausa en el acto, venga de donde
// venga. Un «mover» quieto sin nada moviéndose a mano no cuenta como orden.
class ControlPtz : public QObject {
public:
	// Lo que se espera a que la cámara general esté en pantalla antes de mover la PTZ.
	static constexpr int cambioMs = 200;

	ControlPtz(Motor &motor, EntornoPtz entorno);

	// Tras cambiar la configuración o el proyecto.
	void configurar();
	// Antes de sustituir el proyecto: lo que se tapó ya no existe.
	void olvidar()
	{
		tapadas_.clear();
		alternadas_.clear();
	}

	bool configurada() const { return conexion_.destino().valido(); }
	ConexionEstado estado() const { return conexion_.estado(); }
	QString textoEstado() const;
	std::optional<QPoint> posicion() const { return conexion_.posicion(); }
	std::optional<int> zoom() const { return conexion_.zoom(); }
	void fijarZoom(int posicion);

	// Mientras no sea quieto, se renueva solo desde el hilo de la ventana.
	// «quien» distingue a quien mueve a mano: manda el último que empezó, y el «quieto»
	// de otro no le corta.
	void mover(const Visca::Movimiento &movimiento, const void *quien = nullptr);
	// Quién mueve ahora; nulo si fue la página, los teléfonos o nadie.
	const void *dueno() const { return dueno_; }
	void detener();
	// El botón «General / PTZ», sobre YouTube y las salidas que lo siguen: con la PTZ al
	// aire pone la general (y vuelve a lo que había al pulsar otra vez); con otra cosa al
	// aire no toca nada. Vacío, o por qué no se cambió. «alternar» es el operador (un
	// rebote no cuenta y detiene la automatización); «alternarSolo», una automatización.
	static constexpr int reboteMs = 250;
	QString alternar();
	QString alternarSolo();
	// Si la general está al aire y el botón pondría la PTZ.
	bool generalAlAire() const;
	void ir(int memoria);
	// Para una automatización: viaja sin poner la general (lo que haya al aire lo decide
	// ella), se olvida de lo que se hubiera tapado y no cuenta como mano del operador.
	// «retrasoMs»: lo que se espera antes de mover.
	void irSola(int memoria, int retrasoMs);
	// «listo» se llama cuando se sabe cómo fue, también si otra orden lo cancela.
	void guardar(int memoria, std::function<void(ResultadoPtz)> listo);

	// La última posición a la que se ha ido; -1 si después se movió a mano.
	int ultima() const { return ultima_; }
	bool viajando() const { return viaje_ != 0; }
	// Sin viaje ni movimiento a mano.
	bool quieta() const { return !viaje_ && !moviendo_; }
	// Por qué no se puede contar con la cámara: respondió con error o dejó de contestar.
	// Vacío si va bien, o si nunca contesta (entonces vale la llegada por tiempo).
	QString fallo() const;
	void olvidarFallo() { fallo_ = false; }
	// Si esa entrada enseña la PTZ, también dentro de una composición.
	bool usaPtz(const Entrada &entrada) const;

	// El operador tomó la cámara. «motivo» dice cómo («se movió la cámara a mano»).
	std::function<void(const QString &motivo)> alIntervenir;
	// Mientras sea verdadero, no se vuelve a poner lo que se tapó.
	std::function<bool()> retener;
	// Envuelve cada cambio de lo que está al aire hecho desde aquí.
	std::function<void(const std::function<void()> &)> alSustituir;

	// Seguir a una persona, pedido por el operador: cuenta como tomar la cámara. No
	// empieza si la cámara no está configurada o falta el ayudante o el modelo.
	void seguimiento(bool si);
	// Lo mismo para una automatización (como «irSola»). Vacío o por qué no se puede.
	QString seguimientoSolo(bool si);
	// Una automatización empieza a usar la cámara: el seguimiento, en pausa.
	void pausarSeguimiento() { seguidor_->pausar(); }
	bool seguimiento() const { return seguidor_->siguiendo(); }
	Seguimiento::Situacion situacionSeguimiento() const { return seguidor_->situacion(); }
	// Lo que necesita la página: el bloque, la capa y el clic.
	ControlSeguimiento &seguidorDeLaPagina() { return seguimiento_; }
	// Sigue a quien haya en ese punto de la imagen (de 0 a 1).
	void seguirEn(const QPointF &punto);
	void guardarAjustesDeSeguimiento(const Seguimiento::Ajustes &ajustes);
	// Cuando empieza o deja de seguir.
	std::function<void()> alCambiarSeguimiento;

	// Se ha dejado de mover sin que lo pidiera quien movía: que suelte sus botones.
	std::function<void()> alCortar;

private:
	struct Tapada {
		QUuid entrada; // La que tenía.
		quint64 decisiones = 0;
	};
	void atender();
	// Pone la cámara general donde estaba la PTZ. Falso si no hace falta o no se puede.
	bool tapar();
	void destapar();
	void viajar(int memoria, int retrasoMs);
	void sustituyendo(const std::function<void()> &cambio);
	// Qué haría el botón: nada con un motivo, o cambiar «quitar» por «poner».
	struct Cambio {
		QString motivo;
		bool aGeneral = false;
		QList<QUuid> salidas;
		QUuid quitar, poner;
	};
	Cambio prever() const;
	void aplicar(const Cambio &cambio);
	bool esGeneral(const Entrada &entrada) const;
	void soltarPendiente();
	void intervenir(const QString &motivo);
	void cortar();
	QString faltaParaSeguir() const;
	void irTapando(int memoria);
	// Lo único que llega a la cámara sin pausar el seguimiento.
	void moverSeguimiento(const Seguimiento::Mando &orden);
	Seguimiento::Camara estadoDeCamara() const;
	void anotarSentido(int pan, int tilt);
	void aprenderSentido();

	Motor &motor_;
	EntornoPtz entorno_;
	ConexionPtz conexion_;
	QTimer reloj_;
	bool moviendo_ = false;
	const void *dueno_ = nullptr;
	// Lo que puso el botón en cada salida, para volver.
	QHash<QUuid, Tapada> alternadas_;
	QElapsedTimer alternado_;
	// Hasta cuándo no se gira tras poner la general, y lo pedido mientras.
	QDeadlineTimer libre_{0};
	std::optional<Visca::Movimiento> pendiente_;
	bool fallo_ = false;
	int viaje_ = 0;
	int guardado_ = 0;
	std::function<void(ResultadoPtz)> guardadoListo_;
	int ultima_ = -1;
	QUuid ptz_;
	// Las salidas en las que se puso la general, y cuál se puso.
	QHash<QUuid, Tapada> tapadas_;
	QUuid general_;
	// Hacia dónde se mueve cada eje, desde cuándo y dónde estaba poco después de empezar.
	int sentidoPan_ = 0, sentidoTilt_ = 0;
	QElapsedTimer giroPan_, giroTilt_;
	std::optional<QPoint> desdePan_, desdeTilt_;
	bool siguiendoAntes_ = false;
	// Los últimos: al destruirse paran la cámara con todo lo anterior todavía en pie.
	ControlSeguimiento seguimiento_;
	Seguimiento::Seguidor *seguidor_ = &seguimiento_.seguidor();
};
