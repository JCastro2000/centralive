#include "biblia_sqlite.h"

#include <sqlite3.h>

#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QUrl>

#include <memory>

using namespace Qt::StringLiterals;

namespace {

constexpr qint64 maximoBytes = 200 * 1024 * 1024;
constexpr int maximoFilas = 40000;
constexpr int capituloMaximo = 200;
constexpr int versiculoMaximo = 250;
constexpr int largoMaximo = 8000;
constexpr qint64 maximoMs = 20000;

struct Cerrar {
	void operator()(sqlite3 *db) const { sqlite3_close(db); }
	void operator()(sqlite3_stmt *s) const { sqlite3_finalize(s); }
};
using Base = std::unique_ptr<sqlite3, Cerrar>;
using Consulta = std::unique_ptr<sqlite3_stmt, Cerrar>;

Base abrir(const QString &ruta, QElapsedTimer *reloj)
{
	// «immutable»: no crea diarios ni archivos al lado, ni espera a nadie.
	const QByteArray uri = QUrl::fromLocalFile(QFileInfo(ruta).absoluteFilePath()).toEncoded() + "?immutable=1";
	sqlite3 *db = nullptr;
	const int r = sqlite3_open_v2(uri.constData(), &db, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI, nullptr);
	Base base(db);
	if (r != SQLITE_OK)
		return nullptr;
	sqlite3_db_config(db, SQLITE_DBCONFIG_DEFENSIVE, 1, nullptr);
	sqlite3_db_config(db, SQLITE_DBCONFIG_TRUSTED_SCHEMA, 0, nullptr);
	sqlite3_db_config(db, SQLITE_DBCONFIG_ENABLE_TRIGGER, 0, nullptr);
	sqlite3_db_config(db, SQLITE_DBCONFIG_ENABLE_VIEW, 0, nullptr);
	sqlite3_limit(db, SQLITE_LIMIT_LENGTH, 1024 * 1024);
	sqlite3_limit(db, SQLITE_LIMIT_SQL_LENGTH, 4096);
	sqlite3_limit(db, SQLITE_LIMIT_ATTACHED, 0);
	sqlite3_limit(db, SQLITE_LIMIT_COLUMN, 100);
	sqlite3_set_authorizer(
		db,
		[](void *, int accion, const char *, const char *, const char *, const char *) {
			return accion == SQLITE_SELECT || accion == SQLITE_READ ? SQLITE_OK : SQLITE_DENY;
		},
		nullptr);
	sqlite3_progress_handler(
		db, 1000, [](void *t) { return static_cast<QElapsedTimer *>(t)->elapsed() > maximoMs ? 1 : 0; }, reloj);
	return base;
}

Consulta preparar(sqlite3 *db, const char *sql)
{
	sqlite3_stmt *s = nullptr;
	if (sqlite3_prepare_v2(db, sql, -1, &s, nullptr) != SQLITE_OK) {
		sqlite3_finalize(s);
		return nullptr;
	}
	return Consulta(s);
}

QString columna(sqlite3_stmt *s, int i)
{
	const void *datos = sqlite3_column_blob(s, i);
	const int largo = sqlite3_column_bytes(s, i);
	if (sqlite3_column_type(s, i) == SQLITE_BLOB || !datos)
		return {};
	return QString::fromUtf8(static_cast<const char *>(datos), std::min(largo, largoMaximo * 4));
}

// Solo tablas de verdad: ni vistas ni tablas virtuales.
bool hayTabla(sqlite3 *db, const char *nombre)
{
	const Consulta s = preparar(db, "SELECT type, sql FROM sqlite_master WHERE name = ?1 COLLATE NOCASE");
	if (!s)
		return false;
	sqlite3_bind_text(s.get(), 1, nombre, -1, SQLITE_STATIC);
	return sqlite3_step(s.get()) == SQLITE_ROW && columna(s.get(), 0) == u"table"_s &&
		   !columna(s.get(), 1).startsWith(u"CREATE VIRTUAL"_s, Qt::CaseInsensitive);
}

// MyBible numera los libros de diez en diez y deja sitio a los que no están en las
// Biblias protestantes.
int libroDeMyBible(int numero)
{
	static const int numeros[Libros::cuantos] = {
		10,  20,  30,  40,  50,  60,  70,  80,  90,  100, 110, 120, 130, 140, 150, 160, 190, 220, 230, 240, 250, 260,
		290, 300, 310, 330, 340, 350, 360, 370, 380, 390, 400, 410, 420, 430, 440, 450, 460, 470, 480, 490, 500, 510,
		520, 530, 540, 550, 560, 570, 580, 590, 600, 610, 620, 630, 640, 650, 660, 670, 680, 690, 700, 710, 720, 730};
	for (int i = 0; i < Libros::cuantos; ++i)
		if (numeros[i] == numero)
			return i + 1;
	return 0;
}

// Texto de un documento RTF de e-Sword: sin grupos ocultos ni superíndices.
QString sinRtf(const QString &rtf)
{
	static const char16_t altos[33] = u"€\u0081‚ƒ„…†‡ˆ‰Š‹Œ\u008DŽ\u008F\u0090‘’“”•–—˜™š›œ\u009DžŸ";
	struct Grupo {
		bool oculto = false;
		bool superindice = false;
	};
	QList<Grupo> pila{{}};
	QString texto;
	const auto poner = [&](QChar c) {
		if (!pila.last().oculto && !pila.last().superindice)
			texto += c;
	};
	const qsizetype n = rtf.size();
	for (qsizetype i = 0; i < n; ++i) {
		const QChar c = rtf.at(i);
		if (c == u'{') {
			if (pila.size() < 40)
				pila.append(pila.last());
		} else if (c == u'}') {
			if (pila.size() > 1)
				pila.removeLast();
		} else if (c == u'\r' || c == u'\n') {
			continue;
		} else if (c != u'\\' || i + 1 >= n) {
			poner(c);
		} else {
			const QChar d = rtf.at(++i);
			if (d == u'\'' && i + 2 < n) {
				bool bien = false;
				const int byte = QStringView(rtf).mid(i + 1, 2).toInt(&bien, 16);
				i += 2;
				if (bien)
					poner(byte >= 0x80 && byte < 0xA0 ? QChar(altos[byte - 0x80]) : QChar(byte));
			} else if (d == u'*') {
				pila.last().oculto = true;
			} else if (!d.isLetter()) {
				poner(d == u'~' ? QChar(u' ') : d);
			} else {
				qsizetype j = i;
				while (j < n && rtf.at(j).isLetter())
					++j;
				const QStringView palabra = QStringView(rtf).mid(i, j - i);
				qsizetype k = j;
				if (k < n && rtf.at(k) == u'-')
					++k;
				while (k < n && rtf.at(k).isDigit())
					++k;
				const int numero = QStringView(rtf).mid(j, k - j).toInt();
				if (k < n && rtf.at(k) == u' ')
					++k;
				i = k - 1;
				if (palabra == u"u") {
					poner(QChar(ushort(numero)));
					// Detrás va el signo para quien no entienda este.
					if (i + 4 < n && rtf.at(i + 1) == u'\\' && rtf.at(i + 2) == u'\'')
						i += 4;
					else if (i + 1 < n && rtf.at(i + 1) != u'\\' && rtf.at(i + 1) != u'{' && rtf.at(i + 1) != u'}')
						++i;
				} else if (palabra == u"super") {
					pila.last().superindice = true;
				} else if (palabra == u"nosupersub" || palabra == u"plain") {
					pila.last().superindice = false;
				} else if (palabra == u"par" || palabra == u"line" || palabra == u"tab" || palabra == u"cell") {
					poner(u' ');
				} else if (palabra == u"fonttbl" || palabra == u"colortbl" || palabra == u"stylesheet" ||
						   palabra == u"info" || palabra == u"footnote" || palabra == u"pict") {
					pila.last().oculto = true;
				}
			}
		}
	}
	return texto;
}

} // namespace

