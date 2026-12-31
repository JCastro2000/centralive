// La copia de los ajustes del nombre anterior. Todo en carpetas temporales.
#include "comun.h"
#include "anteriores.h"

#include <QDirIterator>
#include <QSettings>

namespace {

void ponerArchivo(const QString &ruta, const QByteArray &datos)
{
	QDir().mkpath(QFileInfo(ruta).absolutePath());
	QFile f(ruta);
	COMPROBAR(f.open(QIODevice::WriteOnly) && f.write(datos) == datos.size());
}

QByteArray leerArchivo(const QString &ruta)
{
	QFile f(ruta);
	return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// Cada archivo de una carpeta con su contenido, para ver que no cambió.
QMap<QString, QByteArray> foto(const QString &carpeta)
{
	QMap<QString, QByteArray> todo;
	QDirIterator it(carpeta, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString ruta = it.next();
		todo.insert(ruta.mid(carpeta.size()), leerArchivo(ruta));
	}
	return todo;
}

} // namespace

void probarAnteriores()
{
	QTemporaryDir base;
	// Con tilde, como puede ser el nombre de una persona.
	const QString vieja = base.path() + u"/José/Transmision"_s, nueva = base.path() + u"/José/Centralive"_s;

	// Sin carpeta anterior no se crea nada.
	COMPROBAR(!Anteriores::hacenFalta(nueva, vieja) && Anteriores::traer(nueva, vieja).isEmpty());
	COMPROBAR(!QFileInfo::exists(nueva));

	const QString proyecto = vieja + u"/culto.json"_s;
	const QString fuera = base.path() + u"/José/TransmisionExtra/a.png"_s;
	QString nativa = vieja + u"/recibidos/foto.jpg"_s;
	nativa.replace(u'/', u'\\');
	QJsonObject datos{{u"dentro"_s, vieja + u"/recibidos/foto.jpg"_s},
					  {u"nativa"_s, nativa},
					  {u"fuera"_s, fuera},
					  {u"lista"_s, QJsonArray{vieja.toUpper() + u"/x.mp4"_s, 3}},
					  {u"mapa"_s, QJsonObject{{vieja + u"/y.png"_s, u"y.png"_s}}},
					  {u"clave"_s, u"AQAAANCM+/=="_s}};
	ponerArchivo(proyecto, QJsonDocument(datos).toJson());
	ponerArchivo(vieja + u"/copias/culto.json.000001.json"_s, QJsonDocument(datos).toJson());
	ponerArchivo(vieja + u"/youtube.clave"_s, QByteArray("\x01\x00\xff cifrado", 12));
	ponerArchivo(vieja + u"/roto.json"_s, "esto no es JSON " + vieja.toUtf8());
	ponerArchivo(vieja + u"/en uso.bloqueo"_s, "1");
	{
		QSettings a(vieja + u"/ajustes.ini"_s, QSettings::IniFormat);
		a.setValue(u"ultimo"_s, proyecto);
		a.setValue(u"recientes"_s, QStringList{proyecto, fuera});
		a.setValue(u"geometria"_s, QByteArray("\x00\x01\x02", 3));
	}
	const QMap<QString, QByteArray> antes = foto(vieja);

	// Lo que quedó de una copia cortada, y el instalador ya dejó su copia en la nueva.
	ponerArchivo(nueva + u".copiando/basura.txt"_s, "a medias");
	ponerArchivo(nueva + u"/actualizaciones/Centralive-0.5.0-instalador.exe"_s, "instalador");
	COMPROBAR(Anteriores::hacenFalta(nueva, vieja));
	COMPROBAR(Anteriores::traer(nueva, vieja).isEmpty());
	COMPROBAR(foto(vieja) == antes);
	COMPROBAR(!QFileInfo::exists(nueva + u".copiando"_s) && !QFileInfo::exists(nueva + u"/basura.txt"_s));
	COMPROBAR(!QFileInfo::exists(nueva + u"/en uso.bloqueo"_s));
	COMPROBAR(leerArchivo(nueva + u"/actualizaciones/Centralive-0.5.0-instalador.exe"_s) == "instalador");
	COMPROBAR(leerArchivo(nueva + u"/youtube.clave"_s) == leerArchivo(vieja + u"/youtube.clave"_s));
	COMPROBAR(leerArchivo(nueva + u"/roto.json"_s) == leerArchivo(vieja + u"/roto.json"_s));

	for (const QString &ruta : {u"/culto.json"_s, u"/copias/culto.json.000001.json"_s}) {
		const QJsonObject o = QJsonDocument::fromJson(leerArchivo(nueva + ruta)).object();
		QString esperada = nueva + u"/recibidos/foto.jpg"_s;
		COMPROBAR(o[u"dentro"_s].toString() == esperada);
		COMPROBAR(o[u"nativa"_s].toString() == esperada.replace(u'/', u'\\'));
		COMPROBAR(o[u"fuera"_s].toString() == fuera);
		COMPROBAR(o[u"lista"_s].toArray().first().toString() == nueva + u"/x.mp4"_s);
		COMPROBAR(o[u"mapa"_s].toObject().keys() == QStringList{nueva + u"/y.png"_s});
		COMPROBAR(o[u"clave"_s].toString() == u"AQAAANCM+/=="_s);
	}
	const QSettings a(nueva + u"/ajustes.ini"_s, QSettings::IniFormat);
	COMPROBAR(a.value(u"ultimo"_s).toString() == nueva + u"/culto.json"_s);
	COMPROBAR(a.value(u"recientes"_s).toStringList() == (QStringList{nueva + u"/culto.json"_s, fuera}));
	COMPROBAR(a.value(u"geometria"_s).toByteArray() == QByteArray("\x00\x01\x02", 3));

	// Una sola vez: lo que se cambie después no se pisa.
	ponerArchivo(nueva + u"/culto.json"_s, "mío");
	COMPROBAR(!Anteriores::hacenFalta(nueva, vieja) && Anteriores::traer(nueva, vieja).isEmpty());
	COMPROBAR(leerArchivo(nueva + u"/culto.json"_s) == "mío");

	// Si algo no se puede copiar, no queda carpeta a medias.
	const QString otra = base.path() + u"/otra"_s;
	ponerArchivo(otra + u".copiando"_s, "un archivo con ese nombre");
	COMPROBAR(!Anteriores::traer(otra, vieja).isEmpty() && !QFileInfo::exists(otra));
}
