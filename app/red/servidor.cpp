#include "servidor.h"

#include "direcciones.h"
#include "imagen.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QStorageInfo>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>

#include <atomic>

using namespace Qt::StringLiterals;

namespace {

constexpr int cabeceraMaxima = 8 * 1024;
constexpr int jsonMaximo = 16 * 1024;
// Lo que se lee y se tira antes de contestar a un envío rechazado, para que el teléfono
// llegue a ver el motivo.
constexpr qint64 descarteMaximo = 40'000'000;
constexpr int respuestasRecordadas = 300;

qint64 ahora()
{
	static const QElapsedTimer reloj = [] {
		QElapsedTimer t;
		t.start();
		return t;
	}();
	return reloj.elapsed();
}

QByteArray razon(int estado)
{
	switch (estado) {
	case 200: return "OK";
	case 400: return "Bad Request";
	case 401: return "Unauthorized";
	case 403: return "Forbidden";
	case 404: return "Not Found";
	case 405: return "Method Not Allowed";
	case 408: return "Request Timeout";
	case 411: return "Length Required";
	case 413: return "Content Too Large";
	case 415: return "Unsupported Media Type";
	case 421: return "Misdirected Request";
	case 429: return "Too Many Requests";
	case 431: return "Request Header Fields Too Large";
	case 501: return "Not Implemented";
	case 503: return "Service Unavailable";
	case 507: return "Insufficient Storage";
	default: return "Error";
	}
}

struct Peticion {
	QByteArray metodo;
	QByteArray ruta;
	QUrlQuery consulta;
	QHash<QByteArray, QByteArray> cabeceras; // Los nombres en minúsculas.
	qint64 largo = 0;
};

// Devuelve 200 si la cabecera vale; si no, con qué estado rechazarla.
int leerCabecera(const QByteArray &texto, Peticion &p)
{
	const QList<QByteArray> lineas = texto.split('\n');
	const QList<QByteArray> primera = lineas.value(0).trimmed().split(' ');
	if (primera.size() != 3 || !primera[2].startsWith("HTTP/1."))
		return 400;
	p.metodo = primera[0];
	const QByteArray destino = primera[1];
	if (!destino.startsWith('/'))
		return 400;
	const int interrogacion = int(destino.indexOf('?'));
	p.ruta = interrogacion < 0 ? destino : destino.left(interrogacion);
	if (interrogacion >= 0)
		p.consulta = QUrlQuery(QString::fromUtf8(destino.mid(interrogacion + 1)));
	for (int i = 1; i < lineas.size(); ++i) {
		const QByteArray linea = lineas[i].trimmed();
		if (linea.isEmpty())
			continue;
		const int dos = int(linea.indexOf(':'));
		if (dos <= 0)
			return 400;
		const QByteArray nombre = linea.left(dos).toLower();
		// Dos largos o dos destinos distintos son un truco.
		if (p.cabeceras.contains(nombre) &&
			(nombre == "content-length" || nombre == "host" || nombre == "origin" || nombre == "cookie"))
			return 400;
		p.cabeceras.insert(nombre, linea.mid(dos + 1).trimmed());
	}
	if (p.cabeceras.contains("transfer-encoding"))
		return 501;
	if (p.cabeceras.contains("content-length")) {
		const QByteArray largo = p.cabeceras.value("content-length");
		bool bien = false;
		p.largo = largo.toLongLong(&bien);
		if (!bien || p.largo < 0 || largo.startsWith('+') || largo.startsWith('-'))
			return 400;
	} else if (p.metodo == "POST") {
		return 411;
	}
	return 200;
}

QByteArray fichaDe(const Peticion &p)
{
	static const QRegularExpression galleta(u"(?:^|;\\s*)sesion=([0-9a-f]{64})(?:;|$)"_s);
	return galleta.match(QString::fromLatin1(p.cabeceras.value("cookie"))).captured(1).toLatin1();
}

QByteArray json(const QJsonObject &o)
{
	return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

QByteArray aviso(bool bien, const QString &mensaje)
{
	return json({{u"bien"_s, bien}, {u"mensaje"_s, mensaje}});
}

} // namespace

class Oyente;

namespace {

struct Conexion {
	QTcpSocket *enchufe = nullptr;
	QTimer *silencio = nullptr;
	QTimer *total = nullptr;
	QString ip;
	enum class Fase { Cabecera, Cuerpo, Descarte, Espera, Respondida } fase = Fase::Cabecera;
	QByteArray recibido;
	Peticion peticion;
	qint64 falta = 0;
	// De un envío de archivo.
	std::unique_ptr<QFile> archivo;
	bool subida = false;
	QString quien;
	QByteArray ficha;
	QString clave; // Para no hacer dos veces lo mismo.
	bool encargada = false; // Ya está en manos de la ventana: no se puede dar por no hecha.
	QString yaHecha;        // Un reintento de un envío: se contesta lo del primero.
	// La respuesta que se da al terminar de descartar.
	int estado = 200;
	QString motivo;
};

} // namespace

class Oyente : public QObject {
public:
	Oyente(MandosRemotos &mandos, QObject *ventana, const QString &carpeta, const Limites &limites)
		: mandos_(mandos), ventana_(ventana), carpeta_(carpeta), limites_(limites)
	{
		QFile pagina(u":/web/index.html"_s), estilo(u":/web/estilo.css"_s), programa(u":/web/pagina.js"_s),
			icono(u":/web/centralive.png"_s);
		if (icono.open(QIODevice::ReadOnly))
			fijos_.insert("/centralive.png", {"image/png", icono.readAll()});
		if (pagina.open(QIODevice::ReadOnly) && estilo.open(QIODevice::ReadOnly) && programa.open(QIODevice::ReadOnly)) {
			fijos_.insert("/", {"text/html; charset=utf-8", pagina.readAll()});
			fijos_.insert("/estilo.css", {"text/css; charset=utf-8", estilo.readAll()});
			fijos_.insert("/pagina.js", {"text/javascript; charset=utf-8", programa.readAll()});
		}
	}

