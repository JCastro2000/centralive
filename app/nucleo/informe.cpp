#include "informe.h"

#include <QDir>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace Informe {

QString limpiar(QString texto, const Privado &privado)
{
	const auto quitar = [&texto](const QString &que, const QString &por) {
		if (!que.isEmpty())
			texto.replace(que, por, Qt::CaseInsensitive);
	};
	// Primero las direcciones enteras: dentro pueden ir usuario y clave.
	static const QRegularExpression direccion(u"\\b[a-z][a-z0-9+.-]*://[^\\s\"'<>]+"_s,
											  QRegularExpression::CaseInsensitiveOption);
	texto.replace(direccion, u"<dirección>"_s);
	// La carpeta personal, escrita de todas las formas en que puede aparecer.
	const QString casa = QDir::fromNativeSeparators(privado.carpetaPersonal);
	if (casa.size() > 3)
		for (const QString &separador : {u"\\\\"_s, u"\\"_s, u"/"_s})
			quitar(QString(casa).replace(u"/"_s, separador), u"~"_s);
	static const QRegularExpression otra(u"\\b[a-z]:[\\\\/]+Users[\\\\/]+[^\\\\/\\s\"']+"_s,
										 QRegularExpression::CaseInsensitiveOption);
	texto.replace(otra, u"~"_s);
	// Los largos antes, para que un trozo no deje a medias otro que lo contiene.
	QStringList secretos = privado.secretos;
	std::ranges::sort(secretos, [](const QString &a, const QString &b) { return a.size() > b.size(); });
	for (const QString &s : std::as_const(secretos)) {
		// Uno de dos letras taparía medio informe y no dice nada de nadie.
		if (s.trimmed().size() < 3)
			continue;
		quitar(s, u"<oculto>"_s);
		quitar(QString::fromLatin1(QUrl::toPercentEncoding(s)), u"<oculto>"_s);
	}
	if (privado.usuario.size() >= 3)
		quitar(privado.usuario, u"<usuario>"_s);
	// Las direcciones de la red de casa o del templo.
	static const QRegularExpression ip(
		u"\\b(?:10|127|192\\.168|172\\.(?:1[6-9]|2\\d|3[01])|169\\.254)(?:\\.\\d{1,3}){2,3}(?::\\d+)?\\b"_s);
	texto.replace(ip, u"<ip>"_s);
	return texto;
}

namespace {

QString enBarras(const QString &ruta)
{
	static const QRegularExpression barras(u"[\\\\/]+"_s);
	QString r = ruta;
	return r.replace(barras, u"/"_s);
}

// Lo que hay entre comillas. Se toma desde la primera hasta la última de la línea: así un
// apóstrofo dentro de un nombre no deja nada a la vista.
QString sinComillas(QString linea, const QString &abre, const QString &cierra)
{
	const QRegularExpression entre(u"(?<![\\p{L}\\p{N}_])"_s + abre + u"(.*)"_s + cierra + u"(?![\\p{L}\\p{N}_])"_s);
	const QRegularExpressionMatch m = entre.match(linea);
	if (!m.hasMatch())
		return linea;
	QString queda = abre + u"<oculto>"_s + cierra;
	// El tipo de fuente que quede en medio sirve para soporte.
	static const QRegularExpression tipo(u"\\([a-z0-9]+(?:_[a-z0-9]+)+\\)"_s);
	for (auto it = tipo.globalMatch(m.captured(1)); it.hasNext();)
		queda += u' ' + it.next().captured();
	return linea.replace(m.capturedStart(), m.capturedLength(), queda);
}

QString lineaSinNombres(QString linea)
{
	// El nombre del dispositivo de sonido no es un nombre de fuente.
	static const QRegularExpression aparato(
		u"\\bDevice '[^']*(?:'[^']*)*?'(?= (?:\\[\\d+ Hz\\]|invalidated|Terminated|failed to start))"_s);
	QStringList aparatos;
	for (QRegularExpressionMatch m = aparato.match(linea); m.hasMatch(); m = aparato.match(linea)) {
		linea.replace(m.capturedStart(), m.capturedLength(), QChar(u'\x1') + QString::number(aparatos.size()));
		aparatos.append(m.captured());
	}
	linea = sinComillas(linea, u"'"_s, u"'"_s);
	linea = sinComillas(linea, u"\""_s, u"\""_s);
	linea = sinComillas(linea, u"«"_s, u"»"_s);
	// Lo que el motor escribe sin comillas: el nombre de la fuente y el título de una ventana.
	static const QRegularExpression fuente(u"\\(source: .*\\)"_s);
	linea.replace(fuente, u"(source: <oculto>)"_s);
	static const QRegularExpression delante(
		u"^.*: (?=(?:Could not initialize|Error decoding|DecodeDeviceId|data\\.GetDevice|ResolutionValid|"
		"Video format match|device\\.SetVideoConfig|Frame width|Video configuration))"_s);
	linea.replace(delante, u"<oculto>: "_s);
	static const QRegularExpression titulo(u"^(\\s*title: ).*$"_s);
	linea.replace(titulo, u"\\1<oculto>"_s);
	for (int i = 0; i < aparatos.size(); ++i)
		linea.replace(QChar(u'\x1') + QString::number(i), aparatos.at(i));
	return linea;
}

} // namespace

