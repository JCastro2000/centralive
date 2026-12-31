#pragma once

// El enlace con una cámara por cualquiera de sus tres medios. Lo usan el hilo de red del
// programa y «guardian_ptz.exe».

#include "camara.h"

#include <QHostAddress>
#include <QNetworkDatagram>
#include <QTcpSocket>
#include <QThread>
#include <QUdpSocket>

#include <memory>
#include <optional>

constexpr int conexionTcpMs = 500;

// El enlace con una cámara. Solo se usa desde su hilo.
class Enlace {
public:
	struct Recibido {
		QByteArray mensaje;
		quint32 secuencia = 0;
	};

	explicit Enlace(const DestinoPtz &destino) : destino_(destino), direccion_(destino.ip)
	{
		if (destino_.tipo == EnlacePtz::Tcp) {
			tcp_ = std::make_unique<QTcpSocket>();
			return;
		}
		udp_ = std::make_unique<QUdpSocket>();
		const QHostAddress local = direccion_.isLoopback() ? QHostAddress(QHostAddress::LocalHost)
														   : QHostAddress(QHostAddress::AnyIPv4);
		// Con VISCA sobre IP algunas cámaras contestan siempre a ese puerto.
		if (destino_.tipo != EnlacePtz::ViscaIp || direccion_.isLoopback() ||
			!udp_->bind(local, destino_.puerto, QAbstractSocket::ShareAddress))
			udp_->bind(local, 0);
		seguirEscuchando(udp_->socketDescriptor());
		reiniciarSecuencia();
	}

	bool abierto() const { return udp_ || tcp_->state() == QAbstractSocket::ConnectedState; }

	// Solo TCP: intenta conectar.
	bool conectar()
	{
		if (abierto())
			return true;
		tcp_->abort();
		tcp_->connectToHost(direccion_, destino_.puerto);
		bufer_.clear();
		return tcp_->waitForConnected(conexionTcpMs);
	}

	// Devuelve la secuencia usada, o nada si no se pudo enviar.
	std::optional<quint32> enviar(const QByteArray &mensaje)
	{
		if (!abierto())
			return {};
		if (tcp_) {
			if (tcp_->write(mensaje) != mensaje.size())
				return {};
			tcp_->flush();
			return 0;
		}
		QByteArray datos = mensaje;
		if (destino_.tipo == EnlacePtz::ViscaIp) {
			const bool consulta = mensaje.size() > 1 && mensaje.at(1) == '\x09';
			datos = Visca::conCabecera(consulta ? Visca::tipoConsulta : Visca::tipoOrden, ++secuencia_, mensaje);
		}
		if (udp_->writeDatagram(datos, direccion_, destino_.puerto) != datos.size())
			return {};
		return secuencia_;
	}

	// Espera como mucho «ms» y devuelve lo llegado de la cámara.
	QList<Recibido> recibir(int ms)
	{
		QList<Recibido> lista;
		if (tcp_) {
			if (!abierto()) {
				QThread::msleep(ms);
				return lista;
			}
			if (tcp_->bytesAvailable() || tcp_->waitForReadyRead(ms)) {
				bufer_ += tcp_->readAll();
				for (const QByteArray &m : Visca::cortar(bufer_))
					lista.append({m, 0});
			}
			return lista;
		}
		if (!udp_->hasPendingDatagrams() && !udp_->waitForReadyRead(ms)) {
			// Con un error (puerto cerrado) vuelve enseguida: que no gire en vacío.
			if (udp_->error() != QAbstractSocket::SocketTimeoutError)
				QThread::msleep(ms);
		}
		for (int i = 0; i < 32 && udp_->hasPendingDatagrams(); ++i) {
			const QNetworkDatagram d = udp_->receiveDatagram(512);
			if (!d.isValid())
				break;
			if (d.senderAddress().toIPv4Address() != direccion_.toIPv4Address())
				continue;
			if (destino_.tipo == EnlacePtz::ViscaIp) {
				const auto p = Visca::sinCabecera(d.data());
				if (p && p->tipo == Visca::tipoRespuesta)
					lista.append({p->datos, p->secuencia});
				continue;
			}
			QByteArray datos = d.data();
			for (const QByteArray &m : Visca::cortar(datos))
				lista.append({m, 0});
		}
		return lista;
	}

	void vaciar()
	{
		if (tcp_) {
			if (tcp_->bytesAvailable())
				tcp_->readAll();
			bufer_.clear();
			return;
		}
		while (udp_->hasPendingDatagrams() && udp_->receiveDatagram().isValid())
			;
	}

	void terminarDeEnviar()
	{
		if (tcp_ && abierto())
			tcp_->waitForBytesWritten(100);
	}

	// VISCA sobre IP: que la cámara vuelva a contar desde el principio.
	void reiniciarSecuencia()
	{
		if (destino_.tipo != EnlacePtz::ViscaIp || !udp_)
			return;
		udp_->writeDatagram(Visca::conCabecera(Visca::tipoControl, 0, QByteArray(1, '\x01')), direccion_,
							destino_.puerto);
		secuencia_ = 0;
	}

	bool conSecuencia() const { return destino_.tipo == EnlacePtz::ViscaIp; }
	bool esTcp() const { return tcp_ != nullptr; }

private:
	DestinoPtz destino_;
	QHostAddress direccion_;
	std::unique_ptr<QUdpSocket> udp_;
	std::unique_ptr<QTcpSocket> tcp_;
	QByteArray bufer_;
	quint32 secuencia_ = 0;
};