	QString encender(const QHostAddress &direccion, quint16 puerto, const QString &ayudante, const QString &operador,
					 const QStringList &bloqueados)
	{
		accesos_.ponerClaves(ayudante, operador);
		for (const QString &ip : bloqueados)
			accesos_.bloquear(ip);
		servidor_ = new QTcpServer(this);
		servidor_->setMaxPendingConnections(limites_.conexiones);
		if (!servidor_->listen(direccion, puerto)) {
			const QAbstractSocket::SocketError error = servidor_->serverError();
			const QString detalle = servidor_->errorString();
			delete servidor_;
			servidor_ = nullptr;
			if (error == QAbstractSocket::AddressInUseError)
				return u"El puerto %1 ya lo está usando otro programa. Elige otro número de puerto."_s.arg(puerto);
			if (error == QAbstractSocket::SocketAccessError)
				return u"Windows no deja usar el puerto %1. Elige otro número, o revisa el cortafuegos."_s.arg(puerto);
			if (error == QAbstractSocket::SocketAddressNotAvailableError)
				return u"Esa dirección de red ya no está. ¿Se desconectó el Wi-Fi o el cable?"_s;
			return u"No se pudo encender: %1"_s.arg(detalle);
		}
		host_ = direccion.toString().toLatin1() + ':' + QByteArray::number(servidor_->serverPort());
		origen_ = "http://" + host_;
		connect(servidor_, &QTcpServer::newConnection, this, [this] {
			while (QTcpSocket *s = servidor_->nextPendingConnection())
				atender(s);
		});
		return {};
	}

	quint16 puerto() const { return servidor_ ? servidor_->serverPort() : 0; }

	void apagar()
	{
		for (const quint64 id : conexiones_.keys())
			soltar(id);
		delete servidor_;
		servidor_ = nullptr;
	}

	Accesos &accesos() { return accesos_; }
	int visitas() const { return visitas_; }

private:
	void atender(QTcpSocket *s)
	{
		s->setParent(this);
		const QString ip = QHostAddress(s->peerAddress().toIPv4Address()).toString();
		int suyas = 0;
		for (const auto &c : std::as_const(conexiones_))
			suyas += c->ip == ip;
		++visitas_;
		if (conexiones_.size() >= limites_.conexiones || suyas >= limites_.porEquipo || accesos_.bloqueado(ip)) {
			s->abort();
			s->deleteLater();
			return;
		}
		const quint64 id = ++siguiente_;
		auto c = std::make_shared<Conexion>();
		c->enchufe = s;
		c->ip = ip;
		s->setReadBufferSize(256 * 1024);
		c->silencio = new QTimer(s);
		c->silencio->setSingleShot(true);
		c->total = new QTimer(s);
		c->total->setSingleShot(true);
		connect(c->silencio, &QTimer::timeout, this, [this, id] { soltar(id); });
		connect(c->total, &QTimer::timeout, this, [this, id] { soltar(id); });
		connect(s, &QTcpSocket::readyRead, this, [this, id] { leer(id); });
		connect(s, &QTcpSocket::disconnected, this, [this, id] { soltar(id); });
		conexiones_.insert(id, c);
		// La cabecera tiene un plazo fijo: mandarla a gotas no lo alarga.
		c->silencio->start(limites_.cabeceraMs);
		c->total->start(limites_.envioMs);
		leer(id);
	}

