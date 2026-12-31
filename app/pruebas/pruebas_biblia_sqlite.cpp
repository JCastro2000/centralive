// Biblias de MyBible, MySword y e-Sword, y direcciones de páginas web. Con bases de datos
// inventadas: ningún versículo real.

#include "comun.h"

#include "biblia_sqlite.h"
#include "web.h"

#include <sqlite3.h>

namespace {

QString crearBase(const QString &ruta, const QByteArray &sql)
{
	QFile::remove(ruta);
	sqlite3 *db = nullptr;
	COMPROBAR(sqlite3_open(ruta.toUtf8().constData(), &db) == SQLITE_OK);
	char *error = nullptr;
	const int r = sqlite3_exec(db, sql.constData(), nullptr, nullptr, &error);
	if (r != SQLITE_OK)
		std::printf("sql: %s\n", error ? error : "");
	COMPROBAR(r == SQLITE_OK);
	sqlite3_free(error);
	sqlite3_close(db);
	return ruta;
}

void probarLimpiar()
{
	const auto limpio = [](const char *t) { return limpiarVersiculo(QString::fromUtf8(t)); };
	// MyBible.
	COMPROBAR(limpio("<pb/>En la prueba<S>7225</S> primera<m>HNcfsa</m>, <J>dijo</J><n>nota</n> el "
					 "<i>probador</i><f>[1]</f>.") == u"En la prueba primera, dijo el probador."_s);
	// MySword.
	COMPROBAR(limpio("<TS>Título<Ts>Algo<WH7225> inventado<WTHNc><RF q=a>nota al pie<Rf> para<CM> probar"
					 "<RX 1.1.1> la <FR>importación<Fr>.") == u"Algo inventado para probar la importación."_s);
	// e-Sword en RTF y en HTML.
	COMPROBAR(limpio("{\\rtf1\\ansi{\\fonttbl{\\f0 Arial;}}\\cf1 Texto\\cf0{\\super 1234} de "
					 "ensayo\\super 55\\nosupersub  con \\'e9xito y \\u241?and\\'fa.\\par}") ==
			  u"Texto de ensayo con éxito y ñandú."_s);
	COMPROBAR(limpio("<p>Frase<num>H123</num> de <sup>a</sup>prueba &amp; &#241;.</p>") ==
			  u"Frase de prueba & ñ."_s);
	COMPROBAR(limpio("3 < 4 y ya") == u"3 < 4 y ya"_s);
}

void probarImportar(const QString &base)
{
	QString motivo;
	const QString mybible = crearBase(
		base + u"/Inventada.SQLite3"_s,
		"CREATE TABLE info(name TEXT, value TEXT); INSERT INTO info VALUES('description','Versión inventada');"
		"CREATE TABLE verses(book_number NUMERIC, chapter NUMERIC, verse NUMERIC, text TEXT);"
		"INSERT INTO verses VALUES(10,1,1,'Primera<S>1</S> línea.'),(10,1,2,'Segunda línea.'),"
		"(500,3,16,'Otra línea inventada.'),(170,1,1,'Deuterocanónico.'),(730,22,21,'Última.'),"
		"(10,999,1,'Fuera de rango.');");
	std::optional<Biblia> b = importarBiblia({mybible}, &motivo);
	COMPROBAR(b && b->nombre == u"Versión inventada"_s);
	if (b) {
		COMPROBAR(b->texto(1, 1, 1) == u"Primera línea."_s && b->texto(43, 3, 16) == u"Otra línea inventada."_s);
		COMPROBAR(b->texto(66, 22, 21) == u"Última."_s && b->versiculos() == 4 && !b->omitidos.isEmpty());
	}

	const QString mysword = crearBase(
		base + u"/x.bbl.mybible"_s,
		"CREATE TABLE Details(Description TEXT, Abbreviation TEXT); INSERT INTO Details VALUES('De MySword','DM');"
		"CREATE TABLE Bible(Book INT, Chapter INT, Verse INT, Scripture TEXT);"
		"INSERT INTO Bible VALUES(1,1,1,'Algo<WH1> aquí.'),(66,1,1,'Fin.');");
	b = importarBiblia({mysword}, &motivo);
	COMPROBAR(b && b->nombre == u"De MySword"_s && b->texto(1, 1, 1) == u"Algo aquí."_s && b->versiculos() == 2);

	const QString esword = crearBase(
		base + u"/y.bblx"_s,
		"CREATE TABLE Details(Description TEXT, Title TEXT); INSERT INTO Details VALUES('larga','De e-Sword');"
		"CREATE TABLE Bible(Book INT, Chapter INT, Verse INT, Scripture TEXT);"
		"INSERT INTO Bible VALUES(19,23,1,'{\\rtf1 Canto de prueba{\\super 9}.}');");
	b = importarBiblia({esword}, &motivo);
	COMPROBAR(b && b->nombre == u"De e-Sword"_s && b->texto(19, 23, 1) == u"Canto de prueba."_s);

	// Nada de vistas: podrían hacer cualquier cosa al leerlas.
	const QString vista = crearBase(
		base + u"/vista.bblx"_s,
		"CREATE TABLE t(a); CREATE VIEW Bible AS WITH RECURSIVE r(x) AS (SELECT 1 UNION ALL SELECT x+1 FROM r)"
		" SELECT 1 AS Book, 1 AS Chapter, 1 AS Verse, 'x' AS Scripture FROM r;");
	COMPROBAR(!importarBiblia({vista}, &motivo) && motivo.contains(u"No es una Biblia"_s));
	// Cifrado, otro módulo, dañado y vacío: cada uno dice qué pasa.
	const QString cifrada = crearBase(base + u"/cifrada.bblx"_s,
									  "CREATE TABLE Bible(Book INT, Chapter INT, Verse INT, Scripture BLOB);"
									  "INSERT INTO Bible VALUES(1,1,1,x'00ff11');");
	COMPROBAR(!importarBiblia({cifrada}, &motivo) && motivo.contains(u"cifrado"_s));
	const QString otra = crearBase(base + u"/otra.SQLite3"_s, "CREATE TABLE cosas(a);");
	COMPROBAR(!importarBiblia({otra}, &motivo) && motivo.contains(u"No es una Biblia"_s));
	QByteArray rota = leer(mybible);
	rota = rota.left(rota.size() / 2);
	escribir(base + u"/rota.SQLite3"_s, rota);
	motivo.clear();
	COMPROBAR(!importarBiblia({base + u"/rota.SQLite3"_s}, &motivo) && !motivo.isEmpty());
	// Leer no deja nada al lado ni cambia el archivo.
	const QByteArray antes = leer(mysword);
	const QStringList archivos = QDir(base).entryList(QDir::Files);
	importarBiblia({mysword}, &motivo);
	COMPROBAR(leer(mysword) == antes && QDir(base).entryList(QDir::Files) == archivos);
}

void probarDirecciones(const QString &base)
{
	escribir(base + u"/pagina ñ.html"_s, "x");
	const auto a = direccionWeb(base + u"/pagina ñ.html"_s);
	COMPROBAR(a && a->local);
	COMPROBAR(urlDeNavegador(base + u"/pagina ñ.html"_s).startsWith(u"file:///"_s));
	const auto b = direccionWeb(u"  ejemplo.invalid/marcador  "_s);
	COMPROBAR(b && !b->local && b->valor == u"http://ejemplo.invalid/marcador"_s);
	for (const char *mala : {"", "javascript:alert(1)", "chrome://settings", "data:text/html,x", "ftp://a/b",
							 "http://absolute/C:/x.txt", "HTTP://Absolute/x", "\\\\equipo\\carpeta\\a.html",
							 "file://equipo/carpeta/a.html", "C:/no/existe.html"}) {
		QString motivo;
		const bool rechazada = !direccionWeb(QString::fromUtf8(mala), &motivo) && !motivo.isEmpty();
		if (!rechazada)
			std::printf("se admitió «%s»\n", mala);
		COMPROBAR(rechazada);
		COMPROBAR(urlDeNavegador(QString::fromUtf8(mala)) == u"about:blank"_s);
	}
}

} // namespace

void probarBibliaSqlite()
{
	QTemporaryDir temporal;
	probarLimpiar();
	probarImportar(temporal.path());
	probarDirecciones(temporal.path());
}
