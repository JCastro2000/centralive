#include "herramientas.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QProcess>
#include <QSaveFile>
#include <QTemporaryDir>

#include <windows.h>

using namespace Qt::StringLiterals;

std::optional<Publicado> leerPublicacion(const QByteArray &json, const QString &nombre)
{
	const QJsonObject o = QJsonDocument::fromJson(json).object();
	for (const QJsonValue &v : o[u"assets"_s].toArray()) {
		const QJsonObject a = v.toObject();
		if (a[u"name"_s].toString() != nombre)
			continue;
		Publicado p;
		p.version = o[u"tag_name"_s].toString();
		p.url = QUrl(a[u"browser_download_url"_s].toString());
		const QString suma = a[u"digest"_s].toString();
		if (suma.startsWith(u"sha256:"_s))
			p.sha256 = suma.mid(7).toLatin1().toLower();
		p.bytes = qint64(a[u"size"_s].toDouble());
		if (p.version.isEmpty() || !p.url.isValid() || p.sha256.size() != 64)
			return std::nullopt;
		return p;
	}
	return std::nullopt;
}

QByteArray sumaDe(const QByteArray &sumas, const QString &nombre)
{
	for (const QByteArray &linea : sumas.split('\n')) {
		const QList<QByteArray> partes = linea.simplified().split(' ');
		if (partes.size() == 2 && partes[1] == nombre.toUtf8() && partes[0].size() == 64)
			return partes[0].toLower();
	}
	return {};
}

Herramientas::Herramientas(const QString &carpeta) : carpeta_(carpeta) {}

QString Herramientas::ytdlp() const
{
	const QString ruta = carpeta_ + u"/yt-dlp.exe"_s;
	return QFileInfo::exists(ruta) ? ruta : QString();
}

QString Herramientas::deno() const
{
	const QString ruta = carpeta_ + u"/deno.exe"_s;
	return QFileInfo::exists(ruta) ? ruta : QString();
}

QString Herramientas::versionInstalada(const QString &cual) const
{
	QFile f(carpeta_ + u'/' + cual + u".version"_s);
	return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.read(64)).trimmed() : QString();
}

QList<Herramientas::Pieza> Herramientas::piezas()
{
	return {{u"yt-dlp"_s, u"yt-dlp/yt-dlp"_s, u"yt-dlp.exe"_s, u"yt-dlp.exe"_s, {}},
			{u"deno"_s, u"denoland/deno"_s, u"deno-x86_64-pc-windows-msvc.zip"_s, u"deno.exe"_s, {}}};
}

bool Herramientas::admitida(const QUrl &url) const
{
	// Solo GitHub por HTTPS; en las pruebas, el mismo equipo que hace de API.
	if (url.scheme() == api.scheme() && url.host() == api.host() && url.port() == api.port())
		return true;
	const QString h = url.host();
	return url.scheme() == u"https"_s &&
		   (h == u"github.com"_s || h == u"api.github.com"_s || h.endsWith(u".githubusercontent.com"_s));
}

void Herramientas::pedir(const QUrl &url, qint64 maximo,
						 const std::function<void(const QByteArray &, const QString &)> &listo)
{
	if (!admitida(url)) {
		listo({}, u"La dirección de descarga no es la de GitHub."_s);
		return;
	}
	QNetworkRequest peticion(url);
	peticion.setHeader(QNetworkRequest::UserAgentHeader, u"Transmision"_s);
	peticion.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::UserVerifiedRedirectPolicy);
	peticion.setTransferTimeout(60'000);
	QNetworkReply *r = red_.get(peticion);
	connect(r, &QNetworkReply::redirected, r, [this, r](const QUrl &destino) {
		if (admitida(destino))
			emit r->redirectAllowed();
		else
			r->abort();
	});
	connect(r, &QNetworkReply::downloadProgress, r, [r, maximo](qint64 bajado) {
		if (bajado > maximo)
			r->abort();
	});
	connect(r, &QNetworkReply::finished, this, [r, listo] {
		r->deleteLater();
		if (r->error() != QNetworkReply::NoError)
			listo({}, u"No se pudo conectar con GitHub. Revisa la conexión a internet."_s);
		else
			listo(r->readAll(), {});
	});
}

void Herramientas::consultar(int i, std::shared_ptr<QList<Pieza>> lista,
							 const std::function<void(const QString &)> &listo)
{
	if (i >= lista->size()) {
		listo({});
		return;
	}
	const Pieza &p = lista->at(i);
	pedir(api.resolved(QUrl(p.repositorio + u"/releases/latest"_s)), 5'000'000,
		  [this, i, lista, listo](const QByteArray &datos, const QString &error) {
			  if (!error.isEmpty()) {
				  listo(error);
				  return;
			  }
			  Pieza &p = (*lista)[i];
			  p.nuevo = leerPublicacion(datos, p.archivo);
			  if (!p.nuevo) {
				  listo(u"GitHub no contestó como se esperaba al buscar %1."_s.arg(p.nombre));
				  return;
			  }
			  consultar(i + 1, lista, listo);
		  });
}

void Herramientas::revisar(const std::function<void(const QString &, const QString &)> &listo)
{
	if (enMarcha_)
		return;
	enMarcha_ = true;
	auto lista = std::make_shared<QList<Pieza>>(piezas());
	consultar(0, lista, [this, lista, listo](const QString &error) {
		enMarcha_ = false;
		QStringList nuevas;
		if (error.isEmpty())
			for (const Pieza &p : std::as_const(*lista))
				if (p.nuevo->version != versionInstalada(p.nombre))
					nuevas.append(u"%1 %2"_s.arg(p.nombre, p.nuevo->version));
		listo(nuevas.join(u", "_s), error);
	});
}

