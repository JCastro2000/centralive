#include "actualizador.h"

#include "clave_actualizaciones.h"
#include "firma.h"

#include <QDir>
#include <QFile>
#include <QNetworkReply>
#include <QProcess>

using namespace Qt::StringLiterals;

namespace {

constexpr qint64 manifiestoMaximo = 64 * 1024;
const QString sinClave = QStringLiteral("Esta copia del programa no tiene la clave para comprobar actualizaciones.");

} // namespace

Actualizador::Actualizador(const QString &carpeta, const QString &version)
	: carpeta_(carpeta + u"/actualizaciones"_s), version_(version)
{
	clavePublica = clavePublicaActualizaciones;
	lanzar = [](const QString &programa, const QStringList &argumentos) {
		return QProcess::startDetached(programa, argumentos);
	};
}

Actualizador::~Actualizador()
{
	if (respuesta_) {
		respuesta_->disconnect(this);
		respuesta_->abort();
	}
}

void Actualizador::ponerDireccion(const QString &direccion)
{
	const QUrl url(direccion.trimmed(), QUrl::StrictMode);
	const QUrl nueva = direccionPermitida(url) ? url : QUrl();
	if (nueva == direccion_ && (nueva.isValid() || (direccion.trimmed().isEmpty() && estado_ == Estado::SinDireccion)))
		return;
	abortar({});
	direccion_ = nueva;
	manifiesto_ = {};
	if (!direccion.trimmed().isEmpty() && nueva.isEmpty())
		cambiar(Estado::Error, u"La dirección debe empezar por https://."_s);
	else
		cambiar(nueva.isEmpty() ? Estado::SinDireccion : Estado::Reposo);
}

QString Actualizador::texto() const
{
	if (!pendiente_.isEmpty())
		return u"La versión %1 se instalará al cerrar el programa."_s.arg(pendiente());
	switch (estado_) {
	case Estado::SinDireccion:
		return u"No se ha indicado dónde buscar versiones nuevas."_s;
	case Estado::Reposo:
		return u"Versión instalada: %1."_s.arg(version_);
	case Estado::Buscando:
		return u"Buscando…"_s;
	case Estado::AlDia:
		return u"Tienes la versión más nueva (%1)."_s.arg(version_);
	case Estado::Disponible:
		return u"Hay una versión nueva: %1."_s.arg(manifiesto_.version);
	case Estado::Descargando:
		return u"Descargando la versión %1: %2 %"_s.arg(manifiesto_.version)
			.arg(manifiesto_.tamano ? recibidos_ * 100 / manifiesto_.tamano : 0);
	case Estado::Lista:
		return u"Lista para instalar."_s;
	case Estado::Error:
		break;
	}
	return detalle_;
}

void Actualizador::cambiar(Estado estado, const QString &detalle)
{
	estado_ = estado;
	detalle_ = detalle;
	if (alCambiar)
		alCambiar();
}

bool Actualizador::libre()
{
	if (!ocupado || !ocupado())
		return true;
	cambiar(Estado::Error, u"No se hace mientras se transmite o se graba."_s);
	return false;
}

QNetworkReply *Actualizador::pedir(const QUrl &url)
{
	QNetworkRequest peticion(url);
	// Nunca de una dirección segura a otra que no lo sea.
	peticion.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	peticion.setTransferTimeout(esperaMs);
	peticion.setHeader(QNetworkRequest::UserAgentHeader, u"Transmision/"_s + version_);
	peticion.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
	return red_.get(peticion);
}

void Actualizador::abortar(const QString &motivo)
{
	if (!respuesta_)
		return;
	motivoAborto_ = motivo;
	respuesta_->abort();
}

void Actualizador::buscar()
{
	if (!direccion_.isValid() || direccion_.isEmpty() || respuesta_ || !libre())
		return;
	if (clavePublica.isEmpty()) {
		cambiar(Estado::Error, sinClave);
		return;
	}
	manifiesto_ = {};
	motivoAborto_.clear();
	cambiar(Estado::Buscando);
	respuesta_ = pedir(direccion_);
	QNetworkReply *r = respuesta_;
	connect(r, &QNetworkReply::downloadProgress, this, [this](qint64 n) {
		if (n > manifiestoMaximo)
			abortar(u"La información de la versión no se entiende."_s);
	});
	connect(r, &QNetworkReply::finished, this, [this, r] { recibido(r); });
}