	void soltar(quint64 id)
	{
		const std::shared_ptr<Conexion> c = conexiones_.take(id);
		if (!c)
			return;
		if (c->archivo) {
			// Un envío cortado no deja nada.
			c->archivo->close();
			c->archivo->remove();
			c->archivo.reset();
		}
		if (c->subida)
			--subiendo_;
		c->subida = false;
		// Si la ventana ya tiene la orden, el reintento no puede volver a pedirla.
		if (!c->encargada && c->fase != Conexion::Fase::Respondida && !c->clave.isEmpty())
			olvidar(c->clave);
		c->enchufe->disconnect(this);
		c->silencio->stop();
		c->total->stop();
		if (c->enchufe->state() != QAbstractSocket::UnconnectedState)
			c->enchufe->abort();
		c->enchufe->deleteLater();
	}

	void responder(quint64 id, int estado, const QByteArray &tipo, const QByteArray &cuerpo,
				   const QByteArray &otras = {})
	{
		const std::shared_ptr<Conexion> c = conexiones_.value(id);
		if (!c || c->fase == Conexion::Fase::Respondida)
			return;
		c->fase = Conexion::Fase::Respondida;
		QByteArray r = "HTTP/1.1 " + QByteArray::number(estado) + ' ' + razon(estado) + "\r\nContent-Type: " + tipo +
					   "\r\nContent-Length: " + QByteArray::number(cuerpo.size()) +
					   "\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
					   "X-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\n"
					   "Content-Security-Policy: default-src 'none'; script-src 'self'; style-src 'self'; "
					   "img-src 'self' data:; connect-src 'self'; base-uri 'none'; form-action 'none'; "
					   "frame-ancestors 'none'\r\n" +
					   otras + "\r\n" + cuerpo;
		c->enchufe->write(r);
		c->silencio->start(limites_.silencioMs);
		c->enchufe->disconnectFromHost();
	}

	void responderJson(quint64 id, int estado, const QByteArray &cuerpo, const QByteArray &otras = {})
	{
		responder(id, estado, "application/json; charset=utf-8", cuerpo, otras);
	}

	void negar(quint64 id, int estado, const QString &motivo) { responderJson(id, estado, aviso(false, motivo)); }

	// Antes de decir que no, se lee y se tira lo que venga (hasta un tope): si no, el
	// teléfono solo vería que se cortó.
	void rechazar(quint64 id, int estado, const QString &motivo)
	{
		const std::shared_ptr<Conexion> c = conexiones_.value(id);
		// Rechazado no es hecho: se puede volver a intentar.
		if (!c->clave.isEmpty())
			olvidar(c->clave);
		c->clave.clear();
		c->estado = estado;
		c->motivo = motivo;
		c->falta = c->peticion.largo;
		const qint64 tope = c->yaHecha.isEmpty() ? descarteMaximo : limites_.video;
		if (c->falta > 0 && c->falta <= tope) {
			c->fase = Conexion::Fase::Descarte;
			c->silencio->start(limites_.silencioMs);
		} else {
			finDelDescarte(id);
		}
	}

	void finDelDescarte(quint64 id)
	{
		const std::shared_ptr<Conexion> c = conexiones_.value(id);
		if (c->yaHecha.isEmpty())
			negar(id, c->estado, c->motivo);
		else if (hechas_.contains(c->yaHecha))
			responderJson(id, 200, anterior(c->yaHecha));
		else
			negar(id, 503, u"El primer envío no llegó entero. Vuelve a intentarlo."_s);
	}

	// Lo que se contesta a quien repite algo: el resultado o, si aún no está, que espere.
	QByteArray anterior(const QString &clave) const
	{
		const QByteArray hecha = hechas_.value(clave);
		return hecha.isEmpty() ? json({{u"bien"_s, false}, {u"pendiente"_s, true},
									   {u"mensaje"_s, u"Ya se está haciendo."_s}})
							   : hecha;
	}

