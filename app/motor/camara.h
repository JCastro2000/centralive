#pragma once

#include "visca.h"

#include <QList>
#include <QPoint>
#include <QString>

#include <functional>
#include <memory>
#include <optional>

// El control de la cámara PTZ por la red, en un hilo propio: la ventana nunca espera. Solo
// se envía a la dirección configurada, que no depende de ningún modelo.

enum class EnlacePtz { Udp, ViscaIp, Tcp };

struct DestinoPtz {
	QString ip; // IPv4; vacía: sin configurar.
	quint16 puerto = 5678;
	EnlacePtz tipo = EnlacePtz::Udp;
	bool valido() const;
	bool operator==(const DestinoPtz &) const = default;
};

// Los nombres con que se guardan.
QString nombreDeEnlace(EnlacePtz tipo); // «udp», «visca-ip», «tcp».
EnlacePtz enlaceDe(const QString &nombre);
quint16 puertoDeFabrica(EnlacePtz tipo);

enum class ConexionEstado {
	SinConfigurar,
	Conectando,
	Conectada,
	SinContestar, // Se envía, pero la cámara nunca ha contestado.
	NoResponde,   // Contestaba y dejó de hacerlo, o no se llega a ella.
};

// Cómo terminó una llamada a una posición o un guardado.
enum class ResultadoPtz { Pendiente, PorRespuesta, PorTiempo, SinRespuesta, Error, Cancelado };

class ConexionPtz {
public:
	// Junto al hilo de red corre «guardian_ptz.exe», que para la cámara si el programa muere
	// de golpe mientras la mueve. «registrar» recibe sus avisos, desde el hilo de red.
	// «guardian»: su ruta; vacía, junto al programa.
	explicit ConexionPtz(std::function<void(const QString &)> registrar = {}, const QString &guardian = {});
	// Para la cámara antes de irse.
	~ConexionPtz();
	ConexionPtz(const ConexionPtz &) = delete;
	ConexionPtz &operator=(const ConexionPtz &) = delete;

	// Si cambia la dirección, primero se para la cámara anterior.
	void configurar(const DestinoPtz &destino);
	DestinoPtz destino() const;

	// Movimiento a mano. Hay que llamar a «renovar» mientras siga pulsado: sin eso, a
	// los Visca::Ordenes::topeMs la cámara se para sola.
	void mover(const Visca::Movimiento &movimiento);
	// Falso si ya no hay nada que renovar (se paró por el tope).
	bool renovar();
	void soltar() { mover({}); }
	// Parada de todo, incluido el viaje a una posición.
	void detener();

	// Devuelven un número con el que preguntar por el resultado. «esperaMs» es cuánto se
	// tarda en darla por llegada si no contesta; «retrasoMs», cuánto se espera para enviar.
	int ir(int memoria, int esperaMs, int retrasoMs = 0);
	int guardar(int memoria);
	ResultadoPtz resultado(int numero) const;

	ConexionEstado estado() const;
	// El proceso del guardián; 0 si no hay ninguno.
	qint64 guardianPid() const;

	// Lo último que ha dicho la cámara (se le pregunta cada segundo quieta y unas
	// tres veces por segundo en movimiento).
	// Nada si no está conectada o no sabe contestarlo.
	std::optional<QPoint> posicion() const; // Giro y elevación, en sus unidades.
	std::optional<int> zoom() const;        // De 0 a 0xFFFF.
	// Lleva el zoom a un valor. Como el movimiento a mano, deja sin efecto el viaje.
	void fijarZoom(int posicion);

private:
	struct Compartido;
	class Hilo;
	std::unique_ptr<Compartido> c_;
};

// Busca cámaras preguntando una a una a las direcciones dadas, en otro hilo.
class BuscadorPtz {
public:
	static constexpr int esperaMs = 1500;
	explicit BuscadorPtz(const QList<DestinoPtz> &direcciones);
	~BuscadorPtz();
	bool terminado() const;
	QList<DestinoPtz> encontradas() const;

private:
	struct Compartido;
	std::unique_ptr<Compartido> c_;
};

// En Windows, un envío a un puerto cerrado deja sordo al socket UDP: con esto no.
void seguirEscuchando(qintptr socket);

// Las direcciones de la red local (solo redes privadas, como mucho 254 por adaptador).
QList<DestinoPtz> direccionesDeLaRedLocal();
