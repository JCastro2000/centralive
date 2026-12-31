#pragma once

// Un YouTube y un Google de mentira, con memoria, en 127.0.0.1. Ninguna petición sale
// del PC. Se le pueden pedir fallos: errores, lentitud y respuestas perdidas.

#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

#include <memory>

using namespace Qt::StringLiterals;

struct FalloFalso {
	QString contiene; // «GET /youtube/v3/liveStreams», «PUT», «/bind»…
	int estado = 500;
	QString razon = u"backendError"_s;
	int veces = 1;
	// Hace lo pedido y corta sin contestar.
	bool perderRespuesta = false;
	int demoraMs = 0; // Contesta bien, pero tarde.
};

class YoutubeFalso : public QObject {
public:
	struct Video {
		QString id, titulo, descripcion, categoria, privacidad = u"public"_s, estado = u"ready"_s, flujo;
		QDateTime inicio, fin, empezo;
		QByteArray miniatura, tipo;
		bool autoInicio = false, autoFin = false;
	};
	struct Flujo {
		QString id, clave;
	};

	QList<Video> videos;
	QList<Flujo> flujos;
	QString canal = u"Canal de ejemplo"_s;
	bool sinCanal = false;
	QList<FalloFalso> fallos;
	QStringList escrituras; // «PUT v1», «insert», «bind v1», «thumb v1».
	QStringList peticiones; // «GET /youtube/v3/channels».
	QString fecha;          // La cabecera Date; vacía: no se manda.
	int tamanoMaximo = 0;   // Miniaturas mayores se rechazan; 0, sin límite.

	// La entrada.
	QByteArray desafio;
	QString redireccion;
	QString permisoVigente = u"permiso-secreto-de-renovacion"_s;
	QString accesoVigente = u"acceso-secreto-1"_s;
	bool anulado = false;
	int accesos = 1;
	QStringList formularios; // Cuerpos de /token y /revoke.

	YoutubeFalso()
	{
		servidor_.listen(QHostAddress::LocalHost, 0);
		connect(&servidor_, &QTcpServer::newConnection, this, [this] {
			while (QTcpSocket *c = servidor_.nextPendingConnection())
				atender(c);
		});
	}

	QString base() const { return u"http://127.0.0.1:%1"_s.arg(servidor_.serverPort()); }

	Video *video(const QString &id)
	{
		for (Video &v : videos)
			if (v.id == id)
				return &v;
		return nullptr;
	}

	// Llega señal con esa clave: salen todas las que esperan en ese flujo con inicio
	// automático, como haría YouTube.
	int recibirSenal(const QDateTime &cuando, const QString &flujo = u"flujo-1"_s)
	{
		int salen = 0;
		for (Video &v : videos)
			if (v.flujo == flujo && v.autoInicio && (v.estado == u"ready" || v.estado == u"created")) {
				v.estado = u"live"_s;
				v.empezo = cuando;
				++salen;
			}
		return salen;
	}

	QString agregar(const QDateTime &inicio, const QString &titulo = u"Sin nombre"_s, const QString &flujo = u"flujo-1"_s,
					const QString &estado = u"ready"_s)
	{
		Video v;
		v.id = u"v%1"_s.arg(++ultimo_);
		v.titulo = titulo;
		v.inicio = inicio;
		v.flujo = flujo;
		v.estado = estado;
		videos.append(v);
		return v.id;
	}

private:
	static QJsonObject json(const Video &v)
	{
		QJsonObject snippet{{u"title"_s, v.titulo},
							{u"description"_s, v.descripcion},
							{u"scheduledStartTime"_s, v.inicio.toUTC().toString(Qt::ISODate)}};
		if (!v.categoria.isEmpty())
			snippet.insert(u"categoryId"_s, v.categoria);
		if (v.fin.isValid())
			snippet.insert(u"scheduledEndTime"_s, v.fin.toUTC().toString(Qt::ISODate));
		if (v.empezo.isValid())
			snippet.insert(u"actualStartTime"_s, v.empezo.toUTC().toString(Qt::ISODate));
		QJsonObject contenido{{u"enableAutoStart"_s, v.autoInicio}};
		if (!v.flujo.isEmpty())
			contenido.insert(u"boundStreamId"_s, v.flujo);
		return {{u"id"_s, v.id},
				{u"snippet"_s, snippet},
				{u"status"_s, QJsonObject{{u"privacyStatus"_s, v.privacidad}, {u"lifeCycleStatus"_s, v.estado}}},
				{u"contentDetails"_s, contenido}};
	}

	static QByteArray error(int estado, const QString &razon)
	{
		return QJsonDocument(QJsonObject{
								 {u"error"_s, QJsonObject{{u"code"_s, estado},
														  {u"errors"_s, QJsonArray{QJsonObject{{u"reason"_s, razon}}}}}}})
			.toJson();
	}