void Herramientas::instalar(const std::function<void(const QString &)> &avance,
							const std::function<void(const QString &)> &listo)
{
	if (enMarcha_) {
		listo(u"Ya se está instalando."_s);
		return;
	}
	if (ocupado && ocupado()) {
		listo(u"No se actualiza mientras se transmite, se graba o se descarga algo."_s);
		return;
	}
	enMarcha_ = true;
	const auto fin = [this, listo](const QString &error) {
		enMarcha_ = false;
		listo(error);
	};
	auto lista = std::make_shared<QList<Pieza>>(piezas());
	avance(u"Buscando las versiones nuevas…"_s);
	consultar(0, lista, [this, lista, avance, fin](const QString &error) {
		if (!error.isEmpty())
			fin(error);
		else
			bajar(0, lista, avance, fin);
	});
}

void Herramientas::bajar(int i, std::shared_ptr<QList<Pieza>> lista,
						 const std::function<void(const QString &)> &avance,
						 const std::function<void(const QString &)> &listo)
{
	if (i >= lista->size()) {
		listo({});
		return;
	}
	const Pieza p = lista->at(i);
	if (p.nuevo->version == versionInstalada(p.nombre) && QFileInfo::exists(carpeta_ + u'/' + p.ejecutable)) {
		bajar(i + 1, lista, avance, listo);
		return;
	}
	avance(u"Descargando %1 %2 (%3 MB)…"_s.arg(p.nombre, p.nuevo->version).arg(p.nuevo->bytes / 1'000'000));
	const auto archivo = [this, i, lista, p, avance, listo](const QByteArray &suma) {
		pedir(p.nuevo->url, 250'000'000, [this, i, lista, p, suma, avance, listo](const QByteArray &datos,
																				  const QString &error) {
			if (!error.isEmpty()) {
				listo(error);
				return;
			}
			const QByteArray real = QCryptographicHash::hash(datos, QCryptographicHash::Sha256).toHex();
			if (real != p.nuevo->sha256 || (!suma.isEmpty() && real != suma)) {
				listo(u"La descarga de %1 no coincide con su comprobación (SHA-256): se descartó."_s.arg(p.nombre));
				return;
			}
			// Pudo empezar una transmisión mientras bajaba.
			if (ocupado && ocupado()) {
				listo(u"No se actualiza mientras se transmite, se graba o se descarga algo."_s);
				return;
			}
			if (const QString motivo = colocar(p, datos); !motivo.isEmpty()) {
				listo(motivo);
				return;
			}
			bajar(i + 1, lista, avance, listo);
		});
	};
	// yt-dlp publica además su lista de sumas: tienen que decir lo mismo.
	if (p.nombre != u"yt-dlp"_s) {
		archivo({});
		return;
	}
	QUrl sumas = p.nuevo->url;
	sumas.setPath(sumas.path().section(u'/', 0, -2) + u"/SHA2-256SUMS"_s);
	pedir(sumas, 100'000, [p, archivo, listo](const QByteArray &datos, const QString &error) {
		const QByteArray suma = sumaDe(datos, p.archivo);
		if (!error.isEmpty() || suma.isEmpty())
			listo(error.isEmpty() ? u"Falta la comprobación (SHA-256) de yt-dlp: no se instala."_s : error);
		else
			archivo(suma);
	});
}

QString Herramientas::colocar(const Pieza &p, const QByteArray &datos)
{
	const QString fallo = u"No se pudo guardar %1. Cierra lo que lo esté usando y vuelve a intentarlo."_s.arg(p.nombre);
	if (!QDir().mkpath(carpeta_))
		return fallo;
	QByteArray ejecutable = datos;
	if (p.archivo.endsWith(u".zip"_s)) {
		QTemporaryDir temporal(carpeta_ + u"/desempacar-XXXXXX"_s);
		QFile zip(temporal.filePath(u"descarga.zip"_s));
		if (!temporal.isValid() || !zip.open(QIODevice::WriteOnly) || zip.write(datos) != datos.size())
			return fallo;
		zip.close();
		// El «tar» de Windows abre los ZIP; se le pide solo ese archivo.
		QProcess tar;
		tar.setWorkingDirectory(temporal.path());
		tar.setCreateProcessArgumentsModifier(
			[](QProcess::CreateProcessArguments *a) { a->flags |= CREATE_NO_WINDOW; });
		tar.start(qEnvironmentVariable("SystemRoot", u"C:/Windows"_s) + u"/System32/tar.exe"_s,
				  {u"-xf"_s, u"descarga.zip"_s, p.ejecutable});
		if (!tar.waitForFinished(30'000) || tar.exitCode() != 0)
			return u"No se pudo abrir el archivo comprimido de %1."_s.arg(p.nombre);
		QFile sacado(temporal.filePath(p.ejecutable));
		if (!sacado.open(QIODevice::ReadOnly))
			return u"No se pudo abrir el archivo comprimido de %1."_s.arg(p.nombre);
		ejecutable = sacado.readAll();
	}
	// Entero o nada: si algo falla queda la versión de antes.
	QSaveFile destino(carpeta_ + u'/' + p.ejecutable);
	if (!destino.open(QIODevice::WriteOnly) || destino.write(ejecutable) != ejecutable.size() || !destino.commit())
		return fallo;
	QSaveFile version(carpeta_ + u'/' + p.nombre + u".version"_s);
	if (version.open(QIODevice::WriteOnly)) {
		version.write(p.nuevo->version.toUtf8());
		version.commit();
	}
	return {};
}