	void olvidar(const QString &clave)
	{
		hechas_.remove(clave);
		orden_.removeOne(clave);
	}

	void leer(quint64 id)
	{
		const std::shared_ptr<Conexion> c = conexiones_.value(id);
		if (!c)
			return;
		if (c->fase == Conexion::Fase::Cabecera) {
			c->recibido += c->enchufe->read(cabeceraMaxima + 4 - c->recibido.size());
			const int fin = int(c->recibido.indexOf("\r\n\r\n"));
			if (fin < 0) {
				if (c->recibido.size() > cabeceraMaxima)
					negar(id, 431, u"La petición es demasiado larga."_s);
				return;
			}
			const QByteArray cabecera = c->recibido.left(fin);
			c->recibido.remove(0, fin + 4);
			const int estado = leerCabecera(cabecera, c->peticion);
			if (estado != 200) {
				negar(id, estado, u"Petición no válida."_s);
				return;
			}
			entender(id);
			if (!conexiones_.contains(id) || (c->fase != Conexion::Fase::Cuerpo && c->fase != Conexion::Fase::Descarte))
				return;
		}
		while (c->fase == Conexion::Fase::Cuerpo || c->fase == Conexion::Fase::Descarte) {
			QByteArray trozo;
			// Lo de un archivo, o lo que se va a tirar, no se junta en memoria.
			if (c->fase == Conexion::Fase::Descarte || c->peticion.ruta == "/api/subir") {
				trozo = c->recibido.isEmpty() ? c->enchufe->read(64 * 1024) : std::exchange(c->recibido, {});
			} else {
				c->recibido += c->enchufe->read(c->falta - c->recibido.size());
				if (c->recibido.size() < c->falta)
					return;
				orden(id);
				return;
			}
			if (trozo.isEmpty() && c->falta > 0)
				return;
			if (trozo.size() > c->falta)
				trozo.truncate(c->falta);
			c->falta -= trozo.size();
			c->silencio->start(limites_.silencioMs);
			if (c->fase == Conexion::Fase::Cuerpo && c->archivo && c->archivo->write(trozo) != trozo.size()) {
				c->archivo->close();
				c->archivo->remove();
				c->archivo.reset();
				c->fase = Conexion::Fase::Descarte;
				olvidar(c->clave);
				c->clave.clear();
				c->estado = 507;
				c->motivo = u"No se pudo guardar en el PC. ¿Queda espacio en el disco?"_s;
			}
			if (c->falta <= 0) {
				if (c->fase == Conexion::Fase::Descarte)
					finDelDescarte(id);
				else
					terminarEnvio(id);
				return;
			}
		}
		// Nada más que leer de quien ya se contestó.
		if (c->fase != Conexion::Fase::Cabecera)
			c->enchufe->readAll();
	}

	// Lee la cabecera y decide: contestar ya o seguir con el cuerpo.
	void entender(quint64 id)
	{
		const std::shared_ptr<Conexion> c = conexiones_.value(id);
		const Peticion &p = c->peticion;
		// Solo si se pidió por nuestra dirección: un nombre de fuera que apunte aquí no vale.
		if (p.cabeceras.value("host") != host_) {
			negar(id, 421, u"Dirección no admitida."_s);
			return;
		}
		if (p.metodo != "GET" && p.metodo != "POST") {
			negar(id, 405, u"Petición no admitida."_s);
			return;
		}
		if (p.metodo == "GET") {
			if (const auto fijo = fijos_.constFind(p.ruta); fijo != fijos_.constEnd()) {
				responder(id, 200, fijo->first, fijo->second);
				return;
			}
		} else if (p.cabeceras.value("origin") != origen_) {
			negar(id, 403, u"Petición desde otra página: no se admite."_s);
			return;
		}
		if (p.metodo == "POST" && p.ruta == "/api/entrar") {
			if (p.largo > jsonMaximo) {
				rechazar(id, 413, u"Demasiado largo."_s);
				return;
			}
			seguir(id);
			return;
		}
		if (!p.ruta.startsWith("/api/")) {
			negar(id, 404, u"No existe."_s);
			return;
		}
		c->ficha = fichaDe(p);
		const Conectado *quien = accesos_.sesion(c->ficha, c->ip, ahora());
		if (!quien) {
			negar(id, 401, u"Entra con la clave."_s);
			return;
		}
		c->quien = quien->nombre;
		const Acceso nivel = quien->nivel;
		if (p.metodo == "GET") {
			consultar(id, nivel);
			return;
		}
		if (p.ruta == "/api/salir") {
			accesos_.salir(c->ficha);
			avisarConectados();
			responderJson(id, 200, aviso(true, {}),
						  "Set-Cookie: sesion=; Path=/; Max-Age=0; HttpOnly; SameSite=Strict\r\n");
			return;
		}
		if (p.ruta == "/api/subir") {
			empezarEnvio(id);
			return;
		}
		if (p.ruta != "/api/orden" && p.ruta != "/api/enlace") {
			negar(id, 404, u"No existe."_s);
			return;
		}
		if (p.largo > jsonMaximo) {
			rechazar(id, 413, u"Demasiado largo."_s);
			return;
		}
		seguir(id);
	}

