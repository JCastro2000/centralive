#include "proxy.h"

#include "direcciones.h"

#include <QHostInfo>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>

using namespace Qt::StringLiterals;

namespace {

constexpr qint64 enEspera = 1 << 20;

// Pasa lo leído de uno a otro sin acumular más de la cuenta.
void pasar(QTcpSocket *de, QTcpSocket *a)
{
	while (de->bytesAvailable() > 0 && a->bytesToWrite() < enEspera)
		a->write(de->read(64 * 1024));
}

void unir(QTcpSocket *uno, QTcpSocket *otro)
{
	for (const auto &[de, a] : {std::pair{uno, otro}, std::pair{otro, uno}}) {
		de->setReadBufferSize(enEspera);
		QObject::connect(de, &QTcpSocket::readyRead, a, [de = de, a = a] { pasar(de, a); });
		QObject::connect(a, &QTcpSocket::bytesWritten, de, [de = de, a = a] { pasar(de, a); });
		QObject::connect(de, &QTcpSocket::disconnected, a, [de = de, a = a] {
			// Lo que quede por pasar, y se cierra.
			a->write(de->readAll());
			a->disconnectFromHost();
		});
		pasar(de, a);
	}
}

} // namespace

class ParteProxy : public QObject {
public:
	std::function<bool(const QHostAddress &)> permitida;
	std::function<bool(int)> puertoPermitido;
	std::function<QList<QHostAddress>(const QString &)> resolver; // Vacío: el del sistema.
	static constexpr int intentoMs = 4000;

	quint16 abrir()
	{
		auto *servidor = new QTcpServer(this);
		if (!servidor->listen(QHostAddress::LocalHost, 0))
			return 0;
		connect(servidor, &QTcpServer::newConnection, this, [this, servidor] {
			while (QTcpSocket *s = servidor->nextPendingConnection())
				atender(s);
		});
		return servidor->serverPort();
	}

private:
	void atender(QTcpSocket *cliente)
	{
		cliente->setParent(this);
		// Cerrado el cliente, se va todo lo suyo.
		connect(cliente, &QTcpSocket::disconnected, cliente, &QObject::deleteLater);
		auto *cabecera = new QByteArray;
		connect(cliente, &QObject::destroyed, this, [cabecera] { delete cabecera; });
		auto *lectura = new QMetaObject::Connection;
		*lectura = connect(cliente, &QTcpSocket::readyRead, this, [this, cliente, cabecera, lectura] {
			*cabecera += cliente->read(16 * 1024 - cabecera->size());
			const int fin = int(cabecera->indexOf("\r\n\r\n"));
			if (fin < 0) {
				if (cabecera->size() >= 16 * 1024)
					cerrar(cliente, "431 Request Header Fields Too Large");
				return;
			}
			disconnect(*lectura);
			delete lectura;
			pedir(cliente, *cabecera, fin);
		});
	}

	// Las direcciones de un nombre, una tras otra: en una red sin IPv6 la primera puede
	// no llegar. Siempre a una comprobada, no al nombre: que no cambie entre medias.
	void intentar(const QPointer<QTcpSocket> &cliente, QList<QHostAddress> quedan, int puerto, bool tunel,
				  const QByteArray &adelante, const QByteArray &resto)
	{
		if (!cliente)
			return;
		if (quedan.isEmpty()) {
			cerrar(cliente, "502 Bad Gateway");
			return;
		}
		const QHostAddress direccion = quedan.takeFirst();
		auto *destino = new QTcpSocket(cliente);
		auto *plazo = new QTimer(destino);
		plazo->setSingleShot(true);
		const auto siguiente = [=, this] {
			plazo->stop();
			destino->disconnect();
			destino->abort();
			destino->deleteLater();
			intentar(cliente, quedan, puerto, tunel, adelante, resto);
		};
		connect(plazo, &QTimer::timeout, destino, siguiente);
		connect(destino, &QTcpSocket::errorOccurred, destino, [destino, siguiente] {
			if (!destino->property("unido").toBool())
				siguiente();
		});
		connect(destino, &QTcpSocket::connected, destino, [=] {
			plazo->stop();
			destino->setProperty("unido", true);
			if (tunel)
				cliente->write("HTTP/1.1 200 Connection Established\r\n\r\n");
			destino->write(adelante + resto);
			unir(cliente, destino);
		});
		plazo->start(intentoMs);
		destino->connectToHost(direccion, quint16(puerto));
	}