	static QByteArray cuerpo(const QJsonObject &o) { return QJsonDocument(o).toJson(); }

	void atender(QTcpSocket *c)
	{
		auto datos = std::make_shared<QByteArray>();
		connect(c, &QTcpSocket::disconnected, c, &QObject::deleteLater);
		connect(c, &QTcpSocket::readyRead, this, [this, c, datos] {
			datos->append(c->readAll());
			const qsizetype fin = datos->indexOf("\r\n\r\n");
			if (fin < 0)
				return;
			const QList<QByteArray> cabeceras = datos->left(fin).split('\n');
			qsizetype largo = 0;
			QByteArray autorizacion, tipo;
			for (const QByteArray &l : cabeceras) {
				const qsizetype dos = l.indexOf(':');
				const QByteArray nombre = l.left(dos).toLower(), valor = l.mid(dos + 1).trimmed();
				if (nombre == "content-length")
					largo = valor.toLongLong();
				else if (nombre == "authorization")
					autorizacion = valor;
				else if (nombre == "content-type")
					tipo = valor;
			}
			if (datos->size() < fin + 4 + largo)
				return;
			const QList<QByteArray> linea = cabeceras.first().trimmed().split(' ');
			const QByteArray entrada = datos->mid(fin + 4, largo);
			datos->clear();
			responder(c, linea.value(0), QUrl::fromEncoded("http://h" + linea.value(1)), autorizacion, tipo, entrada);
		});
	}

	void responder(QTcpSocket *c, const QByteArray &verbo, const QUrl &url, const QByteArray &autorizacion,
				   const QByteArray &tipo, const QByteArray &entrada)
	{
		const QString pedido = QString::fromLatin1(verbo) + u' ' + url.path();
		peticiones.append(pedido);
		int estado = 200;
		QByteArray salida;
		bool perder = false;
		int demora = 0;
		bool cortado = false;
		for (FalloFalso &f : fallos)
			if (f.veces > 0 && pedido.contains(f.contiene)) {
				--f.veces;
				if (f.perderRespuesta) {
					perder = true;
				} else if (f.demoraMs) {
					demora = f.demoraMs;
				} else {
					estado = f.estado;
					salida = pedido.contains(u"/token"_s) ? cuerpo({{u"error"_s, f.razon}}) : error(f.estado, f.razon);
					cortado = true;
				}
				break;
			}
		if (!cortado)
			hacer(verbo, url, autorizacion, tipo, entrada, estado, salida);
		if (perder) {
			c->abort();
			return;
		}
		QByteArray respuesta = "HTTP/1.1 " + QByteArray::number(estado) +
							   " X\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " +
							   QByteArray::number(salida.size()) + "\r\n";
		if (!fecha.isEmpty())
			respuesta += "Date: " + fecha.toLatin1() + "\r\n";
		respuesta += "\r\n" + salida;
		QTimer::singleShot(demora, c, [c, respuesta] {
			c->write(respuesta);
			c->disconnectFromHost();
		});
	}

