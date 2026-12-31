#include "recibidos.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

using namespace Qt::StringLiterals;

Recibidos::Recibidos(const QString &carpeta) : carpeta_(QDir::cleanPath(carpeta + u"/recibidos"_s))
{
	cargar();
}

std::optional<Recibido> Recibidos::buscar(const QUuid &id) const
{
	for (const Recibido &r : lista_)
		if (r.id == id)
			return r;
	return std::nullopt;
}

bool Recibidos::hayHueco() const
{
	if (lista_.size() >= maximo)
		return false;
	qint64 bytes = 0;
	for (const Recibido &r : lista_)
		if (!r.archivo.isEmpty())
			bytes += QFileInfo(r.archivo).size();
	return bytes < bytesMaximos;
}

bool Recibidos::esPropio(const QString &archivo) const
{
	const QFileInfo info(archivo);
	return QDir::cleanPath(info.absolutePath()).compare(carpeta_, Qt::CaseInsensitive) == 0;
}

QUuid Recibidos::agregar(Recibido r)
{
	if (lista_.size() >= maximo || (!r.archivo.isEmpty() && !esPropio(r.archivo)))
		return {};
	if (r.id.isNull())
		r.id = QUuid::createUuid();
	if (!r.cuando.isValid())
		r.cuando = QDateTime::currentDateTime();
	lista_.append(r);
	guardar();
	return r.id;
}

void Recibidos::aceptar(const QUuid &id)
{
	lista_.removeIf([&id](const Recibido &r) { return r.id == id; });
	guardar();
}

void Recibidos::descartar(const QUuid &id)
{
	if (const auto r = buscar(id); r && !r->archivo.isEmpty() && esPropio(r->archivo))
		QFile::remove(r->archivo);
	aceptar(id);
}

QString Recibidos::tituloLimpio(const QString &texto)
{
	QString limpio;
	for (const QChar c : texto.simplified())
		if (c.isPrint() && !u"<>:\"/\\|?*"_s.contains(c))
			limpio += c;
	return limpio.left(80).trimmed();
}

void Recibidos::cargar()
{
	QFile f(carpeta_ + u"/recibidos.json"_s);
	if (!f.open(QIODevice::ReadOnly))
		return;
	for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll()).array()) {
		const QJsonObject o = v.toObject();
		Recibido r;
		r.id = QUuid::fromString(o[u"id"_s].toString());
		const int tipo = o[u"tipo"_s].toInt();
		r.tipo = tipo == 1 ? Recibido::Tipo::Video : tipo == 2 ? Recibido::Tipo::Enlace : Recibido::Tipo::Foto;
		// Solo el nombre: un archivo cambiado a mano no señala fuera de la carpeta.
		const QString nombre = QFileInfo(o[u"archivo"_s].toString()).fileName();
		if (!nombre.isEmpty())
			r.archivo = carpeta_ + u'/' + nombre;
		r.enlace = o[u"enlace"_s].toString();
		r.titulo = o[u"titulo"_s].toString();
		r.quien = o[u"quien"_s].toString();
		r.cuando = QDateTime::fromString(o[u"cuando"_s].toString(), Qt::ISODate);
		const bool vale = r.tipo == Recibido::Tipo::Enlace ? !r.enlace.isEmpty() : QFileInfo::exists(r.archivo);
		if (!r.id.isNull() && vale && lista_.size() < maximo)
			lista_.append(r);
	}
}

void Recibidos::guardar() const
{
	QJsonArray a;
	for (const Recibido &r : lista_)
		a.append(QJsonObject{{u"id"_s, r.id.toString()},
							 {u"tipo"_s, int(r.tipo)},
							 {u"archivo"_s, QFileInfo(r.archivo).fileName()},
							 {u"enlace"_s, r.enlace},
							 {u"titulo"_s, r.titulo},
							 {u"quien"_s, r.quien},
							 {u"cuando"_s, r.cuando.toString(Qt::ISODate)}});
	QDir().mkpath(carpeta_);
	QSaveFile f(carpeta_ + u"/recibidos.json"_s);
	if (f.open(QIODevice::WriteOnly)) {
		f.write(QJsonDocument(a).toJson());
		f.commit();
	}
}
