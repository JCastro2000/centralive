#include "actualizacion.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

using namespace Qt::StringLiterals;

bool versionValida(const QString &version)
{
	static const QRegularExpression forma(u"^\\d{1,6}(\\.\\d{1,6}){0,3}$"_s);
	return forma.match(version).hasMatch();
}

int compararVersiones(const QString &a, const QString &b)
{
	const QStringList x = a.split(u'.'), y = b.split(u'.');
	for (qsizetype i = 0; i < std::max(x.size(), y.size()); ++i) {
		const int d = x.value(i).toInt() - y.value(i).toInt();
		if (d)
			return d < 0 ? -1 : 1;
	}
	return 0;
}

bool direccionPermitida(const QUrl &url)
{
	if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty())
		return false;
	if (url.scheme() == u"https"_s)
		return true;
	return url.scheme() == u"http"_s && (url.host() == u"127.0.0.1"_s || url.host() == u"localhost"_s);
}

std::optional<Manifiesto> Manifiesto::leer(const QByteArray &datos, const QUrl &base, QString *motivo)
{
	const auto mal = [motivo](const QString &que) {
		if (motivo)
			*motivo = que;
		return std::nullopt;
	};
	const QJsonObject o = QJsonDocument::fromJson(datos).object();
	Manifiesto m;
	m.version = o.value(u"version"_s).toString();
	if (!versionValida(m.version))
		return mal(u"La información de la versión no se entiende."_s);
	const QString direccion = o.value(u"url"_s).toString();
	m.url = base.resolved(QUrl(direccion));
	if (direccion.isEmpty() || !direccionPermitida(m.url))
		return mal(u"La descarga no usa una dirección segura."_s);
	m.sha256 = o.value(u"sha256"_s).toString().toLatin1().toLower();
	static const QRegularExpression hex(u"^[0-9a-f]{64}$"_s);
	if (!hex.match(QString::fromLatin1(m.sha256)).hasMatch())
		return mal(u"Falta la comprobación (SHA-256) del archivo."_s);
	m.tamano = o.value(u"tamano"_s).toInteger();
	if (m.tamano <= 0 || m.tamano > tamanoMaximo)
		return mal(u"El tamaño publicado no vale."_s);
	m.notas = o.value(u"notas"_s).toString().left(2000);
	return m;
}

QString nombreDeInstalador(const QString &version)
{
	return u"Transmision-%1-instalador.exe"_s.arg(version);
}

QString versionDeInstalador(const QString &nombre)
{
	static const QRegularExpression forma(u"^Transmision-([0-9.]+)-instalador\\.exe$"_s);
	const auto m = forma.match(nombre);
	return m.hasMatch() && versionValida(m.captured(1)) ? m.captured(1) : QString();
}

QByteArray sha256DeArchivo(const QString &ruta)
{
	QFile f(ruta);
	QCryptographicHash hash(QCryptographicHash::Sha256);
	if (!f.open(QIODevice::ReadOnly) || !hash.addData(&f))
		return {};
	return hash.result().toHex();
}

bool archivoCoincide(const QString &ruta, const QByteArray &sha256, qint64 tamano)
{
	return (!tamano || QFileInfo(ruta).size() == tamano) && !sha256.isEmpty() && sha256DeArchivo(ruta) == sha256;
}
