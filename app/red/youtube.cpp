#include "youtube.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimeZone>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace {

// El permiso más pequeño que deja cambiar una transmisión y su miniatura.
const QString alcance = u"https://www.googleapis.com/auth/youtube"_s;

QByteArray base64Url(const QByteArray &datos)
{
	return datos.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}

QByteArray azar(int bytes)
{
	QByteArray datos(bytes, Qt::Uninitialized);
	for (char &c : datos)
		c = char(QRandomGenerator::system()->generate() & 0xFF);
	return base64Url(datos);
}

// Como «application/x-www-form-urlencoded»: nada sin codificar.
QByteArray comoFormulario(const QUrlQuery &campos)
{
	QByteArray cuerpo;
	for (const auto &[nombre, valor] : campos.queryItems(QUrl::FullyDecoded)) {
		if (!cuerpo.isEmpty())
			cuerpo += '&';
		cuerpo += QUrl::toPercentEncoding(nombre) + '=' + QUrl::toPercentEncoding(valor);
	}
	return cuerpo;
}

RespuestaApi leer(QNetworkReply *r)
{
	RespuestaApi s;
	s.estado = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
	s.sinRed = s.estado == 0;
	s.json = QJsonDocument::fromJson(r->readAll()).object();
	const QJsonValue error = s.json.value(u"error"_s);
	// La API responde {"error": {"errors": [{"reason"}]}}; la entrada, {"error": "…"}.
	if (error.isString())
		s.razon = error.toString();
	else
		s.razon = error.toObject().value(u"errors"_s).toArray().first().toObject().value(u"reason"_s).toString();
	return s;
}

} // namespace

DireccionesYoutube DireccionesYoutube::google()
{
	return {u"https://accounts.google.com/o/oauth2/v2/auth"_s, u"https://oauth2.googleapis.com/token"_s,
			u"https://oauth2.googleapis.com/revoke"_s, u"https://youtube.googleapis.com/youtube/v3"_s,
			u"https://youtube.googleapis.com/upload/youtube/v3"_s};
}

DireccionesYoutube DireccionesYoutube::bajo(const QString &base)
{
	return {base + u"/o/oauth2/v2/auth"_s, base + u"/token"_s, base + u"/revoke"_s, base + u"/youtube/v3"_s,
			base + u"/upload/youtube/v3"_s};
}

std::optional<ClienteOAuth> ClienteOAuth::deJson(const QByteArray &archivo, QString *motivo)
{
	const QJsonObject todo = QJsonDocument::fromJson(archivo).object();
	const QJsonObject o = todo.value(u"installed"_s).toObject();
	ClienteOAuth c{o.value(u"client_id"_s).toString(), o.value(u"client_secret"_s).toString()};
	if (c.id.isEmpty() || c.secreto.isEmpty()) {
		*motivo = todo.contains(u"web"_s)
					  ? u"Ese cliente es de «Aplicación web». Crea uno de tipo «Aplicación de escritorio»."_s
					  : u"Ese archivo no es el de un cliente de «Aplicación de escritorio» de Google."_s;
		return std::nullopt;
	}
	return c;
}

bool RespuestaApi::pasajero() const
{
	return sinRed || estado >= 500 || estado == 429 || razon == u"rateLimitExceeded" ||
		   razon == u"userRequestsExceedRateLimit";
}

QString RespuestaApi::motivo() const
{
	if (sinPermiso)
		return u"El permiso de YouTube caducó o se quitó. Vuelve a conectar el canal."_s;
	if (sinRed)
		return u"No se pudo hablar con YouTube. Revisa la conexión a internet."_s;
	if (razon == u"quotaExceeded" || razon == u"dailyLimitExceeded")
		return u"Se gastó la cuota de hoy de la API de YouTube. Vuelve mañana o cámbialo a mano en YouTube."_s;
	if (razon == u"liveStreamingNotEnabled")
		return u"El canal no tiene habilitadas las transmisiones en vivo."_s;
	if (razon == u"uploadRateLimitExceeded")
		return u"YouTube no admite más miniaturas por ahora."_s;
	if (razon == u"insufficientPermissions" || razon == u"insufficientLivePermissions")
		return u"Falta permiso. Vuelve a conectar el canal y acepta todo lo que pide."_s;
	if (estado >= 500 || estado == 429)
		return u"YouTube está fallando ahora mismo. Se volverá a intentar."_s;
	return u"YouTube no lo aceptó (%1)."_s.arg(razon.isEmpty() ? QString::number(estado) : razon.left(60));
}