	void seguir(quint64 id)
	{
		const std::shared_ptr<Conexion> c = conexiones_.value(id);
		c->fase = Conexion::Fase::Cuerpo;
		c->falta = c->peticion.largo;
		c->silencio->start(limites_.silencioMs);
		if (c->falta == 0)
			orden(id);
	}

	// Si esa misma orden ya se pidió, se contesta lo de entonces y no se repite.
	bool repetida(quint64 id, const QString &identificador)
	{
		const std::shared_ptr<Conexion> c = conexiones_.value(id);
		if (identificador.isEmpty() || identificador.size() > 64) {
			negar(id, 400, u"Petición incompleta."_s);
			return true;
		}
		const QString clave = QString::fromLatin1(c->ficha) + u'|' + identificador;
		if (hechas_.contains(clave)) {
			responderJson(id, 200, anterior(clave));
			return true;
		}
		c->clave = clave;
		hechas_.insert(clave, {});
		orden_.append(clave);
		while (orden_.size() > respuestasRecordadas)
			hechas_.remove(orden_.takeFirst());
		return false;
	}

	void recordar(const QString &clave, const QByteArray &respuesta)
	{
		if (hechas_.contains(clave))
			hechas_[clave] = respuesta;
	}

	// Encarga algo al hilo de la ventana; la respuesta vuelve a este hilo.
	void encargar(quint64 id, const std::function<std::pair<QByteArray, QByteArray>()> &hacer,
				  const QString &clave = {})
	{
		if (const auto c = conexiones_.value(id)) {
			c->fase = Conexion::Fase::Espera;
			c->encargada = true;
			// Si el programa está ocupado con una pregunta, la orden puede tardar.
			c->silencio->start(limites_.silencioMs);
		}
		QMetaObject::invokeMethod(ventana_, [this, id, hacer, clave] {
			const auto [tipo, cuerpo] = hacer();
			QMetaObject::invokeMethod(this, [this, id, clave, tipo, cuerpo] {
				if (!clave.isEmpty())
					recordar(clave, cuerpo);
				if (cuerpo.isEmpty())
					negar(id, 404, u"No existe."_s);
				else
					responder(id, 200, tipo, cuerpo);
			});
		});
	}

	void consultar(quint64 id, Acceso nivel)
	{
		const std::shared_ptr<Conexion> c = conexiones_.value(id);
		const Peticion &p = c->peticion;
		if (p.ruta == "/api/estado") {
			MandosRemotos *m = &mandos_;
			const QString nombre = c->quien;
			encargar(id, [m, nivel, nombre] {
				QJsonObject o = m->estado(nivel);
				o[u"nivel"_s] = nombreDeNivel(nivel);
				o[u"nombre"_s] = nombre;
				return std::pair{QByteArray("application/json; charset=utf-8"), json(o)};
			});
			return;
		}
		const QString consulta = QString::fromLatin1(p.ruta.mid(5));
		const Acceso minimo = nivelDeConsulta(consulta);
		if (minimo == Acceso::Ninguno) {
			negar(id, 404, u"No existe."_s);
			return;
		}
		if (nivel < minimo) {
			negar(id, 403, u"Con la clave de Ayudante no se puede."_s);
			return;
		}
		MandosRemotos *m = &mandos_;
		if (consulta == u"miniatura"_s) {
			const QUuid entrada = QUuid::fromString(p.consulta.queryItemValue(u"id"_s, QUrl::FullyDecoded));
			encargar(id, [m, entrada] { return std::pair{QByteArray("image/jpeg"), m->miniatura(entrada)}; });
			return;
		}
		const QString texto = p.consulta.queryItemValue(u"q"_s, QUrl::FullyDecoded).left(100);
		encargar(id, [m, consulta, texto] {
			return std::pair{QByteArray("application/json; charset=utf-8"), json(m->consultar(consulta, texto))};
		});
	}