QString limpiarVersiculo(const QString &original)
{
	QString t = original.left(largoMaximo * 4);
	static const QRegularExpression esRtf(u"\\\\(['{}]|[a-z]+)"_s);
	if (t.contains(esRtf))
		t = sinRtf(t);
	using Re = QRegularExpression;
	// Con su contenido: Strong, morfología, notas, referencias y títulos.
	static const Re conContenido(
		u"<(S|m|n|f|h|sup|num|tvm)(\\s[^<>]*)?(?<!/)>.*?</\\1\\s*>|<RF[^<>]*>.*?<Rf>|<RX[^<>]*>(.*?<Rx>)?|<TS\\d?>.*?<Ts\\d?>"_s,
		Re::DotMatchesEverythingOption);
	t.remove(conContenido);
	// Las que separan.
	static const Re separa(u"<(br|pb|p|/p|div|/div|CM|CL|CI)(\\s[^<>]*)?/?>"_s);
	t.replace(separa, u" "_s);
	// Lo demás solo adorna: se queda el texto.
	static const Re etiqueta(u"<[/!]?[A-Za-z][^<>]{0,200}>"_s);
	t.remove(etiqueta);
	static const Re entidad(u"&(#x[0-9a-fA-F]{1,6}|#[0-9]{1,7}|amp|lt|gt|quot|apos|nbsp);"_s);
	qsizetype desde = 0;
	while (true) {
		const QRegularExpressionMatch m = entidad.match(t, desde);
		if (!m.hasMatch())
			break;
		const QString e = m.captured(1);
		QString por;
		if (e.startsWith(u'#')) {
			const bool hex = e.size() > 1 && e.at(1) == u'x';
			const uint codigo = e.mid(hex ? 2 : 1).toUInt(nullptr, hex ? 16 : 10);
			if (codigo && codigo < 0x110000 && !QChar::isSurrogate(codigo)) {
				const char32_t c = codigo;
				por = QString::fromUcs4(&c, 1);
			}
		} else {
			por = e == u"amp" ? u"&"_s
				  : e == u"lt" ? u"<"_s
				  : e == u"gt" ? u">"_s
				  : e == u"quot" ? u"\""_s
				  : e == u"apos" ? u"'"_s
								 : u" "_s;
		}
		t.replace(m.capturedStart(), m.capturedLength(), por);
		desde = m.capturedStart() + por.size();
	}
	// Quedan espacios sueltos antes del signo donde había una marca.
	static const Re antes(u"\\s+(?=[,.;:!?»)\\]])"_s);
	return t.simplified().remove(antes).left(largoMaximo);
}