bool Actualizador::consultaFallida(QNetworkReply *r)
{
	r->deleteLater();
	respuesta_ = nullptr;
	if (r->error() == QNetworkReply::NoError)
		return false;
	cambiar(Estado::Error, motivoAborto_.isEmpty() ? u"No se pudo consultar. Revisa la conexión a internet."_s
												   : motivoAborto_);
	return true;
}

// Primero llega version.json y después su firma, «version.json.firma».
void Actualizador::recibido(QNetworkReply *r)
{
	if (consultaFallida(r))
		return;
	const QByteArray datos = r->read(manifiestoMaximo);
	QUrl firma = direccion_;
	firma.setPath(firma.path() + u".firma"_s);
	respuesta_ = pedir(firma);
	QNetworkReply *f = respuesta_;
	connect(f, &QNetworkReply::downloadProgress, this, [this](qint64 n) {
		if (n > manifiestoMaximo)
			abortar(u"La firma de la versión no vale."_s);
	});
	connect(f, &QNetworkReply::finished, this, [this, f, datos] { firmado(f, datos); });
}

void Actualizador::firmado(QNetworkReply *r, const QByteArray &datos)
{
	if (consultaFallida(r))
		return;
	if (!firmaValida(datos, r->read(manifiestoMaximo), clavePublica)) {
		cambiar(Estado::Error, u"La versión publicada no está firmada como debe. No se descarga."_s);
		return;
	}
	QString motivo;
	const auto leido = Manifiesto::leer(datos, direccion_, &motivo);
	if (!leido) {
		cambiar(Estado::Error, motivo);
		return;
	}
	manifiesto_ = *leido;
	// Una más vieja nunca se ofrece.
	cambiar(compararVersiones(manifiesto_.version, version_) > 0 ? Estado::Disponible : Estado::AlDia);
}

QString Actualizador::ruta(const QString &version) const
{
	return carpeta_ + u'/' + nombreDeInstalador(version);
}

void Actualizador::descargar()
{
	if (respuesta_ || manifiesto_.version.isEmpty() || compararVersiones(manifiesto_.version, version_) <= 0 || !libre())
		return;
	QDir().mkpath(carpeta_);
	const QString destino = ruta(manifiesto_.version);
	// QSaveFile: hasta que no esté entero y comprobado no hay ningún instalador con ese nombre.
	archivo_ = std::make_unique<QSaveFile>(destino);
	if (!archivo_->open(QIODevice::WriteOnly)) {
		archivo_.reset();
		cambiar(Estado::Error, u"No se pudo escribir en el disco."_s);
		return;
	}
	recibidos_ = 0;
	motivoAborto_.clear();
	cambiar(Estado::Descargando);
	respuesta_ = pedir(manifiesto_.url);
	QNetworkReply *r = respuesta_;
	connect(r, &QNetworkReply::readyRead, this, [this, r] {
		const QByteArray trozo = r->readAll();
		recibidos_ += trozo.size();
		if (recibidos_ > manifiesto_.tamano)
			abortar(u"El archivo descargado no coincide con el publicado."_s);
		else if (ocupado && ocupado())
			abortar(u"Se detuvo la descarga porque se está transmitiendo o grabando."_s);
		else if (archivo_ && archivo_->write(trozo) != trozo.size())
			abortar(u"No se pudo escribir en el disco."_s);
		else if (alCambiar)
			alCambiar();
	});
	connect(r, &QNetworkReply::finished, this, [this, r] { terminarDescarga(r); });
}