Youtube::Youtube(const DireccionesYoutube &direcciones, QObject *parent)
	: QObject(parent), direcciones_(direcciones), red_(new QNetworkAccessManager(this))
{
	// Nada de seguir a otra dirección con el permiso a cuestas.
	red_->setRedirectPolicy(QNetworkRequest::ManualRedirectPolicy);
}

void Youtube::olvidar()
{
	++vuelta_;
	acceso_.clear();
	accesoHasta_ = {};
}

void Youtube::api(const QByteArray &verbo, const QString &ruta, const QUrlQuery &parametros, const QByteArray &cuerpo,
				  const QByteArray &tipo, bool repetible, Listo listo)
{
	QUrl url(direcciones_.api + ruta);
	url.setQuery(parametros);
	enviar({verbo, cuerpo, tipo, url, repetible, false, 0, limiteMs, std::move(listo)});
}

void Youtube::subirMiniatura(const QString &video, const QByteArray &imagen, const QByteArray &tipo, Listo listo)
{
	QUrl url(direcciones_.subida + u"/thumbnails/set"_s);
	url.setQuery(QUrlQuery{{u"videoId"_s, video}, {u"uploadType"_s, u"media"_s}});
	enviar({"POST", imagen, tipo, url, true, false, 0, subidaMs, std::move(listo)});
}

void Youtube::enviar(Peticion p)
{
	const int vuelta = vuelta_;
	if (acceso_.isEmpty() || QDateTime::currentDateTimeUtc() >= accesoHasta_) {
		renovar([this, p = std::move(p)](const RespuestaApi &r) mutable {
			if (r.bien())
				enviar(std::move(p));
			else
				p.listo(r);
		});
		return;
	}
	QNetworkRequest pedido(p.url);
	pedido.setRawHeader("Authorization", "Bearer " + acceso_.toUtf8());
	if (!p.tipo.isEmpty())
		pedido.setHeader(QNetworkRequest::ContentTypeHeader, p.tipo);
	pedido.setTransferTimeout(p.limite);
	QNetworkReply *respuesta = red_->sendCustomRequest(pedido, p.verbo, p.cuerpo);
	connect(respuesta, &QNetworkReply::finished, this, [this, respuesta, vuelta, p = std::move(p)]() mutable {
		respuesta->deleteLater();
		if (vuelta != vuelta_)
			return;
		const RespuestaApi r = leer(respuesta);
		const QDateTime fecha = QLocale::c().toDateTime(QString::fromLatin1(respuesta->rawHeader("Date")),
														u"ddd, dd MMM yyyy HH:mm:ss 'GMT'"_s);
		if (fecha.isValid() && alFecha)
			alFecha(QDateTime(fecha.date(), fecha.time(), QTimeZone::UTC));
		if (r.estado == 401) {
			// Una vez con un acceso nuevo; si tampoco, el permiso ya no vale.
			acceso_.clear();
			if (!p.renovada) {
				p.renovada = true;
				enviar(std::move(p));
				return;
			}
			RespuestaApi sin = r;
			sin.sinPermiso = true;
			if (alCaducar)
				alCaducar();
			p.listo(sin);
			return;
		}
		if (r.pasajero() && p.repetible && p.intento < esperas.size()) {
			const int ms = esperas.at(p.intento++);
			QTimer::singleShot(ms, this, [this, vuelta, p = std::move(p)]() mutable {
				if (vuelta == vuelta_)
					enviar(std::move(p));
			});
			return;
		}
		p.listo(r);
	});
}

void Youtube::formulario(const QString &url, const QUrlQuery &campos, Listo listo)
{
	QNetworkRequest pedido{QUrl(url)};
	pedido.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
	pedido.setTransferTimeout(limiteMs);
	QNetworkReply *respuesta = red_->post(pedido, comoFormulario(campos));
	connect(respuesta, &QNetworkReply::finished, this, [this, respuesta, vuelta = vuelta_, listo = std::move(listo)] {
		respuesta->deleteLater();
		if (vuelta == vuelta_)
			listo(leer(respuesta));
	});
}