	void hacer(const QByteArray &verbo, const QUrl &url, const QByteArray &autorizacion, const QByteArray &tipo,
			   const QByteArray &entrada, int &estado, QByteArray &salida)
	{
		const QString ruta = url.path();
		const QUrlQuery q(url);
		const auto campo = [&q](const char *n) { return q.queryItemValue(QString::fromLatin1(n), QUrl::FullyDecoded); };
		if (ruta == u"/token" || ruta == u"/revoke") {
			QUrlQuery f(QString::fromUtf8(entrada));
			const auto dato = [&f](const char *n) {
				return f.queryItemValue(QString::fromLatin1(n), QUrl::FullyDecoded);
			};
			formularios.append(QString::fromUtf8(entrada));
			if (ruta == u"/revoke") {
				anulado = true;
				salida = "{}";
				return;
			}
			const bool canje = dato("grant_type") == u"authorization_code";
			const bool bien =
				canje ? dato("code") == u"codigo-bueno" && dato("redirect_uri") == redireccion &&
							QCryptographicHash::hash(dato("code_verifier").toLatin1(), QCryptographicHash::Sha256)
									.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals) == desafio
					  : dato("refresh_token") == permisoVigente && !anulado;
			if (!bien || dato("client_secret") != u"secreto-del-cliente") {
				estado = 400;
				salida = cuerpo({{u"error"_s, u"invalid_grant"_s}});
				return;
			}
			if (canje)
				anulado = false;
			accesoVigente = u"acceso-secreto-%1"_s.arg(++accesos);
			QJsonObject o{{u"access_token"_s, accesoVigente},
						  {u"expires_in"_s, 3600},
						  {u"scope"_s, u"https://www.googleapis.com/auth/youtube"_s}};
			if (canje)
				o.insert(u"refresh_token"_s, permisoVigente);
			salida = cuerpo(o);
			return;
		}
		if (autorizacion != "Bearer " + accesoVigente.toLatin1() || anulado) {
			estado = 401;
			salida = error(401, u"authError"_s);
			return;
		}
		if (ruta == u"/youtube/v3/channels") {
			QJsonArray items;
			if (!sinCanal)
				items.append(QJsonObject{{u"id"_s, u"UC1"_s},
										 {u"snippet"_s, QJsonObject{{u"title"_s, canal}, {u"customUrl"_s, u"@ejemplo"_s}}}});
			salida = cuerpo({{u"items"_s, items}});
		} else if (ruta == u"/youtube/v3/liveStreams") {
			QJsonArray items;
			for (const Flujo &f : flujos)
				items.append(QJsonObject{
					{u"id"_s, f.id},
					{u"cdn"_s, QJsonObject{{u"ingestionInfo"_s, QJsonObject{{u"streamName"_s, f.clave}}}}}});
			salida = cuerpo({{u"items"_s, items}});
		} else if (ruta == u"/youtube/v3/liveBroadcasts" && verbo == "GET") {
			const QString cual = campo("broadcastStatus"), id = campo("id");
			QJsonArray items;
			for (const Video &v : videos) {
				const bool viva = v.estado == u"live" || v.estado == u"liveStarting";
				const bool terminada = v.estado == u"complete" || v.estado == u"revoked";
				if (!id.isEmpty() ? v.id == id
					: cual == u"active"    ? viva
					: cual == u"completed" ? terminada
										   : !viva && !terminada)
					items.append(json(v));
			}
			salida = cuerpo({{u"items"_s, items}});
		} else if (ruta == u"/youtube/v3/liveBroadcasts/bind") {
			Video *v = video(campo("id"));
			if (!v) {
				estado = 404;
				salida = error(404, u"liveBroadcastNotFound"_s);
				return;
			}
			v->flujo = campo("streamId");
			escrituras.append(u"bind "_s + v->id);
			salida = cuerpo(json(*v));
		} else if (ruta == u"/youtube/v3/liveBroadcasts") {
			const QJsonObject o = QJsonDocument::fromJson(entrada).object();
			const QJsonObject s = o.value(u"snippet"_s).toObject();
			const QString titulo = s.value(u"title"_s).toString();
			const QDateTime inicio =
				QDateTime::fromString(s.value(u"scheduledStartTime"_s).toString(), Qt::ISODate);
			if (titulo.isEmpty() || !inicio.isValid()) {
				estado = 400;
				salida = error(400, u"invalidScheduledStartTime"_s);
				return;
			}
			Video *v = nullptr;
			if (verbo == "POST") {
				Video nuevo;
				nuevo.id = u"v%1"_s.arg(++ultimo_);
				nuevo.estado = u"created"_s;
				nuevo.privacidad = o.value(u"status"_s).toObject().value(u"privacyStatus"_s).toString();
				const QJsonObject d = o.value(u"contentDetails"_s).toObject();
				nuevo.autoInicio = d.value(u"enableAutoStart"_s).toBool();
				nuevo.autoFin = d.value(u"enableAutoStop"_s).toBool();
				videos.append(nuevo);
				v = &videos.last();
				escrituras.append(u"insert"_s);
			} else {
				v = video(o.value(u"id"_s).toString());
				if (!v) {
					estado = 404;
					salida = error(404, u"liveBroadcastNotFound"_s);
					return;
				}
				escrituras.append(u"PUT "_s + v->id);
			}
			v->titulo = titulo;
			v->inicio = inicio;
			if (s.contains(u"scheduledEndTime"_s))
				v->fin = QDateTime::fromString(s.value(u"scheduledEndTime"_s).toString(), Qt::ISODate);
			v->descripcion = s.value(u"description"_s).toString();
			v->categoria = s.value(u"categoryId"_s).toString();
			salida = cuerpo(json(*v));
		} else if (ruta == u"/upload/youtube/v3/thumbnails/set") {
			Video *v = video(campo("videoId"));
			if (!v) {
				estado = 404;
				salida = error(404, u"videoNotFound"_s);
			} else if (tamanoMaximo && entrada.size() > tamanoMaximo) {
				estado = 413;
				salida = error(413, u"uploadTooLarge"_s);
			} else {
				v->miniatura = entrada;
				v->tipo = tipo;
				escrituras.append(u"thumb "_s + v->id);
				salida = cuerpo({{u"items"_s, QJsonArray{QJsonObject{}}}});
			}
		} else {
			estado = 404;
			salida = error(404, u"notFound"_s);
		}
	}

	QTcpServer servidor_;
	int ultimo_ = 0;
};
