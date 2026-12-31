#include "configuracion.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QUrl>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

// La única lista de campos: de aquí salen guardar, leer y restablecer.
template<class C, class F> void campos(C &c, F &&f)
{
	f("general", "grabarAlTransmitir", c.grabarAlTransmitir);
	f("general", "confirmarDetener", c.confirmarDetener);
	f("general", "avisarDisco", c.avisarDisco);
	f("general", "confirmarDetenerGrabacion", c.confirmarDetenerGrabacion);
	f("general", "prioridad", c.prioridad);
	f("general", "navegadorAcelerado", c.navegadorAcelerado);
	f("general", "camaraSalida", c.camaraSalida);
	f("emision", "servicio", c.servicio);
	f("emision", "servidor", c.servidor);
	f("emision", "usuario", c.usuario);
	f("emision", "reconectar", c.reconectar);
	f("emision", "reintentos", c.reintentos);
	f("emision", "esperaReintentoS", c.esperaReintentoS);
	f("emision", "retrasoS", c.retrasoS);
	f("emision", "tasaDinamica", c.tasaDinamica);
	f("emision", "optimizarRed", c.optimizarRed);
	f("emision", "ipLocal", c.ipLocal);
	f("codificacion", "codificador", c.codificador);
	f("codificacion", "ajustesCodificador", c.ajustesCodificador);
	f("codificacion", "audioKbps", c.audioKbps);
	f("codificacion", "escalaAncho", c.escalaAncho);
	f("codificacion", "escalaAlto", c.escalaAlto);
	f("codificacionGrabacion", "grabacionSimple", c.grabacionSimple);
	f("codificacionGrabacion", "calidad", c.calidad);
	f("codificacionGrabacion", "codificadorGrabacion", c.codificadorGrabacion);
	f("codificacionGrabacion", "ajustesGrabacion", c.ajustesGrabacion);
	f("codificacionGrabacion", "audioKbpsGrabacion", c.audioKbpsGrabacion);
	f("grabacion", "carpeta", c.carpeta);
	f("grabacion", "formato", c.formato);
	f("grabacion", "dividirMinutos", c.dividirMinutos);
	f("grabacion", "dividirMB", c.dividirMB);
	f("grabacion", "nombreArchivo", c.nombreArchivo);
	f("grabacion", "convertirAMp4", c.convertirAMp4);
	f("grabacion", "repeticionSegundos", c.repeticionSegundos);
	f("grabacion", "repeticionMB", c.repeticionMB);
	f("grabacion", "repeticionSola", c.repeticionSola);
	f("grabacion", "repeticionABoveda", c.repeticionABoveda);
	f("video", "baseAncho", c.baseAncho);
	f("video", "baseAlto", c.baseAlto);
	f("video", "salidaAncho", c.salidaAncho);
	f("video", "salidaAlto", c.salidaAlto);
	f("video", "cuadros", c.cuadros);
	f("video", "escalado", c.escalado);
	f("video", "formatoColor", c.formatoColor);
	f("video", "espacioColor", c.espacioColor);
	f("video", "rangoColor", c.rangoColor);
	f("audio", "frecuencia", c.frecuencia);
	f("audio", "canales", c.canales);
	f("audio", "escucha", c.escucha);
	f("audio", "salidaMesa", c.salidaMesa);
	f("audio", "umbralMesaDb", c.umbralMesaDb);
	f("transiciones", "transiciones", c.transiciones);
	f("salidas", "logos", c.logos);
	f("camara", "ptzIp", c.ptzIp);
	f("camara", "ptzPuerto", c.ptzPuerto);
	f("camara", "ptzTipo", c.ptzTipo);
	f("camara", "ptzVelocidad", c.ptzVelocidad);
	f("camara", "ptzWebcam", c.ptzWebcam);
	f("camara", "ptzEsperaS", c.ptzEsperaS);
	f("camara", "ptzAlternarGeneral", c.ptzAlternarGeneral);
	f("camara", "ptzAlternarPtz", c.ptzAlternarPtz);
	f("camara", "ptzPosiciones", c.ptzPosiciones);
	f("camara", "seguimiento", c.seguimiento);
	f("atajos", "atajos", c.atajos);
	f("audio", "ambiente", c.ambiente);
	f("midi", "midi", c.midi);
	f("mando", "mando", c.mando);
	f("actualizaciones", "actualizaciones", c.actualizaciones);
	f("himnos", "letras", c.letras);
}

void leer(const QJsonValue &v, bool &destino)
{
	if (v.isBool())
		destino = v.toBool();
}
void leer(const QJsonValue &v, int &destino)
{
	if (v.isDouble())
		destino = v.toInt(destino);
}
void leer(const QJsonValue &v, QString &destino)
{
	if (v.isString())
		destino = v.toString();
}
void leer(const QJsonValue &v, QJsonObject &destino)
{
	if (v.isObject())
		destino = v.toObject();
}