bool esSqlite(const QString &ruta)
{
	QFile f(ruta);
	return f.open(QIODevice::ReadOnly) && f.read(16) == QByteArray("SQLite format 3\0", 16);
}

std::optional<Biblia> importarBibliaSqlite(const QString &ruta, QString *motivo)
{
	const QString archivo = QFileInfo(ruta).fileName();
	const auto fallo = [&](const QString &texto) {
		if (motivo)
			*motivo = u"«%1»: %2"_s.arg(archivo, texto);
		return std::optional<Biblia>();
	};
	if (QFileInfo(ruta).size() > maximoBytes)
		return fallo(u"Demasiado grande para ser una Biblia."_s);
	QElapsedTimer reloj;
	reloj.start();
	const Base db = abrir(ruta, &reloj);
	if (!db)
		return fallo(u"No se puede abrir."_s);

	const bool mybible = hayTabla(db.get(), "verses");
	if (!mybible && !hayTabla(db.get(), "Bible"))
		return fallo(u"No es una Biblia de MyBible, MySword o e-Sword (puede estar cifrada o ser otro módulo)."_s);
	const Consulta s = preparar(
		db.get(), mybible ? "SELECT book_number, chapter, verse, text FROM verses"
						  : "SELECT Book, Chapter, Verse, Scripture FROM Bible");
	if (!s)
		return fallo(u"Le faltan las columnas de una Biblia."_s);

	Biblia biblia;
	int filas = 0, cifradas = 0, r = 0;
	while ((r = sqlite3_step(s.get())) == SQLITE_ROW) {
		if (++filas > maximoFilas)
			return fallo(u"Tiene demasiados versículos para ser una Biblia."_s);
		const int numero = sqlite3_column_int(s.get(), 0);
		const int libro = mybible ? libroDeMyBible(numero) : numero >= 1 && numero <= Libros::cuantos ? numero : 0;
		const int capitulo = sqlite3_column_int(s.get(), 1);
		const int versiculo = sqlite3_column_int(s.get(), 2);
		if (!libro) {
			const QString otro = u"libro %1"_s.arg(numero);
			if (biblia.omitidos.size() < 100 && !biblia.omitidos.contains(otro))
				biblia.omitidos.append(otro);
			continue;
		}
		if (capitulo < 1 || capitulo > capituloMaximo || versiculo < 1 || versiculo > versiculoMaximo)
			continue;
		if (sqlite3_column_type(s.get(), 3) == SQLITE_BLOB) {
			++cifradas;
			continue;
		}
		const QString texto = limpiarVersiculo(columna(s.get(), 3));
		if (!texto.isEmpty())
			biblia.libros[libro][capitulo][versiculo] = texto;
	}
	if (r != SQLITE_DONE)
		return fallo(u"El archivo está dañado y no se puede leer entero."_s);
	if (biblia.libros.isEmpty())
		return fallo(cifradas ? u"El texto está cifrado: solo se admiten módulos sin cifrar."_s
							  : u"No se encontró ningún versículo."_s);

	// El nombre, si el archivo lo dice.
	if (mybible && hayTabla(db.get(), "info")) {
		const Consulta n = preparar(db.get(), "SELECT value FROM info WHERE name = 'description'");
		if (n && sqlite3_step(n.get()) == SQLITE_ROW)
			biblia.nombre = limpiarVersiculo(columna(n.get(), 0));
	} else if (!mybible && hayTabla(db.get(), "Details")) {
		const Consulta n = preparar(db.get(), "SELECT * FROM Details LIMIT 1");
		if (n && sqlite3_step(n.get()) == SQLITE_ROW)
			for (const char *buscada : {"Title", "Description", "Abbreviation"})
				for (int i = 0; biblia.nombre.isEmpty() && i < sqlite3_column_count(n.get()); ++i)
					if (qstricmp(sqlite3_column_name(n.get(), i), buscada) == 0)
						biblia.nombre = limpiarVersiculo(columna(n.get(), i));
	}
	if (biblia.nombre.isEmpty())
		biblia.nombre = archivo.section(u'.', 0, 0);
	biblia.nombre = Biblias::nombreLimpio(biblia.nombre);
	return biblia;
}