QString sinRutas(const QString &texto, const QString &carpetaPrograma)
{
	// Una letra de unidad o «\\\\equipo\\», y lo que siga en la línea.
	static const QRegularExpression ruta(
		u"(?:(?<![\\p{L}\\p{N}_])[A-Za-z]:[\\\\/]|(?<![:\\w\\\\/])(?:\\\\\\\\|//)[\\w.$?-]+[\\\\/])[^\"<>|\r\n]*"_s);
	static const QRegularExpression extension(
		u"\\.(mp4|mkv|mov|avi|webm|flv|ts|m4v|wmv|mp3|wav|flac|aac|m4a|ogg|png|jpe?g|gif|bmp|webp|tga|svg|"
		"pdf|pptx?|docx?|txt|json|ini|log|html?|ttf|otf|dll|exe)(?![\\p{L}\\p{N}])"_s,
		QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression codigo(u"(\\s*(?:\\(0x[0-9A-Fa-f]+\\)|:\\s*-?\\d+)\\s*)$"_s);
	const QString programa = enBarras(carpetaPrograma) + u'/';
	QString salida;
	qsizetype desde = 0;
	for (QRegularExpressionMatch m = ruta.match(texto); m.hasMatch(); m = ruta.match(texto, desde)) {
		salida += QStringView(texto).mid(desde, m.capturedStart() - desde);
		const QString hallada = m.captured();
		// Hasta la última extensión conocida: un nombre puede llevar puntos y espacios.
		qsizetype fin = 0;
		QString ext;
		for (auto it = extension.globalMatch(hallada); it.hasNext();) {
			const QRegularExpressionMatch e = it.next();
			fin = e.capturedEnd();
			ext = e.captured().toLower();
		}
		if (!fin) {
			const QRegularExpressionMatch c = codigo.match(hallada);
			fin = c.hasMatch() ? c.capturedStart() : hallada.size();
		}
		if (programa.size() > 4 && enBarras(hallada).startsWith(programa, Qt::CaseInsensitive))
			salida += hallada.left(fin);
		else
			salida += u"<ruta>"_s + ext;
		desde = m.capturedStart() + fin;
	}
	salida += QStringView(texto).mid(desde);
	return salida;
}

QString limpiarRegistro(const QString &registro, const Privado &privado, const QString &carpetaPrograma)
{
	QStringList lineas = registro.split(u'\n');
	static const QRegularExpression direccion(u"\\b[a-z][a-z0-9+.-]*://[^\\s\"'<>]+"_s,
											  QRegularExpression::CaseInsensitiveOption);
	for (QString &linea : lineas) {
		linea.replace(direccion, u"<dirección>"_s);
		linea = sinRutas(lineaSinNombres(linea), carpetaPrograma);
	}
	return limpiar(lineas.join(u'\n'), privado);
}

namespace {

quint32 crc32(const QByteArray &datos)
{
	quint32 c = 0xFFFFFFFFu;
	for (const char byte : datos) {
		c ^= quint8(byte);
		for (int i = 0; i < 8; ++i)
			c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
	}
	return ~c;
}

void poner16(QByteArray &en, quint32 v)
{
	en.append(char(v & 0xFF));
	en.append(char((v >> 8) & 0xFF));
}

void poner32(QByteArray &en, quint32 v)
{
	poner16(en, v & 0xFFFF);
	poner16(en, v >> 16);
}

} // namespace

QByteArray zip(const QList<Archivo> &archivos)
{
	QByteArray todo, indice;
	for (const Archivo &a : archivos) {
		const QByteArray nombre = a.nombre.toUtf8();
		// qCompress da un flujo zlib con el tamaño delante; el ZIP quiere solo lo de dentro.
		const QByteArray comprimido = a.datos.isEmpty() ? QByteArray() : qCompress(a.datos, 9);
		const bool deflate = !comprimido.isEmpty();
		const QByteArray cuerpo = deflate ? comprimido.mid(6, comprimido.size() - 10) : a.datos;
		const quint32 crc = crc32(a.datos);
		const quint32 donde = quint32(todo.size());
		// Lo común a la cabecera y al índice: versión, nombres en UTF-8, método, fecha.
		const auto comun = [&](QByteArray &en) {
			poner16(en, 20);
			poner16(en, 0x0800);
			poner16(en, deflate ? 8 : 0);
			poner16(en, 0);
			poner16(en, 0x21); // 1 de enero de 1980.
			poner32(en, crc);
			poner32(en, quint32(cuerpo.size()));
			poner32(en, quint32(a.datos.size()));
			poner16(en, quint32(nombre.size()));
			poner16(en, 0);
		};
		poner32(todo, 0x04034b50);
		comun(todo);
		todo += nombre + cuerpo;
		poner32(indice, 0x02014b50);
		poner16(indice, 20);
		comun(indice);
		poner16(indice, 0); // Comentario, disco y atributos.
		poner16(indice, 0);
		poner16(indice, 0);
		poner32(indice, 0);
		poner32(indice, donde);
		indice += nombre;
	}
	const quint32 donde = quint32(todo.size());
	todo += indice;
	poner32(todo, 0x06054b50);
	poner16(todo, 0);
	poner16(todo, 0);
	poner16(todo, quint32(archivos.size()));
	poner16(todo, quint32(archivos.size()));
	poner32(todo, quint32(indice.size()));
	poner32(todo, donde);
	poner16(todo, 0);
	return todo;
}

} // namespace Informe
