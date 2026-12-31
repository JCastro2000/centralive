#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QUrl>
#include <QUrlQuery>

#include <functional>
#include <optional>

class QNetworkAccessManager;
class QTcpServer;
class QTcpSocket;

// Las llamadas a Google: la entrada en la cuenta (OAuth 2.0 para aplicaciones de
// escritorio, con PKCE y vuelta a 127.0.0.1) y la API de YouTube. Todo sin bloquear,
// con tiempos límite. Nada de lo que pasa por aquí se escribe en el registro.

struct DireccionesYoutube {
	QString autorizar, token, revocar, api, subida;
	static DireccionesYoutube google();
	// Todo bajo una sola dirección; para las pruebas, en 127.0.0.1.
	static DireccionesYoutube bajo(const QString &base);
};

// El que cada persona crea en Google Cloud («Aplicación de escritorio»).
struct ClienteOAuth {
	QString id, secreto;
	static std::optional<ClienteOAuth> deJson(const QByteArray &archivo, QString *motivo);
};

struct RespuestaApi {
	int estado = 0;
	QJsonObject json;
	QString razon; // La de Google: «quotaExceeded», «forbidden»…
	bool sinRed = false;
	bool sinPermiso = false; // Hay que volver a conectar.
	bool bien() const { return estado >= 200 && estado < 300; }
	// Merece la pena volver a intentarlo más tarde.
	bool pasajero() const;
	// Puede que Google sí lo hiciera y se perdiera la respuesta.
	bool dudosa() const { return sinRed || estado >= 500; }
	// Para la persona.
	QString motivo() const;
};

class Youtube : public QObject {
public:
	explicit Youtube(const DireccionesYoutube &direcciones, QObject *parent = nullptr);
	// Solo para las pruebas: el servidor fingido.
	void ponerDirecciones(const DireccionesYoutube &direcciones) { direcciones_ = direcciones; }

	ClienteOAuth cliente;
	QString permiso; // El de renovación.
	// Caducado o revocado: no se vuelve a intentar solo.
	std::function<void()> alCaducar;
	// Lo que dice la hora de cada respuesta, para avisar de un reloj mal puesto.
	std::function<void(const QDateTime &)> alFecha;

	QList<int> esperas{2000, 5000, 15000}; // Entre reintentos de un fallo pasajero.
	int limiteMs = 15000;
	int subidaMs = 60000;

	using Listo = std::function<void(const RespuestaApi &)>;
	// «repetible»: si no llega la respuesta, repetirlo no hace daño.
	void api(const QByteArray &verbo, const QString &ruta, const QUrlQuery &parametros, const QByteArray &cuerpo,
			 const QByteArray &tipo, bool repetible, Listo listo);
	void subirMiniatura(const QString &video, const QByteArray &imagen, const QByteArray &tipo, Listo listo);

	// Abre el navegador y espera la vuelta. Entrega el permiso, o el motivo del fallo.
	void entrar(const std::function<bool(const QUrl &)> &abrir, int limiteMs,
				std::function<void(const QString &motivo)> listo);
	void cancelarEntrada();
	bool entrando() const { return servidor_ != nullptr; }
	// Falso si Google no confirmó que lo anula.
	void revocar(std::function<void(bool)> listo);
	// Olvida el acceso y deja sin efecto lo que esté en camino.
	void olvidar();
	// Para las pruebas: el puerto pedido; 0, el que dé Windows.
	quint16 puertoPedido = 0;

private:
	struct Peticion {
		QByteArray verbo, cuerpo, tipo;
		QUrl url;
		bool repetible = true;
		bool renovada = false;
		int intento = 0;
		int limite = 15000;
		Listo listo;
	};
	void enviar(Peticion p);
	void renovar(std::function<void(const RespuestaApi &)> listo);
	void formulario(const QString &url, const QUrlQuery &campos, Listo listo);
	void atender(QTcpSocket *conexion);
	void terminarEntrada(const QString &motivo);
	void canjear(const QString &codigo);

	DireccionesYoutube direcciones_;
	QNetworkAccessManager *red_;
	QString acceso_;
	QDateTime accesoHasta_;
	int vuelta_ = 0;

	QTcpServer *servidor_ = nullptr;
	QByteArray estadoOAuth_, verificador_;
	QString vueltaUri_;
	std::function<void(const QString &)> entrada_;
	class QTimer *plazo_ = nullptr;
};