bool nombreValido(const QString &nombre)
{
	static const QRegularExpression prohibido(u"[\\\\/:*?\"<>|\\x00-\\x1f]"_s);
	return !nombre.trimmed().isEmpty() && nombre == nombre.trimmed() && !nombre.startsWith(u'.') &&
		   !nombre.contains(prohibido);
}

QString escribir(const QString &ruta, const Configuracion &c)
{
	QSaveFile archivo(ruta);
	if (!archivo.open(QIODevice::WriteOnly) || archivo.write(QJsonDocument(c.aJson()).toJson()) < 0 ||
		!archivo.commit())
		return u"No se pudo escribir «%1»: %2"_s.arg(QDir::toNativeSeparators(ruta), archivo.errorString());
	return {};
}

// Falso si no se puede leer o no es un perfil.
bool leerPerfil(const QString &ruta, Configuracion &c)
{
	QFile archivo(ruta);
	if (!archivo.open(QIODevice::ReadOnly))
		return false;
	const QJsonObject objeto = QJsonDocument::fromJson(archivo.readAll()).object();
	if (!objeto.contains(u"baseAncho"_s))
		return false;
	c = Configuracion::deJson(objeto);
	return true;
}

// Cambia de nombre el archivo dañado para que nada lo pise. Falso si no se pudo.
bool apartar(const QString &ruta)
{
	const QString marca = QDateTime::currentDateTime().toString(u"yyyyMMdd-HHmmss-zzz"_s);
	return QFile::rename(ruta, ruta + u".danado-"_s + marca);
}

} // namespace

QJsonObject Configuracion::aJson() const
{
	QJsonObject todo;
	campos(*this, [&todo](const char *, const char *nombre, const auto &valor) {
		todo[QLatin1StringView(nombre)] = valor;
	});
	return todo;
}

Configuracion Configuracion::deJson(const QJsonObject &objeto)
{
	Configuracion c;
	campos(c, [&objeto](const char *, const char *nombre, auto &valor) {
		leer(objeto.value(QLatin1StringView(nombre)), valor);
	});
	// Valores que dejarían el programa sin poder arrancar.
	const Configuracion d;
	const auto lado = [](int v, int si) { return v >= 32 && v <= 8192 ? v & ~1 : si; };
	c.baseAncho = lado(c.baseAncho, d.baseAncho);
	c.baseAlto = lado(c.baseAlto, d.baseAlto);
	c.salidaAncho = lado(c.salidaAncho, d.salidaAncho);
	c.salidaAlto = lado(c.salidaAlto, d.salidaAlto);
	if (c.cuadros < 1 || c.cuadros > 120)
		c.cuadros = d.cuadros;
	c.retrasoS = std::clamp(c.retrasoS, 0, 600);
	c.repeticionSegundos = std::clamp(c.repeticionSegundos, 5, 600);
	c.repeticionMB = std::clamp(c.repeticionMB, 64, 8192);
	// Ni rutas ni signos que Windows no admita.
	static const QRegularExpression prohibido(u"[\\\\/:*?\"<>|\\x00-\\x1f]"_s);
	if (c.nombreArchivo.trimmed().isEmpty() || c.nombreArchivo.size() > 120 || c.nombreArchivo.contains(prohibido))
		c.nombreArchivo = d.nombreArchivo;
	if (c.ptzPuerto < 1 || c.ptzPuerto > 65535)
		c.ptzPuerto = d.ptzPuerto;
	c.ptzVelocidad = std::clamp(c.ptzVelocidad, 1, 24);
	c.ptzEsperaS = std::clamp(c.ptzEsperaS, 1, 60);
	return c;
}

void Configuracion::restablecer(const QString &seccion)
{
	const Configuracion d;
	const QJsonObject predeterminado = d.aJson();
	campos(*this, [&](const char *s, const char *nombre, auto &valor) {
		if (seccion == QLatin1StringView(s))
			leer(predeterminado.value(QLatin1StringView(nombre)), valor);
	});
}

QStringList Configuracion::secciones()
{
	QStringList lista;
	Configuracion c;
	campos(c, [&lista](const char *s, const char *, auto &) {
		if (!lista.contains(QLatin1StringView(s)))
			lista.append(QString::fromLatin1(s));
	});
	return lista;
}

DestinoEmision destinoDe(const Configuracion &c, const QString &clave)
{
	DestinoEmision d;
	d.clave = clave;
	if (c.servicio != u"personalizado"_s) {
		d.protocolo = u"RTMPS"_s;
		d.servidor = u"rtmps://a.rtmps.youtube.com:443/live2"_s;
		return d;
	}
	d.servidor = c.servidor.trimmed();
	d.usuario = c.usuario;
	const QString esquema = QUrl(d.servidor).scheme().toLower();
	if (!QUrl(d.servidor).host().isEmpty() && (esquema == u"rtmp"_s || esquema == u"rtmps"_s || esquema == u"srt"_s))
		d.protocolo = esquema.toUpper();
	return d;
}

