#include "canal_youtube.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QUuid>

using namespace Qt::StringLiterals;

namespace {

constexpr int ticMs = 20000;
// Con todo puesto, cada cuánto se vuelve a leer por si alguien cambió algo.
constexpr int repasoS = 600;
constexpr qint64 relojMalS = 600;

QByteArray leerArchivo(const QString &ruta)
{
	QFile f(ruta);
	return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

bool escribirArchivo(const QString &ruta, const QByteArray &datos)
{
	QSaveFile f(ruta);
	return f.open(QIODevice::WriteOnly) && f.write(datos) == datos.size() && f.commit();
}

QJsonObject leerJson(const QString &ruta)
{
	return QJsonDocument::fromJson(leerArchivo(ruta)).object();
}

QString comoIso(const QDateTime &d)
{
	return d.toUTC().toString(Qt::ISODate);
}

const QString partes = u"id,snippet,contentDetails,status"_s;

} // namespace

CanalYoutube::CanalYoutube(EntornoCanal entorno, QObject *parent)
	: QObject(parent), entorno_(std::move(entorno)), youtube_(new Youtube(entorno_.direcciones, this))
{
	youtube_->alCaducar = [this] { caducar(); };
	youtube_->alFecha = [this](const QDateTime &suya) { desfaseS_ = suya.secsTo(entorno_.ahora().toUTC()); };
	cargar();
	reloj_.setInterval(ticMs);
	connect(&reloj_, &QTimer::timeout, this, [this] { tic(); });
	reintento_.setSingleShot(true);
	connect(&reintento_, &QTimer::timeout, this, [this] { preparar(); });
	plazoEmision_.setSingleShot(true);
	connect(&plazoEmision_, &QTimer::timeout, this, [this] { soltarEmision(); });
	mirarEnVivo_.setSingleShot(true);
	connect(&mirarEnVivo_, &QTimer::timeout, this, [this] {
		++miradas_;
		// Si tras mirar varias veces no hay nada con la clave, se crea ahora.
		crearAhora_ = miradas_ == 3;
		preparar();
	});
}

CanalYoutube::~CanalYoutube()
{
	alCambiar = nullptr;
}

// ---- Lo guardado --------------------------------------------------------------

void CanalYoutube::cargar()
{
	const QString c = entorno_.carpeta + u"/canal"_s;
	ajustes_ = Canal::Ajustes::deJson(leerJson(c + u"/canal.json"_s));

	const QString cliente = entorno_.descifrar(QString::fromLatin1(leerArchivo(c + u"/cliente.clave"_s)));
	const qsizetype corte = cliente.indexOf(u'\n');
	if (corte > 0)
		youtube_->cliente = {cliente.left(corte), cliente.mid(corte + 1)};
	youtube_->permiso = entorno_.descifrar(QString::fromLatin1(leerArchivo(c + u"/permiso.clave"_s)));

	const QJsonObject e = leerJson(c + u"/estado.json"_s);
	nombreCanal_ = e.value(u"canal"_s).toString();
	usuarioCanal_ = e.value(u"usuario"_s).toString();
	caducado_ = e.value(u"caducado"_s).toBool();
	const QJsonObject recuerdos = e.value(u"transmisiones"_s).toObject();
	const QString viejo = entorno_.ahora().date().addDays(-7).toString(Qt::ISODate);
	for (auto it = recuerdos.begin(); it != recuerdos.end(); ++it)
		if (it.key() >= viejo)
			recuerdos_.insert(it.key(), Canal::Recuerdo::deJson(it.value().toObject()));
	const QJsonObject elegido = e.value(u"elegido"_s).toObject();
	if (!elegido.isEmpty()) {
		const auto fecha = [&](const char *n) {
			return QDateTime::fromString(elegido.value(QLatin1StringView(n)).toString(), Qt::ISODate)
				.toTimeZone(entorno_.ahora().timeRepresentation());
		};
		Eleccion x;
		x.programa = elegido.value(u"programa"_s).toString();
		x.horario = {x.programa, QDate::fromString(elegido.value(u"fecha"_s).toString(), Qt::ISODate),
					 fecha("inicio"), fecha("desde"), fecha("hasta"), elegido.value(u"fuera"_s).toBool()};
		eleccion_ = x;
	}
}

void CanalYoutube::guardarEstado()
{
	const QString c = entorno_.carpeta + u"/canal"_s;
	QDir().mkpath(c);
	QJsonObject recuerdos;
	for (auto it = recuerdos_.constBegin(); it != recuerdos_.constEnd(); ++it)
		recuerdos.insert(it.key(), it.value().aJson());
	QJsonObject e{{u"canal"_s, nombreCanal_},
				  {u"usuario"_s, usuarioCanal_},
				  {u"caducado"_s, caducado_},
				  {u"transmisiones"_s, recuerdos}};
	if (eleccion_) {
		const Canal::Ocurrencia &o = eleccion_->horario;
		e.insert(u"elegido"_s, QJsonObject{{u"programa"_s, eleccion_->programa},
										   {u"fecha"_s, o.fecha.toString(Qt::ISODate)},
										   {u"inicio"_s, comoIso(o.inicio)},
										   {u"desde"_s, comoIso(o.desde)},
										   {u"hasta"_s, comoIso(o.hasta)},
										   {u"fuera"_s, o.fueraDeHorario}});
	}
	escribirArchivo(c + u"/estado.json"_s, QJsonDocument(e).toJson());
}

QString CanalYoutube::guardarAjustes()
{
	const QString c = entorno_.carpeta + u"/canal"_s;
	QDir().mkpath(c);
	return escribirArchivo(c + u"/canal.json"_s, QJsonDocument(ajustes_.aJson()).toJson())
			   ? QString()
			   : u"No se pudieron guardar los ajustes del canal."_s;
}

QString CanalYoutube::ponerAjustes(const Canal::Ajustes &ajustes)
{
	const Canal::Ajustes antes = std::exchange(ajustes_, ajustes);
	if (const QString motivo = guardarAjustes(); !motivo.isEmpty()) {
		ajustes_ = antes;
		return motivo;
	}
	// Las miniaturas que ya nadie usa.
	QStringList usadas;
	for (const QList<Canal::Programa> *lista : {&ajustes_.programas, &ajustes_.especiales})
		for (const Canal::Programa &p : *lista)
			usadas.append(p.miniatura);
	for (const Canal::Recuerdo &r : std::as_const(recuerdos_))
		usadas.append(r.miniaturaManual);
	QDir miniaturas(entorno_.carpeta + u"/canal/miniaturas"_s);
	for (const QString &f : miniaturas.entryList({u"*.jpg"_s, u"*.png"_s}, QDir::Files))
		if (!usadas.contains(f))
			miniaturas.remove(f);
	if (antes != ajustes_)
		revisar();
	return {};
}

// ---- La cuenta -----------------------------------------------------------------

QString CanalYoutube::importarCliente(const QByteArray &archivo)
{
	QString motivo;
	const std::optional<ClienteOAuth> cliente = ClienteOAuth::deJson(archivo, &motivo);
	if (!cliente)
		return motivo;
	// El permiso de otro cliente ya no vale.
	if (cliente->id != youtube_->cliente.id && !youtube_->permiso.isEmpty())
		olvidarCuenta();
	const QString c = entorno_.carpeta + u"/canal"_s;
	QDir().mkpath(c);
	const QString cifrado = entorno_.cifrar(cliente->id + u'\n' + cliente->secreto);
	if (cifrado.isEmpty() || !escribirArchivo(c + u"/cliente.clave"_s, cifrado.toLatin1()))
		return u"No se pudo guardar el archivo cifrado."_s;
	youtube_->cliente = *cliente;
	cambiado();
	return {};
}

void CanalYoutube::leerCuenta(std::function<void(const RespuestaApi &)> listo)
{
	youtube_->api("GET", u"/channels"_s, {{u"part"_s, u"snippet"_s}, {u"mine"_s, u"true"_s}}, {}, {}, true,
				  [this, listo = std::move(listo)](RespuestaApi r) {
					  const QJsonArray canales = r.json.value(u"items"_s).toArray();
					  if (r.bien() && canales.isEmpty()) {
						  r.estado = 404;
						  r.razon = u"channelNotFound"_s;
					  }
					  if (r.bien()) {
						  const QJsonObject s = canales.first().toObject().value(u"snippet"_s).toObject();
						  nombreCanal_ = s.value(u"title"_s).toString();
						  usuarioCanal_ = s.value(u"customUrl"_s).toString();
						  canalLeido_ = true;
						  guardarEstado();
					  }
					  listo(r);
				  });
}

void CanalYoutube::conectar(std::function<void(const QString &)> listo)
{
	if (!hayCliente()) {
		listo(u"Primero importa el archivo del cliente de Google."_s);
		return;
	}
	youtube_->olvidar();
	trabajando_ = false;
	const QString anterior = youtube_->permiso;
	youtube_->entrar(entorno_.abrirNavegador, 5 * 60000, [this, anterior, listo = std::move(listo)](const QString &motivo) {
		if (!motivo.isEmpty()) {
			youtube_->permiso = anterior;
			cambiado();
			listo(motivo);
			return;
		}
		const QString c = entorno_.carpeta + u"/canal"_s;
		QDir().mkpath(c);
		if (!escribirArchivo(c + u"/permiso.clave"_s, entorno_.cifrar(youtube_->permiso).toLatin1())) {
			youtube_->permiso.clear();
			listo(u"No se pudo guardar el permiso cifrado."_s);
			return;
		}
		caducado_ = false;
		nombreCanal_.clear();
		usuarioCanal_.clear();
		leerCuenta([this, listo](const RespuestaApi &r) {
			if (!r.bien() && !r.dudosa()) {
				const QString fallo = r.razon == u"channelNotFound" ? u"Esa cuenta no tiene un canal de YouTube."_s
																	: r.motivo();
				olvidarCuenta();
				cambiado();
				listo(fallo);
				return;
			}
			ajustes_.preparar = true;
			guardarAjustes();
			guardarEstado();
			permisoPaso_ = {PasoCanal::Estado::Hecho, u"Conectado con «%1»."_s.arg(nombreCanal_)};
			cambiado();
			listo({});
			revisar();
		});
	});
	cambiado();
}

void CanalYoutube::olvidarCuenta()
{
	youtube_->olvidar();
	youtube_->permiso.clear();
	nombreCanal_.clear();
	usuarioCanal_.clear();
	caducado_ = canalLeido_ = trabajando_ = false;
	QFile::remove(entorno_.carpeta + u"/canal/permiso.clave"_s);
	ambos(PasoCanal::Estado::NoAplica, {});
	permisoPaso_ = {};
	candidatas_.clear();
	puedeCrear_ = false;
	juntas_.clear();
	enVivo_.clear();
	emisionTerminada();
	soltarEmision();
}

void CanalYoutube::desconectar(std::function<void(const QString &)> listo)
{
	const auto borrar = [this, listo = std::move(listo)](bool anulado) {
		olvidarCuenta();
		youtube_->cliente = {};
		QFile::remove(entorno_.carpeta + u"/canal/cliente.clave"_s);
		ajustes_.preparar = false;
		guardarAjustes();
		guardarEstado();
		cambiado();
		listo(anulado ? QString()
					  : u"Se borró de este PC, pero Google no confirmó que anulara el permiso. Quítalo también en "
						u"myaccount.google.com/permissions."_s);
	};
	youtube_->olvidar();
	trabajando_ = false;
	if (youtube_->permiso.isEmpty())
		borrar(true);
	else
		youtube_->revocar(borrar);
}

QStringList CanalYoutube::secretos() const
{
	QStringList s;
	for (const QString &x : {youtube_->cliente.id, youtube_->cliente.secreto, youtube_->permiso})
		if (!x.isEmpty())
			s.append(x);
	return s;
}

void CanalYoutube::caducar()
{
	caducado_ = true;
	guardarEstado();
	permisoPaso_ = {PasoCanal::Estado::Atencion, u"El permiso caducó o se quitó. Vuelve a conectar el canal."_s};
	ambos(PasoCanal::Estado::Atencion, u"No se puede cambiar sin volver a conectar el canal."_s);
	trabajando_ = false;
	cambiado();
}

// ---- Miniaturas ----------------------------------------------------------------

QString CanalYoutube::rutaMiniatura(const QString &archivo) const
{
	return archivo.isEmpty() ? QString() : entorno_.carpeta + u"/canal/miniaturas/"_s + archivo;
}

QString CanalYoutube::guardarMiniatura(const MiniaturaHecha &m)
{
	if (m.datos.isEmpty())
		return {};
	// El nombre sale del contenido: así se sabe cuál ya se subió.
	const QString nombre =
		QString::fromLatin1(QCryptographicHash::hash(m.datos, QCryptographicHash::Sha1).toHex()) + u'.' + m.extension;
	QDir().mkpath(entorno_.carpeta + u"/canal/miniaturas"_s);
	return escribirArchivo(rutaMiniatura(nombre), m.datos) ? nombre : QString();
}

QString CanalYoutube::importarMiniatura(const QString &ruta, QString *motivo, QString *nota)
{
	const MiniaturaLeida leida = leerMiniatura(ruta);
	if (!leida.motivo.isEmpty()) {
		*motivo = leida.motivo;
		return {};
	}
	const MiniaturaHecha hecha = hacerMiniatura(leida, {});
	const QString nombre = guardarMiniatura(hecha);
	if (nombre.isEmpty())
		*motivo = u"No se pudo guardar la miniatura."_s;
	else if (nota)
		*nota = hecha.aviso.isEmpty() ? hecha.nota : hecha.nota + u". "_s + hecha.aviso;
	return nombre;
}

// ---- El horario ----------------------------------------------------------------

std::optional<Canal::Ocurrencia> CanalYoutube::horario() const
{
	const QDateTime ahora = entorno_.ahora();
	if (eleccion_ && eleccion_->horario.contiene(ahora)) {
		const Canal::Programa *p = ajustes_.programa(eleccion_->programa);
		if (p && !p->usado)
			return eleccion_->horario;
	}
	if (const auto especial = Canal::especialDeHoy(ajustes_, ahora))
		return especial;
	return Canal::enHorario(ajustes_, ahora);
}

const Canal::Programa *CanalYoutube::programa() const
{
	const auto o = horario();
	return o ? ajustes_.programa(o->programa) : nullptr;
}

bool CanalYoutube::elegidoAMano() const
{
	const auto o = horario();
	return o && eleccion_ && eleccion_->programa == o->programa && eleccion_->horario.clave() == o->clave();
}

bool CanalYoutube::mandaUnaPersona() const
{
	const Canal::Programa *p = programa();
	return elegidoAMano() || (p && p->especial);
}

QString CanalYoutube::tituloPrevisto() const
{
	const auto o = horario();
	const Canal::Programa *p = programa();
	if (!o || !p)
		return {};
	const QString manual = recuerdos_.value(o->clave()).tituloManual;
	return manual.isEmpty() ? Canal::tituloDe(ajustes_, *p, o->fecha) : manual;
}

QString CanalYoutube::miniaturaPrevista() const
{
	const auto o = horario();
	const Canal::Programa *p = programa();
	if (!o || !p)
		return {};
	const QString manual = recuerdos_.value(o->clave()).miniaturaManual;
	return rutaMiniatura(manual.isEmpty() ? p->miniatura : manual);
}

QString CanalYoutube::privacidad() const
{
	if (!puesta_.privacidad.isEmpty())
		return puesta_.privacidad;
	const Canal::Programa *p = programa();
	return p ? p->privacidad : QString();
}

Canal::Recuerdo &CanalYoutube::recuerdo()
{
	return recuerdos_[enCurso_.clave()];
}

QString CanalYoutube::hora(const QDateTime &cuando) const
{
	return cuando.toTimeZone(entorno_.ahora().timeRepresentation()).toString(u"H:mm"_s);
}

QString CanalYoutube::tituloAnterior() const
{
	const auto o = horario();
	if (titulo_.estado != PasoCanal::Estado::Hecho || !o || o->clave() != enCurso_.clave())
		return {};
	const Canal::Recuerdo r = recuerdos_.value(o->clave());
	if (!r.escrito || r.respetarTitulo || r.tituloPuesto.isEmpty() || r.tituloOriginal == r.tituloPuesto ||
		r.tituloOriginal == tituloPrevisto())
		return {};
	return r.tituloOriginal;
}

PasoCanal CanalYoutube::pasoTitulo() const
{
	PasoCanal paso = titulo_;
	if (const QString antes = tituloAnterior(); !antes.isEmpty())
		paso.texto += u". Antes: «%1»"_s.arg(antes);
	return paso;
}

void CanalYoutube::volverAlTituloAnterior()
{
	const QString antes = tituloAnterior();
	if (antes.isEmpty())
		return;
	Canal::Recuerdo &r = recuerdos_[enCurso_.clave()];
	// Tal cual estaba, sin arreglar espacios.
	r.tituloManual = antes;
	r.tituloRestaurado = true;
	r.tituloPuesto.clear();
	r.tituloEnviado.clear();
	guardarEstado();
	revisar();
}

// ---- La preparación ------------------------------------------------------------

void CanalYoutube::iniciar()
{
	if (iniciado_)
		return;
	iniciado_ = true;
	reloj_.start();
	preparar();
}

void CanalYoutube::revisar()
{
	if (!iniciado_) {
		cambiado();
		return;
	}
	reintento_.stop();
	fallosSeguidos_ = 0;
	preparar();
}

QString CanalYoutube::huellaDeAhora() const
{
	const auto o = horario();
	const QByteArray clave = entorno_.clave ? entorno_.clave().toUtf8() : QByteArray();
	// De la clave solo una huella, y solo en memoria.
	return (o ? o->clave() + u' ' + o->programa : QString()) +
		   QString::fromLatin1(QCryptographicHash::hash(clave, QCryptographicHash::Sha256).toHex());
}

void CanalYoutube::tic()
{
	if (!iniciado_ || trabajando_)
		return;
	const bool otro = huellaDeAhora() != huella_;
	const bool repaso = horario() && ultimaVuelta_.isValid() &&
						ultimaVuelta_.secsTo(entorno_.ahora()) >= repasoS && !reintento_.isActive();
	if (otro) {
		reintento_.stop();
		fallosSeguidos_ = 0;
	}
	if (otro || repaso)
		preparar();
}

void CanalYoutube::sinHorario()
{
	ambos(PasoCanal::Estado::NoAplica, ajustes_.preparar
										   ? u"Fuera del horario de un programa: no se cambia nada."_s
										   : u"«Preparar YouTube al abrir» está apagado."_s);
}

void CanalYoutube::preparar()
{
	if (!iniciado_)
		return;
	if (trabajando_) {
		otraVez_ = true;
		return;
	}
	huella_ = huellaDeAhora();
	ultimaVuelta_ = entorno_.ahora();
	candidatas_.clear();
	puedeCrear_ = false;
	juntas_.clear();
	enVivo_.clear();
	puesta_ = {};
	if (!conectado()) {
		if (!caducado_) {
			ambos(PasoCanal::Estado::NoAplica, {});
			permisoPaso_ = {};
		}
		cambiado();
		return;
	}
	const auto o = horario();
	const bool toca = o && ajustes_.programa(o->programa) && (ajustes_.preparar || mandaUnaPersona());
	if (!toca && canalLeido_) {
		sinHorario();
		cambiado();
		return;
	}
	trabajando_ = true;
	if (toca) {
		// Al volver a mirar tras empezar, lo que se ve no parpadea.
		const bool misma = alAire_ && enCurso_.clave() == o->clave();
		enCurso_ = *o;
		if (!misma)
			ambos(PasoCanal::Estado::Trabajando, u"Mirando la transmisión en YouTube…"_s);
	}
	cambiado();
	const auto seguir = [this, toca] {
		if (!toca) {
			sinHorario();
			terminar();
			return;
		}
		const QString clave = entorno_.clave ? entorno_.clave() : QString();
		if (clave.isEmpty()) {
			ambos(PasoCanal::Estado::Atencion, u"Falta la clave de transmisión en Configuración, Emisión."_s);
			terminar();
			return;
		}
		flujo_.clear();
		buscarFlujo(clave, {});
	};
	if (canalLeido_) {
		seguir();
		return;
	}
	leerCuenta([this, seguir](const RespuestaApi &r) {
		if (!r.bien()) {
			fallar(r);
			return;
		}
		permisoPaso_ = {PasoCanal::Estado::Hecho, u"Conectado con «%1»."_s.arg(nombreCanal_)};
		seguir();
	});
}

void CanalYoutube::buscarFlujo(const QString &clave, const QString &pagina)
{
	QUrlQuery q{{u"part"_s, u"id,cdn"_s}, {u"mine"_s, u"true"_s}, {u"maxResults"_s, u"50"_s}};
	if (!pagina.isEmpty())
		q.addQueryItem(u"pageToken"_s, pagina);
	youtube_->api("GET", u"/liveStreams"_s, q, {}, {}, true, [this, clave](const RespuestaApi &r) {
		if (!r.bien()) {
			fallar(r);
			return;
		}
		permisoPaso_ = {PasoCanal::Estado::Hecho, u"Conectado con «%1»."_s.arg(nombreCanal_)};
		if (std::abs(desfaseS_) > relojMalS)
			permisoPaso_ = {PasoCanal::Estado::Atencion,
							u"El reloj de este PC está %1 minutos %2: corrígelo en Windows."_s
								.arg(std::abs(desfaseS_) / 60)
								.arg(desfaseS_ > 0 ? u"adelantado"_s : u"atrasado"_s)};
		for (const QJsonValue &v : r.json.value(u"items"_s).toArray()) {
			const QJsonObject s = v.toObject();
			if (s.value(u"cdn"_s).toObject().value(u"ingestionInfo"_s).toObject().value(u"streamName"_s).toString() ==
				clave)
				flujo_ = s.value(u"id"_s).toString();
		}
		const QString siguiente = r.json.value(u"nextPageToken"_s).toString();
		if (flujo_.isEmpty() && !siguiente.isEmpty()) {
			buscarFlujo(clave, siguiente);
		} else if (flujo_.isEmpty()) {
			ambos(PasoCanal::Estado::Atencion,
				  u"La clave de transmisión guardada no es de «%1». No se cambia nada."_s.arg(nombreCanal_));
			terminar();
		} else {
			buscarEnVivo();
		}
	});
}

void CanalYoutube::buscarEnVivo()
{
	youtube_->api("GET", u"/liveBroadcasts"_s,
				  {{u"part"_s, partes}, {u"broadcastStatus"_s, u"active"_s}, {u"broadcastType"_s, u"all"_s},
				   {u"maxResults"_s, u"50"_s}},
				  {}, {}, true, [this](const RespuestaApi &r) {
					  if (!r.bien()) {
						  fallar(r);
						  return;
					  }
					  vivas_.clear();
					  for (const QJsonValue &v : r.json.value(u"items"_s).toArray()) {
						  const Canal::Transmision t = Canal::Transmision::deJson(v.toObject());
						  if (t.flujo == flujo_ && t.enVivo())
							  vivas_.append(t);
					  }
					  proximas_.clear();
					  buscarProximas({});
				  });
}

void CanalYoutube::buscarProximas(const QString &pagina)
{
	QUrlQuery q{{u"part"_s, partes}, {u"broadcastStatus"_s, u"upcoming"_s}, {u"broadcastType"_s, u"all"_s},
				{u"maxResults"_s, u"50"_s}};
	if (!pagina.isEmpty())
		q.addQueryItem(u"pageToken"_s, pagina);
	youtube_->api("GET", u"/liveBroadcasts"_s, q, {}, {}, true, [this](const RespuestaApi &r) {
		if (!r.bien()) {
			fallar(r);
			return;
		}
		for (const QJsonValue &v : r.json.value(u"items"_s).toArray())
			proximas_.append(Canal::Transmision::deJson(v.toObject()));
		const QString siguiente = r.json.value(u"nextPageToken"_s).toString();
		if (!siguiente.isEmpty() && proximas_.size() < 200)
			buscarProximas(siguiente);
		else
			mirarEspecial();
	});
}

// Un especial vale para una transmisión: cuando esa ya pasó, se deja de usar.
void CanalYoutube::mirarEspecial()
{
	const Canal::Programa *p = ajustes_.programa(enCurso_.programa);
	const QString id = recuerdo().transmision;
	const auto es = [&id](const Canal::Transmision &t) { return t.id == id; };
	if (!p || !p->especial || id.isEmpty() || std::ranges::any_of(proximas_, es) || std::ranges::any_of(vivas_, es)) {
		decidir();
		return;
	}
	const QString especial = p->id;
	youtube_->api("GET", u"/liveBroadcasts"_s, {{u"part"_s, partes}, {u"id"_s, id}}, {}, {}, true,
				  [this, especial](const RespuestaApi &r) {
					  if (!r.bien()) {
						  fallar(r);
						  return;
					  }
					  const QJsonArray items = r.json.value(u"items"_s).toArray();
					  const Canal::Transmision t =
						  items.isEmpty() ? Canal::Transmision() : Canal::Transmision::deJson(items.first().toObject());
					  if (t.estado == u"complete" || t.estado == u"revoked")
						  gastarEspecial(especial);
					  else
						  decidir();
				  });
}

void CanalYoutube::gastarEspecial(const QString &id)
{
	for (Canal::Programa &p : ajustes_.especiales)
		if (p.id == id)
			p.usado = true;
	guardarAjustes();
	if (eleccion_ && eleccion_->programa == id)
		eleccion_.reset();
	guardarEstado();
	ambos(PasoCanal::Estado::NoAplica, {});
	// Vuelve la elección automática.
	otraVez_ = true;
	terminar();
}

void CanalYoutube::decidir()
{
	Canal::Recuerdo &r = recuerdo();
	// En vivo: la de este horario, o la que acaba de empezar con esta emisión, es de la
	// persona. Cualquier otra no se toca sin que lo confirmen.
	if (!vivas_.isEmpty()) {
		const auto mia = [&](const Canal::Transmision &t) {
			if (!alAire_)
				return false;
			if (!r.transmision.isEmpty() && t.id == r.transmision)
				return true;
			return t.empezo.isValid() && t.empezo >= inicioEmision_.addSecs(-120) && !deOtroHorario(t.id);
		};
		const auto propia = std::ranges::find_if(vivas_, mia);
		const Canal::Transmision &t = propia != vivas_.end() ? *propia : vivas_.first();
		puesta_ = t;
		if (propia != vivas_.end()) {
			enVivoPermitido_ = t.id;
			emitido_ = enCurso_.clave();
		}
		if (enVivoPermitido_ == t.id) {
			aplicar(t);
			return;
		}
		enVivo_ = t.id;
		ambos(PasoCanal::Estado::Atencion,
			  u"Ya está en vivo («%1»): no se toca si no lo confirmas."_s.arg(t.titulo));
		terminar();
		return;
	}
	const Canal::Programa *p = ajustes_.programa(enCurso_.programa);
	// Para un especial no cuenta a qué programa regular le queda más cerca.
	const Canal::Eleccion elegida = Canal::elegirTransmision(
		proximas_, flujo_, enCurso_,
		p && p->especial ? QList<Canal::Ocurrencia>() : Canal::cercanas(ajustes_, entorno_.ahora()), entorno_.ahora());
	QStringList esperando;
	for (const Canal::Transmision &t : std::as_const(proximas_))
		if (t.flujo == flujo_ && t.proxima())
			esperando.append(t.titulo);
	if (esperando.size() > 1)
		juntas_ = esperando;
	// La de antes, o la escogida en la lista, mientras siga siendo de este horario.
	if (!r.transmision.isEmpty())
		for (const Canal::Transmision &t : std::as_const(proximas_))
			// La que escogió la persona vale aunque su hora no cuadre.
			if (t.id == r.transmision && t.flujo == flujo_ && t.proxima() &&
				(r.elegida || (enCurso_.fueraDeHorario
								   ? t.inicio.toTimeZone(enCurso_.inicio.timeZone()).date() == enCurso_.fecha
								   : enCurso_.contiene(t.inicio)))) {
				aplicar(t);
				return;
			}
	// Una creada que se quedó sin vincular.
	for (const Canal::Transmision &t : std::as_const(proximas_)) {
		if (!t.flujo.isEmpty() || !t.proxima())
			continue;
		const bool mia = (r.creada && t.id == r.transmision) ||
						 (!r.creandoTitulo.isEmpty() && t.titulo == r.creandoTitulo &&
						  std::abs(t.inicio.secsTo(r.creandoInicio)) < 120);
		if (mia) {
			r.transmision = t.id;
			r.creada = r.elegida = true;
			if (r.tituloPuesto.isEmpty())
				r.tituloPuesto = r.tituloEnviado = t.titulo;
			r.escrito = true;
			r.tituloOriginal.clear();
			r.creandoTitulo.clear();
			guardarEstado();
			vincular(t.id);
			return;
		}
	}
	if (elegida.tipo == Canal::Eleccion::Tipo::Una) {
		aplicar(elegida.candidatas.first());
		return;
	}
	if (elegida.tipo == Canal::Eleccion::Tipo::Dudosa) {
		candidatas_ = elegida.candidatas;
		ambos(PasoCanal::Estado::Atencion,
			  u"Hay %1 transmisiones que podrían ser: elige cuál."_s.arg(candidatas_.size()));
		terminar();
		return;
	}
	if (!elegida.sueltas.isEmpty() && forzado_ != enCurso_.clave()) {
		// Con otra esperando con la misma clave, no se crea sola.
		candidatas_ = elegida.sueltas;
		puedeCrear_ = ajustes_.alTransmitir;
		ambos(PasoCanal::Estado::Atencion,
			  candidatas_.size() == 1
				  ? u"Con tu clave hay una transmisión sin hora de hoy: elige si es esa."_s
				  : u"Con tu clave hay %1 transmisiones sin hora de hoy: elige cuál."_s.arg(candidatas_.size()));
		terminar();
		return;
	}
	if (crearAhora_ && ajustes_.alTransmitir) {
		crearAhora();
		return;
	}
	listoParaEmitir();
}

// El título recuperado era de una transmisión; la que se cree lleva el del programa.
void CanalYoutube::olvidarRestaurado()
{
	Canal::Recuerdo &r = recuerdo();
	if (!r.tituloRestaurado)
		return;
	r.tituloRestaurado = false;
	r.tituloManual.clear();
	guardarEstado();
}

// No hay ninguna en espera: no es un fallo, se crea al transmitir.
void CanalYoutube::listoParaEmitir()
{
	if (!alAire_)
		olvidarRestaurado();
	if (!ajustes_.alTransmitir)
		ambos(PasoCanal::Estado::Atencion, u"No hay transmisión en espera y está elegido «No crear»."_s);
	else if (alAire_)
		ambos(PasoCanal::Estado::Atencion, u"Todavía no aparece el directo en YouTube: se sigue mirando."_s);
	else
		ambos(PasoCanal::Estado::Hecho, recuerdo().transmision.isEmpty()
											? u"Listo: se pondrá al transmitir"_s
											: u"La de antes ya terminó: al transmitir se creará otra"_s);
	terminar();
}

void CanalYoutube::crearAhora()
{
	const Canal::Programa *p = ajustes_.programa(enCurso_.programa);
	const auto actual = horario();
	if (!p || !actual || actual->clave() != enCurso_.clave() || !(ajustes_.preparar || mandaUnaPersona())) {
		terminar();
		return;
	}
	olvidarRestaurado();
	const QString titulo = tituloPrevisto();
	if (const QString motivo = Canal::revisarTitulo(titulo); !motivo.isEmpty()) {
		ambos(PasoCanal::Estado::Atencion, motivo);
		terminar();
		return;
	}
	// La hora de ahora; con un minuto, porque YouTube no admite una que ya pasó.
	const QDateTime inicio = entorno_.ahora().addSecs(60);
	Canal::Recuerdo &r = recuerdo();
	// Recién pedida y sin respuesta: se espera antes de pedir otra.
	if (!r.creandoTitulo.isEmpty() && r.creandoInicio.addSecs(-30) > entorno_.ahora()) {
		listoParaEmitir();
		return;
	}
	// Se anota antes de pedirlo, por si la respuesta se pierde.
	r.creandoTitulo = titulo;
	r.creandoInicio = inicio;
	r.transmision.clear();
	r.creada = false;
	guardarEstado();
	QJsonObject snippet{{u"title"_s, titulo}, {u"scheduledStartTime"_s, comoIso(inicio)}};
	if (!p->descripcion.isEmpty())
		snippet.insert(u"description"_s, p->descripcion);
	const QJsonObject cuerpo{
		{u"snippet"_s, snippet},
		{u"status"_s, QJsonObject{{u"privacyStatus"_s, p->privacidad},
								  {u"selfDeclaredMadeForKids"_s, ajustes_.paraNinos}}},
		{u"contentDetails"_s, QJsonObject{{u"enableAutoStart"_s, true},
										  {u"enableAutoStop"_s, true},
										  {u"monitorStream"_s, QJsonObject{{u"enableMonitorStream"_s, false}}}}}};
	youtube_->api("POST", u"/liveBroadcasts"_s, {{u"part"_s, u"snippet,status,contentDetails"_s}},
				  QJsonDocument(cuerpo).toJson(QJsonDocument::Compact), "application/json", false,
				  [this](const RespuestaApi &respuesta) {
					  Canal::Recuerdo &r = recuerdo();
					  const QString id = respuesta.json.value(u"id"_s).toString();
					  if (respuesta.bien() && !id.isEmpty()) {
						  r.transmision = id;
						  r.creada = r.elegida = true;
						  r.tituloPuesto = r.tituloEnviado = r.creandoTitulo;
						  r.escrito = true;
						  r.tituloOriginal.clear();
						  r.horaTitulo = entorno_.ahora();
						  r.creandoTitulo.clear();
						  forzado_.clear();
						  guardarEstado();
						  vincular(id);
						  return;
					  }
					  // Si Google dijo que no, no hay nada creado.
					  if (!respuesta.dudosa()) {
						  r.creandoTitulo.clear();
						  guardarEstado();
					  }
					  fallar(respuesta);
				  });
}

void CanalYoutube::vincular(const QString &id)
{
	// Se llegó tarde: si YouTube ya abrió uno con la clave, vincular este abriría dos.
	if (alAire_) {
		youtube_->api("GET", u"/liveBroadcasts"_s,
					  {{u"part"_s, partes}, {u"broadcastStatus"_s, u"active"_s}, {u"broadcastType"_s, u"all"_s},
					   {u"maxResults"_s, u"50"_s}},
					  {}, {}, true, [this, id](const RespuestaApi &r) {
						  if (!r.bien()) {
							  fallar(r);
							  return;
						  }
						  for (const QJsonValue &v : r.json.value(u"items"_s).toArray())
							  if (Canal::Transmision::deJson(v.toObject()).flujo == flujo_) {
								  recuerdo().transmision.clear();
								  recuerdo().creada = recuerdo().elegida = false;
								  guardarEstado();
								  otraVez_ = true;
								  terminar();
								  return;
							  }
						  enlazar(id);
					  });
		return;
	}
	enlazar(id);
}

void CanalYoutube::enlazar(const QString &id)
{
	youtube_->api("POST", u"/liveBroadcasts/bind"_s, {{u"id"_s, id}, {u"streamId"_s, flujo_}, {u"part"_s, partes}}, {},
				  {}, true, [this](const RespuestaApi &r) {
					  if (!r.bien()) {
						  fallar(r);
						  return;
					  }
					  aplicar(Canal::Transmision::deJson(r.json));
				  });
}

bool CanalYoutube::puedeEscribir(const Canal::Transmision &t) const
{
	const auto o = horario();
	// Solo en el horario que se está preparando.
	if (!iniciado_ || !conectado() || !o || o->clave() != enCurso_.clave() || o->programa != enCurso_.programa)
		return false;
	// Apagado, solo lo que pida una persona.
	if (!ajustes_.preparar && !mandaUnaPersona())
		return false;
	// Solo la que recibirá esta emisión.
	if (flujo_.isEmpty() || t.flujo != flujo_)
		return false;
	// En vivo, solo si lo confirmaron; terminada, nunca.
	return t.enVivo() ? enVivoPermitido_ == t.id : t.proxima();
}

void CanalYoutube::aplicar(const Canal::Transmision &t)
{
	puesta_ = t;
	Canal::Recuerdo &r = recuerdo();
	if (r.transmision != t.id) {
		const QString manualTitulo = r.tituloManual, manualMiniatura = r.miniaturaManual;
		r = {};
		r.transmision = t.id;
		r.tituloManual = manualTitulo;
		r.miniaturaManual = manualMiniatura;
	}
	const QString deseado = tituloPrevisto();
	if (deseado.isEmpty()) {
		terminar();
		return;
	}
	switch (Canal::queHacerConElTitulo(r, t.titulo, deseado)) {
	case Canal::Accion::YaEsta:
		titulo_ = {PasoCanal::Estado::Hecho,
				   r.tituloEnviado != deseado ? u"Ya estaba puesto"_s
				   : r.horaTitulo.isValid()   ? u"Cambiado a las %1"_s.arg(hora(r.horaTitulo))
											  : u"Cambiado"_s};
		if (r.tituloEnviado == deseado && !r.horaTitulo.isValid()) {
			r.horaTitulo = entorno_.ahora();
			titulo_.texto = u"Cambiado a las %1"_s.arg(hora(r.horaTitulo));
		}
		r.tituloPuesto = deseado;
		guardarEstado();
		ponerMiniatura(t);
		return;
	case Canal::Accion::Respetar:
		r.respetarTitulo = true;
		guardarEstado();
		titulo_ = {PasoCanal::Estado::Hecho, u"Se respeta el que pusiste en YouTube: «%1»"_s.arg(t.titulo)};
		ponerMiniatura(t);
		return;
	case Canal::Accion::Escribir:
		break;
	}
	if (const QString motivo = Canal::revisarTitulo(deseado); !motivo.isEmpty()) {
		titulo_ = {PasoCanal::Estado::Atencion, motivo};
		ponerMiniatura(t);
		return;
	}
	ponerTitulo(t, false);
}

void CanalYoutube::ponerTitulo(const Canal::Transmision &t, bool conOtraHora)
{
	if (!puedeEscribir(t)) {
		terminar();
		return;
	}
	const QString deseado = tituloPrevisto();
	Canal::Recuerdo &r = recuerdo();
	if (!r.escrito) {
		r.escrito = true;
		r.tituloOriginal = t.titulo;
		// Si ya se le había escrito en otro horario, lo que hay ahora es del programa.
		for (const Canal::Recuerdo &otro : std::as_const(recuerdos_))
			if (&otro != &r && otro.escrito && otro.transmision == t.id)
				r.tituloOriginal = otro.tituloOriginal;
	}
	r.tituloAntes = t.titulo;
	r.tituloEnviado = deseado;
	r.tituloPuesto.clear();
	r.horaTitulo = {};
	guardarEstado();
	// La parte «snippet» entera: lo que ya tenía se vuelve a enviar tal cual.
	const Canal::Programa *p = ajustes_.programa(enCurso_.programa);
	const QDateTime inicio = conOtraHora || !t.inicio.isValid() ? entorno_.ahora().addSecs(300) : t.inicio;
	QJsonObject snippet{{u"title"_s, deseado},
						{u"description"_s, p && !p->descripcion.isEmpty() ? p->descripcion : t.descripcion},
						{u"scheduledStartTime"_s, comoIso(inicio)}};
	if (t.fin.isValid())
		snippet.insert(u"scheduledEndTime"_s, comoIso(t.fin > inicio ? t.fin : inicio.addSecs(3600)));
	if (!t.categoria.isEmpty())
		snippet.insert(u"categoryId"_s, t.categoria);
	youtube_->api(
		"PUT", u"/liveBroadcasts"_s, {{u"part"_s, u"snippet"_s}},
		QJsonDocument(QJsonObject{{u"id"_s, t.id}, {u"snippet"_s, snippet}}).toJson(QJsonDocument::Compact),
		"application/json", true, [this, t, deseado, conOtraHora](const RespuestaApi &respuesta) {
			if (respuesta.razon == u"invalidScheduledStartTime" && !conOtraHora && !t.enVivo()) {
				ponerTitulo(t, true);
				return;
			}
			if (!respuesta.bien()) {
				fallar(respuesta);
				return;
			}
			// Solo se da por hecho al volver a leerlo.
			youtube_->api("GET", u"/liveBroadcasts"_s, {{u"part"_s, partes}, {u"id"_s, t.id}}, {}, {}, true,
						  [this, deseado](const RespuestaApi &leida) {
							  if (!leida.bien()) {
								  fallar(leida);
								  return;
							  }
							  const Canal::Transmision ahora = Canal::Transmision::deJson(
								  leida.json.value(u"items"_s).toArray().first().toObject());
							  if (ahora.titulo != deseado) {
								  titulo_ = {PasoCanal::Estado::Atencion,
											 u"YouTube no muestra el título nuevo. Revísalo en YouTube."_s};
								  ponerMiniatura(puesta_);
								  return;
							  }
							  Canal::Recuerdo &r = recuerdo();
							  r.tituloPuesto = deseado;
							  r.horaTitulo = entorno_.ahora();
							  guardarEstado();
							  titulo_ = {PasoCanal::Estado::Hecho, u"Cambiado a las %1"_s.arg(hora(r.horaTitulo))};
							  puesta_ = ahora;
							  cambiado();
							  ponerMiniatura(ahora);
						  });
		});
}

void CanalYoutube::ponerMiniatura(const Canal::Transmision &t)
{
	const Canal::Programa *p = ajustes_.programa(enCurso_.programa);
	Canal::Recuerdo &r = recuerdo();
	const QString archivo = !r.miniaturaManual.isEmpty() ? r.miniaturaManual : p ? p->miniatura : QString();
	if (!archivo.isEmpty() && r.miniaturaPuesta == archivo) {
		miniatura_ = {PasoCanal::Estado::Hecho,
					  r.horaMiniatura.isValid() ? u"Cambiada a las %1"_s.arg(hora(r.horaMiniatura))
												: u"Ya estaba puesta"_s};
		terminar();
		return;
	}
	const QByteArray imagen = leerArchivo(rutaMiniatura(archivo));
	if (imagen.isEmpty()) {
		miniatura_ = {PasoCanal::Estado::Atencion, u"No está la imagen de la miniatura: vuelve a elegirla."_s};
		terminar();
		return;
	}
	subir(t, archivo, imagen, false);
}

void CanalYoutube::subir(const Canal::Transmision &t, const QString &archivo, const QByteArray &imagen,
						 bool reintento)
{
	if (!puedeEscribir(t)) {
		terminar();
		return;
	}
	const QByteArray tipo = imagen.startsWith("\x89PNG") ? "image/png" : "image/jpeg";
	youtube_->subirMiniatura(t.id, imagen, tipo, [this, t, archivo, reintento](const RespuestaApi &respuesta) {
		if (respuesta.estado == 403 && respuesta.razon == u"forbidden") {
			miniatura_ = {PasoCanal::Estado::Atencion,
						  u"El canal no puede poner miniaturas propias: verifícalo en youtube.com/verify."_s};
			terminar();
			return;
		}
		const bool porTamano = respuesta.estado == 413 || respuesta.razon == u"uploadTooLarge" ||
							   respuesta.razon == u"invalidImage" || respuesta.razon == u"mediaBodyRequired";
		if (porTamano) {
			// Una sola vez más comprimida.
			if (!reintento) {
				const MiniaturaHecha menor = hacerMiniatura(leerMiniatura(rutaMiniatura(archivo)), {},
															LimitesMiniatura::bytesDeReintento);
				if (!menor.datos.isEmpty()) {
					subir(t, archivo, menor.datos, true);
					return;
				}
			}
			miniatura_ = {PasoCanal::Estado::Atencion, u"YouTube rechazó la miniatura. Prueba con otra imagen."_s};
			terminar();
			return;
		}
		if (!respuesta.bien()) {
			fallar(respuesta);
			return;
		}
		// Se vuelve a leer antes de darla por puesta.
		youtube_->api("GET", u"/liveBroadcasts"_s, {{u"part"_s, partes}, {u"id"_s, t.id}}, {}, {}, true,
					  [this, archivo](const RespuestaApi &leida) {
						  if (!leida.bien() || leida.json.value(u"items"_s).toArray().isEmpty()) {
							  fallar(leida);
							  return;
						  }
						  Canal::Recuerdo &r = recuerdo();
						  r.miniaturaPuesta = archivo;
						  r.horaMiniatura = entorno_.ahora();
						  guardarEstado();
						  miniatura_ = {PasoCanal::Estado::Hecho,
										u"Cambiada a las %1"_s.arg(hora(r.horaMiniatura))};
						  terminar();
					  });
	});
}

void CanalYoutube::fallar(const RespuestaApi &r)
{
	const QString motivo = r.motivo();
	// Lo que ya quedó hecho sigue hecho.
	for (PasoCanal *paso : {&titulo_, &miniatura_})
		if (paso->estado != PasoCanal::Estado::Hecho)
			*paso = {PasoCanal::Estado::Atencion, motivo};
	permisoPaso_ = {PasoCanal::Estado::Atencion, motivo};
	if (!r.sinPermiso && (r.pasajero() || r.dudosa()) && iniciado_) {
		// Cada vez más espaciado.
		const int veces = std::min(fallosSeguidos_++, 4);
		reintento_.start(esperaReintentoMs << veces);
	}
	trabajando_ = false;
	crearAhora_ = false;
	cambiado();
	soltarEmision();
	seguirMirando();
}

void CanalYoutube::terminar()
{
	// Un paso que no llegó a resolverse no se queda girando.
	for (PasoCanal *paso : {&titulo_, &miniatura_})
		if (paso->estado == PasoCanal::Estado::Trabajando)
			*paso = {PasoCanal::Estado::Atencion, u"No se cambió."_s};
	trabajando_ = false;
	fallosSeguidos_ = 0;
	cambiado();
	if (std::exchange(otraVez_, false)) {
		QTimer::singleShot(0, this, [this] { preparar(); });
		return;
	}
	crearAhora_ = false;
	soltarEmision();
	seguirMirando();
}

void CanalYoutube::ambos(PasoCanal::Estado estado, const QString &texto)
{
	titulo_ = miniatura_ = {estado, texto};
}

void CanalYoutube::cambiado()
{
	if (alCambiar)
		alCambiar();
}

// ---- Lo que pide la persona ----------------------------------------------------

// Lo que el programa puso deja de contar: ahora se pide otra cosa.
void CanalYoutube::olvidarPuesto(const QString &clave)
{
	dejarDeSeguir();
	Canal::Recuerdo &r = recuerdos_[clave];
	r.tituloManual.clear();
	r.tituloRestaurado = false;
	r.miniaturaManual.clear();
	r.respetarTitulo = false;
	r.tituloPuesto.clear();
	r.tituloEnviado.clear();
}

QString CanalYoutube::cambiarPrograma(const QString &id)
{
	const Canal::Programa *p = ajustes_.programa(id);
	if (!p || !p->completo())
		return u"A ese programa le falta el nombre o la miniatura."_s;
	const QDateTime ahora = entorno_.ahora();
	Eleccion x;
	x.programa = id;
	std::optional<Canal::Ocurrencia> actual =
		eleccion_ && eleccion_->horario.contiene(ahora) ? eleccion_->horario : Canal::enHorario(ajustes_, ahora);
	if (actual && !actual->fueraDeHorario) {
		// Ocupa el sitio del que tocaba.
		x.horario = *actual;
	} else {
		x.horario = Canal::ocurrencia(*p, ahora.date(), ahora);
		x.horario.inicio = QDateTime(ahora.date(), QTime(0, 0), ahora.timeRepresentation());
		x.horario.desde = ahora;
		x.horario.hasta = ahora.addSecs(3 * 3600);
		x.horario.fueraDeHorario = true;
	}
	x.horario.programa = id;
	eleccion_ = x;
	olvidarPuesto(x.horario.clave());
	guardarEstado();
	revisar();
	return {};
}

QString CanalYoutube::ponerEspecial(const Canal::Programa &pedido)
{
	Canal::Programa p = pedido;
	p.especial = true;
	p.usado = false;
	if (p.id.isEmpty())
		p.id = u"especial-"_s + QUuid::createUuid().toString(QUuid::WithoutBraces);
	if (!p.completo())
		return u"El programa especial necesita nombre (o título) y miniatura."_s;
	const QDateTime ahora = entorno_.ahora();
	const bool deAhora = !p.fecha.isValid() || (p.fecha == ahora.date() && !p.conHora);
	if (!deAhora && p.fecha < ahora.date())
		return u"Esa fecha ya pasó."_s;
	if (const QString motivo = Canal::revisarTitulo(
			Canal::tituloDe(ajustes_, p, p.fecha.isValid() ? p.fecha : ahora.date()));
		!motivo.isEmpty())
		return motivo;
	if (deAhora)
		p.fecha = {};
	ajustes_.especiales.removeIf([&p](const Canal::Programa &x) { return x.id == p.id; });
	ajustes_.especiales.prepend(p);
	if (ajustes_.especiales.size() > Canal::Ajustes::especialesRecordados)
		ajustes_.especiales.resize(Canal::Ajustes::especialesRecordados);
	if (const QString motivo = guardarAjustes(); !motivo.isEmpty())
		return motivo;
	if (deAhora)
		return cambiarPrograma(p.id);
	// Preparado: lo que se hubiera elegido antes no lo tapa.
	if (p.fecha == ahora.date())
		eleccion_.reset();
	if (const auto o = Canal::especialDeHoy(ajustes_, ahora); o && o->programa == p.id)
		olvidarPuesto(o->clave());
	guardarEstado();
	revisar();
	return {};
}

void CanalYoutube::volverAlAutomatico()
{
	eleccion_.reset();
	if (const auto o = horario())
		olvidarPuesto(o->clave());
	guardarEstado();
	revisar();
}

QString CanalYoutube::editarTitulo(const QString &titulo)
{
	const auto o = horario();
	if (!o)
		return u"Ahora no es el horario de un programa: elige uno primero."_s;
	const QString t = titulo.simplified();
	if (const QString motivo = Canal::revisarTitulo(t); !motivo.isEmpty())
		return motivo;
	Canal::Recuerdo &r = recuerdos_[o->clave()];
	r.tituloManual = t;
	r.tituloRestaurado = false;
	dejarDeSeguir();
	// Se pide a propósito: se escribe aunque se hubiera cambiado en YouTube.
	r.respetarTitulo = false;
	r.tituloPuesto.clear();
	r.tituloEnviado.clear();
	guardarEstado();
	revisar();
	return {};
}

QString CanalYoutube::otraMiniatura(const QString &archivo)
{
	const auto o = horario();
	if (!o)
		return u"Ahora no es el horario de un programa: elige uno primero."_s;
	if (archivo.isEmpty())
		return u"No se pudo guardar la miniatura."_s;
	recuerdos_[o->clave()].miniaturaManual = archivo;
	dejarDeSeguir();
	guardarEstado();
	revisar();
	return {};
}

void CanalYoutube::elegir(const QString &transmision)
{
	const auto o = horario();
	if (!o)
		return;
	Canal::Recuerdo &r = recuerdos_[o->clave()];
	if (r.transmision != transmision) {
		r.escrito = false;
		r.tituloOriginal.clear();
	}
	r.transmision = transmision;
	r.elegida = true;
	r.tituloPuesto.clear();
	r.tituloEnviado.clear();
	r.respetarTitulo = false;
	r.miniaturaPuesta.clear();
	guardarEstado();
	revisar();
}

void CanalYoutube::crearAunqueHaya()
{
	if (const auto o = horario()) {
		forzado_ = o->clave();
		revisar();
	}
}

// ---- Al transmitir --------------------------------------------------------------

// Ya se cambió algo a propósito: desde ahora, lo que está al aire se toca confirmando.
void CanalYoutube::dejarDeSeguir()
{
	emisionTerminada();
	enVivoPermitido_.clear();
}

bool CanalYoutube::necesitaPreparar() const
{
	return iniciado_ && conectado() && programa() && (ajustes_.preparar || mandaUnaPersona()) && entorno_.clave &&
		   !entorno_.clave().isEmpty();
}

void CanalYoutube::antesDeEmitir(std::function<void()> empezar)
{
	if (!necesitaPreparar()) {
		empezar();
		return;
	}
	porEmitir_ = std::move(empezar);
	crearAhora_ = true;
	plazoEmision_.start(limiteEmisionMs);
	reintento_.stop();
	// Con una vuelta en marcha, se vuelve a leer al acabarla.
	preparar();
}

// Se llama una sola vez, haya salido bien o no.
void CanalYoutube::soltarEmision()
{
	if (!porEmitir_)
		return;
	plazoEmision_.stop();
	// Pasado el límite, ya no se crea: puede que YouTube abra la suya al llegar la señal.
	crearAhora_ = false;
	const auto empezar = std::exchange(porEmitir_, {});
	empezar();
}

void CanalYoutube::emisionEmpezada()
{
	if (!necesitaPreparar())
		return;
	alAire_ = true;
	inicioEmision_ = entorno_.ahora();
	miradas_ = 0;
	emitido_ = horario()->clave();
	cambiado();
	mirarEnVivo_.start(esperaEnVivoMs);
}

void CanalYoutube::emisionTerminada()
{
	alAire_ = false;
	mirarEnVivo_.stop();
}

// Hasta ver el directo en vivo con su título y miniatura, un rato.
void CanalYoutube::seguirMirando()
{
	if (!alAire_ || mirarEnVivo_.isActive() || trabajando_)
		return;
	const bool puesto = puesta_.enVivo() && enVivo_.isEmpty() && titulo_.estado == PasoCanal::Estado::Hecho &&
						miniatura_.estado == PasoCanal::Estado::Hecho;
	if (!puesto && miradas_ < miradasEnVivo)
		mirarEnVivo_.start(esperaEnVivoMs);
}

QString CanalYoutube::enlace() const
{
	const auto o = horario();
	if (!o || o->clave() != emitido_)
		return {};
	const QString id = recuerdos_.value(emitido_).transmision;
	return id.isEmpty() ? QString() : u"https://youtu.be/"_s + id;
}

bool CanalYoutube::deOtroHorario(const QString &id) const
{
	for (auto it = recuerdos_.constBegin(); it != recuerdos_.constEnd(); ++it)
		if (it.key() != enCurso_.clave() && it.value().transmision == id)
			return true;
	return false;
}

void CanalYoutube::cambiarEnVivo()
{
	if (enVivo_.isEmpty())
		return;
	enVivoPermitido_ = enVivo_;
	revisar();
}