void Youtube::renovar(std::function<void(const RespuestaApi &)> listo)
{
	if (permiso.isEmpty() || cliente.id.isEmpty()) {
		RespuestaApi r;
		r.sinPermiso = true;
		listo(r);
		return;
	}
	formulario(direcciones_.token,
			   QUrlQuery{{u"client_id"_s, cliente.id},
						 {u"client_secret"_s, cliente.secreto},
						 {u"grant_type"_s, u"refresh_token"_s},
						 {u"refresh_token"_s, permiso}},
			   [this, listo = std::move(listo)](RespuestaApi r) {
				   const QString acceso = r.json.value(u"access_token"_s).toString();
				   if (r.bien() && !acceso.isEmpty()) {
					   acceso_ = acceso;
					   accesoHasta_ = QDateTime::currentDateTimeUtc().addSecs(
						   std::max(60, r.json.value(u"expires_in"_s).toInt(3600) - 60));
				   } else if (r.razon == u"invalid_grant" || r.razon == u"invalid_client" ||
							  r.razon == u"deleted_client") {
					   r.sinPermiso = true;
					   if (alCaducar)
						   alCaducar();
				   } else if (r.bien()) {
					   r.estado = 502;
				   }
				   listo(r);
			   });
}

void Youtube::entrar(const std::function<bool(const QUrl &)> &abrir, int limite,
					 std::function<void(const QString &)> listo)
{
	cancelarEntrada();
	entrada_ = std::move(listo);
	servidor_ = new QTcpServer(this);
	// Solo este PC. Si el puerto pedido está ocupado, cualquiera libre.
	if (!servidor_->listen(QHostAddress::LocalHost, puertoPedido) && !servidor_->listen(QHostAddress::LocalHost, 0)) {
		terminarEntrada(u"No se pudo preparar la vuelta desde el navegador."_s);
		return;
	}
	connect(servidor_, &QTcpServer::newConnection, this, [this] {
		while (servidor_) {
			QTcpSocket *c = servidor_->nextPendingConnection();
			if (!c)
				break;
			atender(c);
		}
	});
	plazo_ = new QTimer(this);
	plazo_->setSingleShot(true);
	connect(plazo_, &QTimer::timeout, this,
			[this] { terminarEntrada(u"Pasó el tiempo sin que se terminara en el navegador."_s); });
	plazo_->start(limite);

	estadoOAuth_ = azar(32);
	verificador_ = azar(48);
	vueltaUri_ = u"http://127.0.0.1:%1"_s.arg(servidor_->serverPort());
	QUrl url(direcciones_.autorizar);
	url.setQuery(QString::fromLatin1(comoFormulario(QUrlQuery{
		{u"client_id"_s, cliente.id},
		{u"redirect_uri"_s, vueltaUri_},
		{u"response_type"_s, u"code"_s},
		{u"scope"_s, alcance},
		{u"code_challenge"_s,
		 QString::fromLatin1(base64Url(QCryptographicHash::hash(verificador_, QCryptographicHash::Sha256)))},
		{u"code_challenge_method"_s, u"S256"_s},
		{u"state"_s, QString::fromLatin1(estadoOAuth_)},
		// Que se vea qué cuenta y qué canal se eligen.
		{u"prompt"_s, u"select_account consent"_s}})),
				 QUrl::StrictMode);
	if (!abrir(url))
		terminarEntrada(u"No se pudo abrir el navegador de este PC."_s);
}