	static void cerrar(QTcpSocket *cliente, const char *estado)
	{
		cliente->write("HTTP/1.1 " + QByteArray(estado) + "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
		cliente->disconnectFromHost();
	}

	void pedir(QTcpSocket *cliente, const QByteArray &cabecera, int fin)
	{
		const int salto = int(cabecera.indexOf("\r\n"));
		const QList<QByteArray> linea = cabecera.left(salto).split(' ');
		if (linea.size() != 3) {
			cerrar(cliente, "400 Bad Request");
			return;
		}
		const bool tunel = linea[0] == "CONNECT";
		const QUrl url = tunel ? QUrl(u"https://"_s + QString::fromLatin1(linea[1]))
							   : QUrl(QString::fromLatin1(linea[1]));
		const QString host = url.host();
		const int puerto = url.port(tunel ? 443 : 80);
		if (host.isEmpty() || (!tunel && url.scheme() != u"http"_s) || !puertoPermitido(puerto)) {
			cerrar(cliente, "403 Forbidden");
			return;
		}
		QByteArray adelante;
		QByteArray resto = cabecera.mid(fin + 4);
		if (!tunel) {
			// Se pide al sitio como se le pediría directamente, y una sola cosa por conexión.
			adelante = linea[0] + ' ' + url.toEncoded(QUrl::RemoveScheme | QUrl::RemoveAuthority |
													  QUrl::FullyEncoded);
			adelante += ' ' + linea[2] + "\r\n";
			for (const QByteArray &l : cabecera.mid(salto + 2, fin - salto - 2).split('\n')) {
				const QByteArray t = l.trimmed();
				const QByteArray n = t.left(t.indexOf(':')).toLower();
				if (!t.isEmpty() && n != "proxy-connection" && n != "connection")
					adelante += t + "\r\n";
			}
			adelante += "Connection: close\r\n\r\n";
		}
		const QPointer<QTcpSocket> sigue(cliente);
		const auto conectar = [this, sigue, tunel, puerto, adelante, resto](const QList<QHostAddress> &direcciones) {
			if (!sigue)
				return;
			// Basta una dirección de casa para no fiarse de ese nombre.
			if (direcciones.isEmpty() || !std::ranges::all_of(direcciones, permitida)) {
				cerrar(sigue, "403 Forbidden");
				return;
			}
			intentar(sigue, direcciones, puerto, tunel, adelante, resto);
		};
		QHostAddress literal;
		if (literal.setAddress(host))
			conectar({literal});
		else if (resolver)
			conectar(resolver(host));
		else
			QHostInfo::lookupHost(host, this, [conectar](const QHostInfo &info) { conectar(info.addresses()); });
	}
};

ProxyFiltro::ProxyFiltro(std::function<bool(const QHostAddress &)> permitida, std::function<bool(int)> puerto,
						 std::function<QList<QHostAddress>(const QString &)> resolver)
{
	parte_ = new ParteProxy;
	parte_->permitida = permitida ? std::move(permitida) : direccionPublica;
	parte_->puertoPermitido = puerto ? std::move(puerto) : [](int p) { return p == 80 || p == 443; };
	parte_->resolver = std::move(resolver);
	parte_->moveToThread(&hilo_);
	hilo_.start();
	quint16 abierto = 0;
	QMetaObject::invokeMethod(parte_, [this, &abierto] { abierto = parte_->abrir(); }, Qt::BlockingQueuedConnection);
	if (abierto)
		direccion_ = u"http://127.0.0.1:%1"_s.arg(abierto);
}

ProxyFiltro::~ProxyFiltro()
{
	QMetaObject::invokeMethod(parte_, [this] { delete parte_; }, Qt::BlockingQueuedConnection);
	hilo_.quit();
	hilo_.wait();
}