	// El cuerpo JSON completo de «entrar», «orden» o «enlace».
	void orden(quint64 id)
	{
		const std::shared_ptr<Conexion> c = conexiones_.value(id);
		c->silencio->stop();
		const QByteArray ruta = c->peticion.ruta;
		// Solo JSON: un formulario de otra página no puede mandar esto.
		if (!c->peticion.cabeceras.value("content-type").startsWith("application/json")) {
			negar(id, 415, u"Petición no válida."_s);
			return;
		}
		const QJsonDocument documento = QJsonDocument::fromJson(c->recibido);
		if (!documento.isObject()) {
			negar(id, 400, u"Petición no válida."_s);
			return;
		}
		const QJsonObject o = documento.object();
		if (ruta == "/api/entrar") {
			const Accesos::Resultado r = accesos_.entrar(c->ip, o[u"clave"_s].toString(), o[u"nombre"_s].toString(),
														 ahora());
			if (r.ficha.isEmpty()) {
				negar(id, r.estado, r.motivo);
				return;
			}
			avisarConectados();
			responderJson(id, 200, aviso(true, nombreDeNivel(r.nivel)),
						  "Set-Cookie: sesion=" + r.ficha.toLatin1() +
							  "; Path=/; HttpOnly; SameSite=Strict\r\n");
			return;
		}
		// La sesión puede haberse cerrado mientras llegaba el cuerpo.
		const Conectado *quien = accesos_.sesion(c->ficha, c->ip, ahora());
		if (!quien) {
			negar(id, 401, u"Entra con la clave."_s);
			return;
		}
		MandosRemotos *m = &mandos_;
		if (ruta == "/api/enlace") {
			const QString enlace = o[u"url"_s].toString().trimmed();
			if (const QString motivo = motivoDeEnlace(enlace); !motivo.isEmpty()) {
				negar(id, 400, motivo);
				return;
			}
			if (repetida(id, o[u"id"_s].toString()))
				return;
			Recibido r;
			r.tipo = Recibido::Tipo::Enlace;
			r.enlace = enlace;
			r.titulo = QUrl(enlace).host();
			r.quien = c->quien;
			encargar(id, [m, r] {
				const Resultado hecho = m->recibir(r);
				return std::pair{QByteArray("application/json; charset=utf-8"), aviso(hecho.bien, hecho.mensaje)};
			}, c->clave);
			return;
		}
		const QString nombre = o[u"orden"_s].toString();
		const Acceso minimo = nivelDeOrden(nombre);
		if (minimo == Acceso::Ninguno) {
			negar(id, 400, u"Orden desconocida."_s);
			return;
		}
		if (quien->nivel < minimo) {
			negar(id, 403, u"Con la clave de Ayudante no se puede."_s);
			return;
		}
		if (repetida(id, o[u"id"_s].toString()))
			return;
		const QJsonObject datos = o[u"datos"_s].toObject();
		const QString persona = c->quien;
		const qint64 pedida = ahora();
		const int tope = limites_.ordenMs;
		encargar(id, [m, nombre, datos, persona, pedida, tope] {
			// Nada sale al aire tarde y por sorpresa. Parar (la cámara o una automatización)
			// sí vale siempre.
			const bool parar = nombre == u"camara.detener"_s || nombre == u"automatizacion.detener"_s;
			const Resultado hecho =
				!parar && ahora() - pedida > tope
					? Resultado{false, u"El PC estaba ocupado y pasó demasiado tiempo: no se hizo. "
										u"Vuelve a tocarlo si todavía hace falta."_s}
					: m->ordenar(nombre, datos, persona);
			return std::pair{QByteArray("application/json; charset=utf-8"), aviso(hecho.bien, hecho.mensaje)};
		}, c->clave);
	}