void Youtube::atender(QTcpSocket *c)
{
	auto *datos = new QByteArray;
	connect(c, &QObject::destroyed, [datos] { delete datos; });
	connect(c, &QTcpSocket::disconnected, c, &QObject::deleteLater);
	QTimer::singleShot(10000, c, [c] { c->abort(); });
	const auto leerPedido = [this, c, datos] {
		datos->append(c->readAll());
		const bool entero = datos->contains("\r\n\r\n");
		if (!entero && datos->size() < 8192)
			return;
		const QList<QByteArray> linea = datos->left(datos->indexOf("\r\n")).split(' ');
		const auto contestar = [c](const char *estado, const QString &texto) {
			const QByteArray cuerpo =
				(u"<!doctype html><meta charset=\"utf-8\"><title>Transmisión</title>"
				 u"<body style=\"font-family:sans-serif;padding:3em\"><h2>"_s +
				 texto + u"</h2></body>"_s)
					.toUtf8();
			c->write("HTTP/1.1 " + QByteArray(estado) +
					 "\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\n"
					 "Connection: close\r\nContent-Length: " +
					 QByteArray::number(cuerpo.size()) + "\r\n\r\n" + cuerpo);
			c->disconnectFromHost();
		};
		QObject::disconnect(c, &QTcpSocket::readyRead, this, nullptr);
		const QUrl url = entero && linea.size() == 3 && linea.at(0) == "GET"
							 ? QUrl::fromEncoded("http://127.0.0.1" + linea.at(1), QUrl::StrictMode)
							 : QUrl();
		const QUrlQuery q(url);
		if (!servidor_ || url.path() != u"/" || (!q.hasQueryItem(u"code"_s) && !q.hasQueryItem(u"error"_s))) {
			contestar("404 Not Found", u"Aquí no hay nada."_s);
			return;
		}
		// Sin el «state» de esta vez no es la vuelta que se espera: se sigue esperando.
		if (q.queryItemValue(u"state"_s, QUrl::FullyDecoded).toLatin1() != estadoOAuth_) {
			contestar("400 Bad Request", u"Esta respuesta no es de esta conexión."_s);
			return;
		}
		if (q.hasQueryItem(u"error"_s)) {
			contestar("200 OK", u"No se dio el permiso. Puedes cerrar esta pestaña."_s);
			terminarEntrada(u"No se dio el permiso en el navegador."_s);
			return;
		}
		contestar("200 OK", u"Listo. Ya puedes cerrar esta pestaña y volver al programa."_s);
		canjear(q.queryItemValue(u"code"_s, QUrl::FullyDecoded));
	};
	connect(c, &QTcpSocket::readyRead, this, leerPedido);
}

void Youtube::canjear(const QString &codigo)
{
	// De un solo uso: ya no se escucha más.
	if (servidor_)
		servidor_->close();
	if (plazo_)
		plazo_->stop();
	formulario(direcciones_.token,
			   QUrlQuery{{u"client_id"_s, cliente.id},
						 {u"client_secret"_s, cliente.secreto},
						 {u"code"_s, codigo},
						 {u"code_verifier"_s, QString::fromLatin1(verificador_)},
						 {u"grant_type"_s, u"authorization_code"_s},
						 {u"redirect_uri"_s, vueltaUri_}},
			   [this](const RespuestaApi &r) {
				   const QString renovacion = r.json.value(u"refresh_token"_s).toString();
				   const QStringList dados = r.json.value(u"scope"_s).toString().split(u' ');
				   if (!r.bien() || renovacion.isEmpty()) {
					   terminarEntrada(r.sinRed ? r.motivo()
												: u"Google no dio el permiso (%1). Revisa el archivo del cliente."_s
													  .arg(r.razon.left(60)));
					   return;
				   }
				   if (!dados.contains(alcance)) {
					   terminarEntrada(u"No se marcó el permiso de YouTube. Vuelve a conectar y márcalo."_s);
					   return;
				   }
				   permiso = renovacion;
				   acceso_ = r.json.value(u"access_token"_s).toString();
				   accesoHasta_ = QDateTime::currentDateTimeUtc().addSecs(
					   std::max(60, r.json.value(u"expires_in"_s).toInt(3600) - 60));
				   terminarEntrada({});
			   });
}

void Youtube::terminarEntrada(const QString &motivo)
{
	const auto listo = std::exchange(entrada_, nullptr);
	if (servidor_) {
		servidor_->close();
		servidor_->deleteLater();
		servidor_ = nullptr;
	}
	if (plazo_) {
		plazo_->stop();
		plazo_->deleteLater();
		plazo_ = nullptr;
	}
	estadoOAuth_.clear();
	verificador_.clear();
	if (listo)
		listo(motivo);
}

void Youtube::cancelarEntrada()
{
	if (servidor_) {
		olvidar();
		terminarEntrada(u"Se canceló."_s);
	}
}

void Youtube::revocar(std::function<void(bool)> listo)
{
	// En el cuerpo y no en la dirección, para que no quede en ningún registro.
	formulario(direcciones_.revocar, QUrlQuery{{u"token"_s, permiso}},
			   [listo = std::move(listo)](const RespuestaApi &r) {
				   // «invalid_token»: ya estaba anulado.
				   listo(r.bien() || r.razon == u"invalid_token");
			   });
}