Perfiles::Perfiles(const QString &carpeta) : carpeta_(carpeta)
{
	QDir().mkpath(carpeta_ + u"/perfiles"_s);
	const QSettings ajustes(carpeta_ + u"/ajustes.ini"_s, QSettings::IniFormat);
	activo_ = ajustes.value(u"perfil"_s).toString();
	if (!nombres().contains(activo_))
		activo_ = nombres().first();
}

QString Perfiles::base(const QString &nombre) const
{
	return carpeta_ + u"/perfiles/"_s + nombre;
}

QStringList Perfiles::nombres() const
{
	QStringList lista;
	for (const QFileInfo &f : QDir(carpeta_ + u"/perfiles"_s).entryInfoList({u"*.json"_s}, QDir::Files, QDir::Name))
		lista.append(f.completeBaseName());
	if (lista.isEmpty())
		lista.append(u"Predeterminado"_s);
	return lista;
}

bool Perfiles::cambiar(const QString &nombre)
{
	if (!nombres().contains(nombre))
		return false;
	activo_ = nombre;
	QSettings(carpeta_ + u"/ajustes.ini"_s, QSettings::IniFormat).setValue(u"perfil"_s, nombre);
	return true;
}

Configuracion Perfiles::cargar(QString *aviso) const
{
	const QString ruta = base(activo_) + u".json"_s;
	Configuracion c;
	if (!QFile::exists(ruta))
		return c;
	if (leerPerfil(ruta, c)) {
		escribir(ruta + u".bueno"_s, c);
		return c;
	}
	const bool habiaBueno = leerPerfil(ruta + u".bueno"_s, c);
	const bool apartado = apartar(ruta);
	// Sin el archivo, el perfil desaparecería de la lista.
	if (apartado)
		escribir(ruta, c);
	if (aviso)
		*aviso = u"El perfil «%1» está dañado o no se puede leer. %2 %3"_s.arg(
			activo_,
			habiaBueno ? u"Se usa la última versión buena."_s : u"Se usan los valores predeterminados."_s,
			apartado ? u"El archivo dañado se guardó aparte, en la carpeta de perfiles."_s
					 : u"No se ha modificado."_s);
	return c;
}

QString Perfiles::guardar(const Configuracion &configuracion) const
{
	const QString ruta = base(activo_) + u".json"_s;
	Configuracion anterior;
	if (QFile::exists(ruta) && !leerPerfil(ruta, anterior) && !apartar(ruta))
		return u"No se guarda: el archivo del perfil está dañado y no se puede apartar."_s;
	const QString motivo = escribir(ruta, configuracion);
	if (motivo.isEmpty())
		escribir(ruta + u".bueno"_s, configuracion);
	return motivo;
}

QString Perfiles::crear(const QString &nombre, const Configuracion &configuracion)
{
	if (!nombreValido(nombre))
		return u"Ese nombre no sirve para un perfil."_s;
	if (nombres().contains(nombre, Qt::CaseInsensitive))
		return u"Ya hay un perfil con ese nombre."_s;
	// El que todavía no se ha guardado nunca no debe desaparecer de la lista.
	if (!QFile::exists(base(activo_) + u".json"_s))
		if (const QString motivo = guardar(cargar()); !motivo.isEmpty())
			return motivo;
	if (const QString motivo = escribir(base(nombre) + u".json"_s, configuracion); !motivo.isEmpty())
		return motivo;
	cambiar(nombre);
	return {};
}

QString Perfiles::quitar(const QString &nombre)
{
	if (!nombres().contains(nombre) || nombres().size() < 2)
		return u"Tiene que quedar al menos un perfil."_s;
	if (!QFile::remove(base(nombre) + u".json"_s))
		return u"No se pudo quitar el perfil."_s;
	QFile::remove(base(nombre) + u".clave"_s);
	QFile::remove(base(nombre) + u".json.bueno"_s);
	if (activo_ == nombre)
		cambiar(nombres().first());
	return {};
}

QString Perfiles::exportar(const QString &ruta) const
{
	return escribir(ruta, cargar());
}

QString Perfiles::importar(const QString &ruta)
{
	QFile archivo(ruta);
	if (!archivo.open(QIODevice::ReadOnly))
		return u"No se pudo leer el archivo."_s;
	const QJsonDocument documento = QJsonDocument::fromJson(archivo.readAll());
	if (!documento.isObject() || !documento.object().contains(u"baseAncho"_s))
		return u"El archivo no es un perfil de configuración."_s;
	const QString inicial = QFileInfo(ruta).completeBaseName();
	QString nombre = inicial;
	for (int i = 2; nombres().contains(nombre, Qt::CaseInsensitive); ++i)
		nombre = u"%1 (%2)"_s.arg(inicial).arg(i);
	return crear(nombre, Configuracion::deJson(documento.object()));
}