	void empezarEnvio(quint64 id)
	{
		const std::shared_ptr<Conexion> c = conexiones_.value(id);
		const Peticion &p = c->peticion;
		const QString tipo = p.consulta.queryItemValue(u"tipo"_s);
		const bool video = tipo == u"video"_s;
		const qint64 maximo = video ? limites_.video : limites_.foto;
		// Un reintento de algo que ya está hecho o haciéndose: se lee, se tira y se contesta.
		const QString previa = QString::fromLatin1(c->ficha) + u'|' + QString::fromLatin1(p.cabeceras.value("x-id"));
		if (hechas_.contains(previa)) {
			c->yaHecha = previa;
			rechazar(id, 200, {});
			return;
		}
		if (tipo != u"foto"_s && !video) {
			rechazar(id, 400, u"Petición no válida."_s);
			return;
		}
		if (p.largo <= 0 || p.largo > maximo) {
			rechazar(id, 413, video ? u"El video pesa demasiado (como mucho %1 MB)."_s.arg(maximo / 1'000'000)
								: u"La foto pesa demasiado (como mucho %1 MB)."_s.arg(maximo / 1'000'000));
			return;
		}
		if (subiendo_ >= limites_.envios) {
			rechazar(id, 503, u"El PC está recibiendo otros archivos. Vuelve a intentarlo en un momento."_s);
			return;
		}
		QDir().mkpath(carpeta_);
		const qint64 libre = QStorageInfo(carpeta_).bytesAvailable();
		if (libre >= 0 && libre - p.largo < limites_.discoLibre) {
			rechazar(id, 507, u"No queda espacio suficiente en el disco del PC."_s);
			return;
		}
		if (repetida(id, QString::fromLatin1(p.cabeceras.value("x-id"))))
			return;
		c->peticion.consulta = QUrlQuery({{u"tipo"_s, tipo}});
		// El nombre del archivo lo pone el programa: el que venga solo se muestra.
		c->archivo = std::make_unique<QFile>(carpeta_ + u'/' + QUuid::createUuid().toString(QUuid::Id128) +
											 u".llegando"_s);
		if (!c->archivo->open(QIODevice::WriteOnly)) {
			c->archivo.reset();
			rechazar(id, 507, u"No se pudo guardar en el PC."_s);
			return;
		}
		c->subida = true;
		++subiendo_;
		c->falta = p.largo;
		c->fase = Conexion::Fase::Cuerpo;
		c->silencio->start(limites_.silencioMs);
	}

	void terminarEnvio(quint64 id)
	{
		const std::shared_ptr<Conexion> c = conexiones_.value(id);
		c->silencio->stop();
		const QString temporal = c->archivo->fileName();
		c->archivo->close();
		c->archivo.reset();
		const bool video = c->peticion.consulta.queryItemValue(u"tipo"_s) == u"video"_s;
		const QString base = temporal.chopped(9); // Sin «.llegando».
		QString ruta, motivo;
		if (video) {
			QFile f(temporal);
			const QString extension = f.open(QIODevice::ReadOnly) ? extensionDeVideo(f.read(64)) : QString();
			f.close();
			if (extension.isEmpty())
				motivo = u"Ese archivo no es un video que se pueda usar (MP4, MOV, WebM o MKV)."_s;
			else if (f.rename(base + extension))
				ruta = base + extension;
			else
				motivo = u"No se pudo guardar en el PC."_s;
		} else {
			ruta = limpiarImagen(temporal, base, &motivo);
		}
		QFile::remove(temporal);
		if (ruta.isEmpty()) {
			recordar(c->clave, aviso(false, motivo));
			c->fase = Conexion::Fase::Espera;
			responderJson(id, 415, aviso(false, motivo));
			return;
		}
		Recibido r;
		r.tipo = video ? Recibido::Tipo::Video : Recibido::Tipo::Foto;
		r.archivo = ruta;
		r.titulo = Recibidos::tituloLimpio(
			QUrl::fromPercentEncoding(c->peticion.cabeceras.value("x-nombre").left(600)).section(u'/', -1));
		r.titulo = QFileInfo(r.titulo).completeBaseName();
		r.quien = c->quien;
		MandosRemotos *m = &mandos_;
		encargar(id, [m, r] {
			const Resultado hecho = m->recibir(r);
			if (!hecho.bien)
				QFile::remove(r.archivo);
			return std::pair{QByteArray("application/json; charset=utf-8"), aviso(hecho.bien, hecho.mensaje)};
		}, c->clave);
	}

	void avisarConectados()
	{
		MandosRemotos *m = &mandos_;
		QMetaObject::invokeMethod(ventana_, [m] { m->conectadosCambiaron(); });
	}

