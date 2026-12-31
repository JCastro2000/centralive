#include "anteriores.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>

using namespace Qt::StringLiterals;

namespace {

// Lo único que puede haber antes en la carpeta nueva: lo deja el instalador.
const QString delInstalador = u"actualizaciones"_s;

// Cambia la carpeta anterior por la nueva dentro de un texto, con las dos barras.
class Rutas {
public:
	Rutas(const QString &anterior, const QString &nueva) : nueva_(QDir::fromNativeSeparators(nueva))
	{
		QStringList partes = QDir::fromNativeSeparators(anterior).split(u'/');
		for (QString &parte : partes)
			parte = QRegularExpression::escape(parte);
		forma_ = QRegularExpression(partes.join(u"[/\\\\]"_s) + u"(?=$|[/\\\\])"_s,
									QRegularExpression::CaseInsensitiveOption);
	}

	bool cambiar(QString &texto) const
	{
		const QRegularExpressionMatch hallada = forma_.match(texto);
		if (!hallada.hasMatch())
			return false;
		QString nueva = nueva_;
		if (hallada.captured().contains(u'\\'))
			nueva.replace(u'/', u'\\');
		texto.replace(hallada.capturedStart(), hallada.capturedLength(), nueva);
		return true;
	}

	bool cambiar(QJsonValue &valor) const
	{
		bool cambiado = false;
		if (valor.isString()) {
			QString texto = valor.toString();
			if ((cambiado = cambiar(texto)))
				valor = texto;
		} else if (valor.isArray()) {
			QJsonArray lista = valor.toArray();
			for (qsizetype i = 0; i < lista.size(); ++i) {
				QJsonValue uno = lista.at(i);
				if (cambiar(uno)) {
					lista.replace(i, uno);
					cambiado = true;
				}
			}
			if (cambiado)
				valor = lista;
		} else if (valor.isObject()) {
			const QJsonObject antes = valor.toObject();
			QJsonObject despues;
			for (auto it = antes.begin(); it != antes.end(); ++it) {
				QString nombre = it.key();
				QJsonValue uno = it.value();
				cambiado |= cambiar(nombre);
				cambiado |= cambiar(uno);
				despues.insert(nombre, uno);
			}
			if (cambiado)
				valor = despues;
		}
		return cambiado;
	}

private:
	QString nueva_;
	QRegularExpression forma_;
};

bool copiar(const QString &desde, const QString &hacia, const QString &relativa, QString *motivo)
{
	const QDir origen(relativa.isEmpty() ? desde : desde + u'/' + relativa);
	if (!origen.isReadable() || !QDir().mkpath(relativa.isEmpty() ? hacia : hacia + u'/' + relativa)) {
		*motivo = QDir::toNativeSeparators(origen.path());
		return false;
	}
	for (const QFileInfo &f : origen.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System |
												   QDir::NoDotAndDotDot)) {
		const QString aqui = relativa.isEmpty() ? f.fileName() : relativa + u'/' + f.fileName();
		// Los enlaces a otros sitios no se siguen; el cerrojo es del programa que esté abierto.
		if (f.isSymLink() || f.isJunction() || f.fileName() == u"en uso.bloqueo"_s)
			continue;
		if (f.isDir()) {
			if (!copiar(desde, hacia, aqui, motivo))
				return false;
			continue;
		}
		const QString destino = hacia + u'/' + aqui;
		QFile::remove(destino);
		// La caché de los módulos se vuelve a crear sola: no detiene nada.
		if (!QFile::copy(f.filePath(), destino) && !aqui.startsWith(u"modulos/"_s)) {
			*motivo = QDir::toNativeSeparators(f.filePath());
			return false;
		}
	}
	return true;
}

bool cambiarRutas(const QString &carpeta, const Rutas &rutas)
{
	QDirIterator it(carpeta, {u"*.json"_s, u"*.ini"_s}, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString ruta = it.next();
		if (ruta.startsWith(carpeta + u"/modulos/"_s) || ruta.startsWith(carpeta + u"/herramientas/"_s))
			continue;
		if (ruta.endsWith(u".ini"_s, Qt::CaseInsensitive)) {
			QSettings ajustes(ruta, QSettings::IniFormat);
			for (const QString &clave : ajustes.allKeys()) {
				const QVariant valor = ajustes.value(clave);
				if (valor.typeId() == QMetaType::QString) {
					QString texto = valor.toString();
					if (rutas.cambiar(texto))
						ajustes.setValue(clave, texto);
				} else if (valor.typeId() == QMetaType::QStringList) {
					QStringList lista = valor.toStringList();
					bool cambiado = false;
					for (QString &texto : lista)
						cambiado |= rutas.cambiar(texto);
					if (cambiado)
						ajustes.setValue(clave, lista);
				}
			}
			ajustes.sync();
			if (ajustes.status() != QSettings::NoError)
				return false;
			continue;
		}
		QFile archivo(ruta);
		if (!archivo.open(QIODevice::ReadOnly))
			return false;
		const QJsonDocument documento = QJsonDocument::fromJson(archivo.readAll());
		archivo.close();
		// Uno que no se entiende queda como estaba.
		if (documento.isNull())
			continue;
		QJsonValue valor = documento.isArray() ? QJsonValue(documento.array()) : QJsonValue(documento.object());
		if (!rutas.cambiar(valor))
			continue;
		const QByteArray datos =
			(valor.isArray() ? QJsonDocument(valor.toArray()) : QJsonDocument(valor.toObject())).toJson();
		QSaveFile salida(ruta);
		if (!salida.open(QIODevice::WriteOnly) || salida.write(datos) != datos.size() || !salida.commit())
			return false;
	}
	return true;
}

} // namespace

namespace Anteriores {

bool hacenFalta(const QString &nueva, const QString &anterior)
{
	if (!QFileInfo(anterior).isDir())
		return false;
	const QStringList hay =
		QDir(nueva).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
	return hay.isEmpty() || hay == QStringList{delInstalador};
}

QString traer(const QString &nueva, const QString &anterior)
{
	if (!hacenFalta(nueva, anterior))
		return {};
	const QString destino = QDir::cleanPath(QDir(nueva).absolutePath());
	const QString origen = QDir::cleanPath(QDir(anterior).absolutePath());
	const QString temporal = destino + u".copiando"_s;
	// Lo que quedó de una vez que se cortó.
	if (QFileInfo::exists(temporal) && !QDir(temporal).removeRecursively())
		return u"No se pudo borrar %1."_s.arg(QDir::toNativeSeparators(temporal));

	QString motivo;
	bool bien = copiar(origen, temporal, {}, &motivo);
	if (bien && QFileInfo(destino + u'/' + delInstalador).isDir())
		bien = copiar(destino, temporal, delInstalador, &motivo);
	if (bien && !cambiarRutas(temporal, Rutas(origen, destino))) {
		bien = false;
		motivo = QDir::toNativeSeparators(temporal);
	}
	if (bien) {
		if (QFileInfo::exists(destino))
			QDir(destino).removeRecursively();
		bien = QDir().rename(temporal, destino);
		motivo = QDir::toNativeSeparators(destino);
	}
	if (bien)
		return {};
	QDir(temporal).removeRecursively();
	return u"No se pudo copiar %1."_s.arg(motivo);
}

} // namespace Anteriores
