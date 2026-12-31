#pragma once

// Una cámara VISCA inventada en 127.0.0.1, en su propio hilo: contesta, se calla, tarda,
// pierde paquetes o responde errores, y lleva su posición para saber si se está moviendo.

#include "camara.h"

#include <QElapsedTimer>
#include <QList>
#include <QMutex>
#include <QNetworkDatagram>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>

#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <thread>

inline qint64 ahoraCamara()
{
	using namespace std::chrono;
	return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

class CamaraFalsa {
public:
	enum class Modo { Udp, ViscaIp, Tcp };
	struct Recibido {
		qint64 t;
		QByteArray visca;
	};

	// Cómo se porta. Se puede cambiar en marcha.
	std::atomic<bool> muda = false;        // Nunca contesta.
	std::atomic<bool> error = false;       // Las órdenes de memoria fallan.
	std::atomic<bool> sinFin = false;      // Confirma, pero no avisa de que llegó.
	std::atomic<int> perder = 0;           // Cuántos de los próximos no le llegan.
	std::atomic<int> perderParadas = 0;    // Cuántas de las próximas paradas no le llegan.
	std::atomic<int> perderMemorias = 0;   // Cuántas órdenes de memoria no le llegan.
	std::atomic<int> retrasoMs = 0;        // Lo que tarda en contestar.
	std::atomic<int> viajeMs = 500;        // Lo que tarda en llegar a una posición.
	std::atomic<bool> alReves = false;     // Informa la posición contando al contrario.
	std::atomic<int> reinicios = 0;        // Reinicios de secuencia recibidos (VISCA sobre IP).

	// «enPuerto» 0: uno libre cualquiera.
	explicit CamaraFalsa(Modo modo = Modo::Udp, quint16 enPuerto = 0) : modo_(modo), pedido_(enPuerto)
	{
		std::promise<quint16> puerto;
		auto futuro = puerto.get_future();
		hilo_ = std::thread([this, puerto = std::move(puerto)]() mutable { correr(std::move(puerto)); });
		puerto_ = futuro.get();
	}
	~CamaraFalsa()
	{
		salir_ = true;
		hilo_.join();
	}

	quint16 puerto() const { return puerto_; }

	QList<Recibido> recibidos() const
	{
		QMutexLocker b(&mutex_);
		return recibidos_;
	}
	void olvidar()
	{
		QMutexLocker b(&mutex_);
		recibidos_.clear();
	}
	// Cuántos mensajes iguales a «m» han llegado desde «desde».
	int cuantos(const QByteArray &m, qint64 desde = 0) const
	{
		int n = 0;
		for (const Recibido &r : recibidos())
			n += r.t >= desde && r.visca == m;
		return n;
	}
	// El momento del primero desde «desde»; -1 si no ha llegado.
	qint64 llego(const QByteArray &m, qint64 desde = 0) const
	{
		for (const Recibido &r : recibidos())
			if (r.t >= desde && r.visca == m)
				return r.t;
		return -1;
	}
	// Órdenes de girar o de zoom que no son de parar.
	int movimientos(qint64 desde = 0) const
	{
		int n = 0;
		for (const Recibido &r : recibidos()) {
			const QByteArray &m = r.visca;
			const bool giro = m.startsWith(QByteArray::fromHex("81010601")) && m != Visca::detener();
			const bool zoom = m.startsWith(QByteArray::fromHex("81010407")) && m != Visca::zoom(0);
			n += r.t >= desde && (giro || zoom);
		}
		return n;
	}
	bool moviendoAMano() const { return moviendo_; }
	bool viajando() const { return viajando_; }
	double pan() const { return pan_; }
	double tilt() const { return tilt_; }
	double zoom() const { return zoom_; }

private:
	struct Respuesta {
		qint64 cuando;
		QByteArray datos;
	};

	void correr(std::promise<quint16> puerto)
	{
		std::unique_ptr<QUdpSocket> udp;
		std::unique_ptr<QTcpServer> servidor;
		QTcpSocket *cliente = nullptr;
		if (modo_ == Modo::Tcp) {
			servidor = std::make_unique<QTcpServer>();
			servidor->listen(QHostAddress::LocalHost, pedido_);
			puerto.set_value(servidor->serverPort());
		} else {
			udp = std::make_unique<QUdpSocket>();
			udp->bind(QHostAddress::LocalHost, pedido_);
			seguirEscuchando(udp->socketDescriptor());
			puerto.set_value(udp->localPort());
		}
		QByteArray bufer;
		quint16 puertoCliente = 0;
		qint64 antes = ahoraCamara();
		while (!salir_) {
			QList<std::pair<QByteArray, quint32>> llegados;
			if (udp) {
				udp->waitForReadyRead(5);
				while (udp->hasPendingDatagrams()) {
					const QNetworkDatagram d = udp->receiveDatagram(512);
					if (!d.isValid())
						break;
					puertoCliente = quint16(d.senderPort());
					if (modo_ == Modo::ViscaIp) {
						const auto p = Visca::sinCabecera(d.data());
						if (p && (p->tipo == Visca::tipoOrden || p->tipo == Visca::tipoConsulta))
							llegados.append({p->datos, p->secuencia});
						else if (p && p->tipo == Visca::tipoControl)
							++reinicios;
					} else {
						llegados.append({d.data(), 0});
					}
				}
			} else {
				if (servidor->waitForNewConnection(cliente ? 0 : 5)) {
					// La anterior se deja leída antes de atender a la nueva.
					if (cliente) {
						cliente->waitForReadyRead(20);
						bufer += cliente->readAll();
						for (const QByteArray &m : Visca::cortar(bufer))
							llegados.append({m, 0});
						bufer.clear();
					}
					cliente = servidor->nextPendingConnection();
				}
				if (cliente) {
					if (cliente->waitForReadyRead(5))
						bufer += cliente->readAll();
					for (const QByteArray &m : Visca::cortar(bufer))
						llegados.append({m, 0});
				}
			}

			const qint64 ahora = ahoraCamara();
			const double dt = double(ahora - antes) / 1000;
			antes = ahora;
			pan_ = pan_ + vp_ * dt;
			tilt_ = tilt_ + vt_ * dt;
			zoom_ = zoom_ + vz_ * dt;
			if (viaje_ && ahora >= viaje_) {
				viaje_ = 0;
				viajando_ = false;
				if (!sinFin)
					responder(ahora, "9051ff", secuenciaViaje_);
			}
			for (const auto &[m, secuencia] : llegados)
				atender(m, secuencia, ahora);
			moviendo_ = vp_ != 0 || vt_ != 0 || vz_ != 0;

			while (!pendientes_.isEmpty() && pendientes_.first().cuando <= ahoraCamara()) {
				const QByteArray datos = pendientes_.takeFirst().datos;
				if (udp && puertoCliente)
					udp->writeDatagram(datos, QHostAddress::LocalHost, puertoCliente);
				else if (cliente) {
					cliente->write(datos);
					cliente->flush();
				}
			}
		}
	}

	// Cuatro medios bytes, como los manda la cámara.
	static QByteArray enNibbles(int v)
	{
		QByteArray hex;
		for (int bits = 12; bits >= 0; bits -= 4)
			hex += '0' + QByteArray::number(v >> bits & 0x0F, 16);
		return hex;
	}

	void responder(qint64 ahora, const char *hex, quint32 secuencia)
	{
		if (muda)
			return;
		QByteArray datos = QByteArray::fromHex(hex);
		if (modo_ == Modo::ViscaIp)
			datos = Visca::conCabecera(Visca::tipoRespuesta, secuencia, datos);
		pendientes_.append({ahora + retrasoMs, datos});
	}

	void atender(const QByteArray &m, quint32 secuencia, qint64 ahora)
	{
		if (m.size() < 4 || m.at(0) != '\x81' || m.back() != '\xff')
			return;
		const bool parada = m == Visca::detener() || m == Visca::zoom(0);
		const bool memoria = m.size() == 7 && m.mid(1, 3) == QByteArray::fromHex("01043f");
		for (const auto &[cuenta, toca] : {std::pair{&perder, true}, std::pair{&perderParadas, parada},
										   std::pair{&perderMemorias, memoria}})
			if (toca && *cuenta > 0) {
				--*cuenta;
				return;
			}
		{
			QMutexLocker b(&mutex_);
			recibidos_.append({ahora, m});
		}
		const auto byte = [&m](int i) { return int(static_cast<unsigned char>(m.at(i))); };
		if (m.mid(1, 3) == QByteArray::fromHex("010601") && m.size() == 9) {
			viaje_ = 0;
			viajando_ = false;
			vp_ = byte(6) == 1 ? -byte(4) * 30 : byte(6) == 2 ? byte(4) * 30 : 0;
			vt_ = byte(7) == 1 ? byte(5) * 30 : byte(7) == 2 ? -byte(5) * 30 : 0;
		} else if (m.mid(1, 3) == QByteArray::fromHex("010407")) {
			// «02»/«03», o «2p»/«3p» con velocidad.
			const int orden = byte(4) > 0x0F ? byte(4) >> 4 : byte(4);
			vz_ = orden == 2 ? 1000 : orden == 3 ? -1000 : 0;
		} else if (memoria) {
			if (error) {
				responder(ahora, "906041ff", secuencia);
				return;
			}
			responder(ahora, "9041ff", secuencia);
			if (byte(4) == 2) {
				viaje_ = ahora + viajeMs;
				viajando_ = true;
				secuenciaViaje_ = secuencia;
				return;
			}
		} else if (m == Visca::leerPosicion()) {
			const int s = alReves ? -1 : 1;
			const QByteArray datos = "9050" + enNibbles(s * int(pan_)) + enNibbles(s * int(tilt_)) + "ff";
			responder(ahora, datos.constData(), secuencia);
			return;
		} else if (m == Visca::leerZoom()) {
			const QByteArray datos = "9050" + enNibbles(int(zoom_)) + "ff";
			responder(ahora, datos.constData(), secuencia);
			return;
		} else if (m.mid(1, 3) == QByteArray::fromHex("010447") && m.size() == 9) {
			zoom_ = byte(4) << 12 | byte(5) << 8 | byte(6) << 4 | byte(7);
			responder(ahora, "9041ff", secuencia);
		} else if (m.at(1) == '\x09') {
			responder(ahora, "906002ff", secuencia);
			return;
		} else {
			responder(ahora, "9041ff", secuencia);
		}
		responder(ahora, "9051ff", secuencia);
	}

	const Modo modo_;
	const quint16 pedido_;
	quint16 puerto_ = 0;
	std::thread hilo_;
	std::atomic<bool> salir_ = false;
	mutable QMutex mutex_;
	QList<Recibido> recibidos_;
	QList<Respuesta> pendientes_;
	// Solo del hilo, salvo lo que se consulta desde fuera.
	double vp_ = 0, vt_ = 0, vz_ = 0;
	qint64 viaje_ = 0;
	quint32 secuenciaViaje_ = 0;
	std::atomic<bool> moviendo_ = false;
	std::atomic<bool> viajando_ = false;
	std::atomic<double> pan_ = 0, tilt_ = 0, zoom_ = 0;
};