	MandosRemotos &mandos_;
	QObject *const ventana_;
	const QString carpeta_;
	const Limites limites_;
	QTcpServer *servidor_ = nullptr;
	QByteArray host_, origen_;
	Accesos accesos_;
	QHash<QByteArray, std::pair<QByteArray, QByteArray>> fijos_;
	QHash<quint64, std::shared_ptr<Conexion>> conexiones_;
	quint64 siguiente_ = 0;
	// Las últimas órdenes con su respuesta; vacía mientras se hace.
	QHash<QString, QByteArray> hechas_;
	QStringList orden_;
	int subiendo_ = 0;
	int visitas_ = 0;
};

namespace {

// Ejecuta en el hilo del oyente y espera. Solo en este sentido: el oyente nunca espera a
// la ventana, así que no se pueden bloquear el uno al otro.
template<class F> void enOyente(Oyente *oyente, F hacer)
{
	QMetaObject::invokeMethod(oyente, hacer, Qt::BlockingQueuedConnection);
}

} // namespace

ServidorTelefonos::ServidorTelefonos(MandosRemotos &mandos, const QString &carpeta, const Limites &limites)
	: mandos_(mandos), carpeta_(carpeta), limites_(limites)
{
	Q_INIT_RESOURCE(pagina);
	hilo_.setObjectName(u"telefonos"_s);
}

ServidorTelefonos::~ServidorTelefonos()
{
	apagar();
}

QString ServidorTelefonos::encender(const QHostAddress &direccion, quint16 puerto, const QString &ayudante,
									const QString &operador)
{
	apagar();
	if (const QString motivo = motivoDeClaves(ayudante, operador); !motivo.isEmpty())
		return motivo;
	ventana_ = std::make_unique<QObject>();
	auto *oyente = new Oyente(mandos_, ventana_.get(), carpeta_, limites_);
	oyente->moveToThread(&hilo_);
	hilo_.start();
	QString motivo;
	quint16 abierto = 0;
	enOyente(oyente, [&] {
		motivo = oyente->encender(direccion, puerto, ayudante, operador, bloqueados_);
		abierto = oyente->puerto();
	});
	oyente_ = oyente;
	if (!motivo.isEmpty()) {
		apagar();
		return motivo;
	}
	donde_ = direccion;
	puerto_ = abierto;
	return {};
}

void ServidorTelefonos::apagar()
{
	if (!oyente_)
		return;
	Oyente *oyente = std::exchange(oyente_, nullptr);
	enOyente(oyente, [oyente] {
		oyente->apagar();
		delete oyente;
	});
	hilo_.quit();
	hilo_.wait();
	ventana_.reset();
	puerto_ = 0;
}

QString ServidorTelefonos::direccion() const
{
	return oyente_ ? u"http://%1:%2/"_s.arg(donde_.toString()).arg(puerto_) : QString();
}

void ServidorTelefonos::ponerClaves(const QString &ayudante, const QString &operador)
{
	if (oyente_)
		enOyente(oyente_, [&] { oyente_->accesos().ponerClaves(ayudante, operador); });
}

QList<Conectado> ServidorTelefonos::conectados() const
{
	QList<Conectado> lista;
	if (oyente_)
		enOyente(oyente_, [&] {
			lista = oyente_->accesos().conectados(ahora());
			// Cuánto hace que no se ve, para quien lo muestre.
			for (Conectado &c : lista)
				c.vistoMs = ahora() - c.vistoMs;
		});
	return lista;
}

void ServidorTelefonos::expulsar(quint64 id)
{
	if (oyente_)
		enOyente(oyente_, [&] { oyente_->accesos().expulsar(id); });
}

void ServidorTelefonos::bloquear(const QString &ip)
{
	if (!bloqueados_.contains(ip))
		bloqueados_.append(ip);
	if (oyente_)
		enOyente(oyente_, [&] { oyente_->accesos().bloquear(ip); });
}

void ServidorTelefonos::desbloquear(const QString &ip)
{
	bloqueados_.removeAll(ip);
	if (oyente_)
		enOyente(oyente_, [&] { oyente_->accesos().desbloquear(ip); });
}

int ServidorTelefonos::visitas() const
{
	int n = 0;
	if (oyente_)
		enOyente(oyente_, [&] { n = oyente_->visitas(); });
	return n;
}