void Actualizador::terminarDescarga(QNetworkReply *r)
{
	r->deleteLater();
	respuesta_ = nullptr;
	const std::unique_ptr<QSaveFile> archivo = std::move(archivo_);
	if (r->error() != QNetworkReply::NoError || !motivoAborto_.isEmpty() || recibidos_ != manifiesto_.tamano) {
		cambiar(Estado::Error, motivoAborto_.isEmpty() ? u"La descarga se cortó. Vuelve a intentarlo."_s
													   : motivoAborto_);
		return;
	}
	const QString destino = ruta(manifiesto_.version);
	if (!archivo->commit()) {
		cambiar(Estado::Error, u"No se pudo escribir en el disco."_s);
		return;
	}
	if (!archivoCoincide(destino, manifiesto_.sha256, manifiesto_.tamano)) {
		QFile::remove(destino);
		cambiar(Estado::Error, u"El archivo descargado está alterado y se borró."_s);
		return;
	}
	// La huella queda anotada para poder volver a esta versión más adelante.
	QSaveFile nota(destino + u".sha256"_s);
	if (nota.open(QIODevice::WriteOnly) && nota.write(manifiesto_.sha256) == manifiesto_.sha256.size())
		nota.commit();
	pendiente_ = destino;
	huellaPendiente_ = manifiesto_.sha256;
	limpiar();
	cambiar(Estado::Lista);
}

void Actualizador::revisar()
{
	if (respuesta_ && ocupado && ocupado())
		abortar(u"Se detuvo porque se está transmitiendo o grabando."_s);
}

QByteArray Actualizador::huellaAnotada(const QString &instalador) const
{
	QFile f(instalador + u".sha256"_s);
	return f.open(QIODevice::ReadOnly) ? f.read(128).trimmed().toLower() : QByteArray();
}

QString Actualizador::anterior() const
{
	QString mejor;
	for (const QString &nombre : QDir(carpeta_).entryList(QDir::Files)) {
		const QString v = versionDeInstalador(nombre);
		// Sin la huella anotada no hay con qué comprobarlo: no se ofrece.
		if (!v.isEmpty() && compararVersiones(v, version_) < 0 && !huellaAnotada(ruta(v)).isEmpty() &&
			(mejor.isEmpty() || compararVersiones(v, mejor) > 0))
			mejor = v;
	}
	return mejor;
}

// Se quedan la puesta, la anterior y las más nuevas.
void Actualizador::limpiar()
{
	const QString queda = anterior();
	for (const QString &nombre : QDir(carpeta_).entryList(QDir::Files)) {
		const QString v = versionDeInstalador(nombre);
		if (!v.isEmpty() && compararVersiones(v, version_) < 0 && v != queda) {
			QFile::remove(carpeta_ + u'/' + nombre);
			QFile::remove(carpeta_ + u'/' + nombre + u".sha256"_s);
		}
	}
}

QString Actualizador::volverAAnterior()
{
	if (ocupado && ocupado())
		return u"No se hace mientras se transmite o se graba."_s;
	if (clavePublica.isEmpty())
		return sinClave;
	const QString v = anterior();
	if (v.isEmpty())
		return u"No hay ninguna versión anterior guardada en este PC."_s;
	const QByteArray anotada = huellaAnotada(ruta(v));
	if (!archivoCoincide(ruta(v), anotada))
		return u"El instalador guardado de la versión %1 está alterado: no se usa."_s.arg(v);
	pendiente_ = ruta(v);
	huellaPendiente_ = anotada;
	cambiar(estado_, detalle_);
	return {};
}

void Actualizador::cancelarPendiente()
{
	pendiente_.clear();
	huellaPendiente_.clear();
	cambiar(direccion_.isEmpty() ? Estado::SinDireccion : Estado::Reposo);
}

bool Actualizador::instalarPendiente()
{
	if (pendiente_.isEmpty() || clavePublica.isEmpty() || (ocupado && ocupado()))
		return false;
	const QString instalador = std::exchange(pendiente_, {});
	if (!archivoCoincide(instalador, huellaPendiente_))
		return false;
	return lanzar(QDir::toNativeSeparators(instalador), {u"/SILENT"_s, u"/SUPPRESSMSGBOXES"_s, u"/NORESTART"_s});
}
