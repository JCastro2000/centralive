#include "biblia.h"
#include "biblia_sqlite.h"

#include "himnos.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStringDecoder>
#include <QXmlStreamReader>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

struct Ficha {
	const char *nombre;
	int capitulos;
	// Abreviaturas, separadas por comas.
	const char *cortas;
	const char *osis;
	const char *usfm;
	const char *ingles;
};

const Ficha fichas[Libros::cuantos] = {
	{"Génesis", 50, "gn,gen", "Gen", "GEN", "Genesis"},
	{"Éxodo", 40, "ex,exo", "Exod", "EXO", "Exodus"},
	{"Levítico", 27, "lv,lev", "Lev", "LEV", "Leviticus"},
	{"Números", 36, "nm,num", "Num", "NUM", "Numbers"},
	{"Deuteronomio", 34, "dt,deu,deut", "Deut", "DEU", "Deuteronomy"},
	{"Josué", 24, "jos", "Josh", "JOS", "Joshua"},
	{"Jueces", 21, "jue,jc", "Judg", "JDG", "Judges"},
	{"Rut", 4, "rt", "Ruth", "RUT", "Ruth"},
	{"1 Samuel", 31, "1s,1sa,1sam", "1Sam", "1SA", "1 Samuel"},
	{"2 Samuel", 24, "2s,2sa,2sam", "2Sam", "2SA", "2 Samuel"},
	{"1 Reyes", 22, "1r,1re,1rey", "1Kgs", "1KI", "1 Kings"},
	{"2 Reyes", 25, "2r,2re,2rey", "2Kgs", "2KI", "2 Kings"},
	{"1 Crónicas", 29, "1cr,1cro", "1Chr", "1CH", "1 Chronicles"},
	{"2 Crónicas", 36, "2cr,2cro", "2Chr", "2CH", "2 Chronicles"},
	{"Esdras", 10, "esd", "Ezra", "EZR", "Ezra"},
	{"Nehemías", 13, "neh,ne", "Neh", "NEH", "Nehemiah"},
	{"Ester", 10, "est", "Esth", "EST", "Esther"},
	{"Job", 42, "jb", "Job", "JOB", "Job"},
	{"Salmos", 150, "sal,sl,salmo", "Ps", "PSA", "Psalms"},
	{"Proverbios", 31, "pr,pro,prov,prv", "Prov", "PRO", "Proverbs"},
	{"Eclesiastés", 12, "ec,ecl", "Eccl", "ECC", "Ecclesiastes"},
	{"Cantares", 8, "cnt,cant,ct,cantar de los cantares", "Song", "SNG", "Song of Solomon"},
	{"Isaías", 66, "is,isa", "Isa", "ISA", "Isaiah"},
	{"Jeremías", 52, "jer,jr", "Jer", "JER", "Jeremiah"},
	{"Lamentaciones", 5, "lm,lam", "Lam", "LAM", "Lamentations"},
	{"Ezequiel", 48, "ez,eze", "Ezek", "EZK", "Ezekiel"},
	{"Daniel", 12, "dn,dan", "Dan", "DAN", "Daniel"},
	{"Oseas", 14, "os", "Hos", "HOS", "Hosea"},
	{"Joel", 3, "jl", "Joel", "JOL", "Joel"},
	{"Amós", 9, "am", "Amos", "AMO", "Amos"},
	{"Abdías", 1, "abd,ab", "Obad", "OBA", "Obadiah"},
	{"Jonás", 4, "jon", "Jonah", "JON", "Jonah"},
	{"Miqueas", 7, "mi,miq", "Mic", "MIC", "Micah"},
	{"Nahúm", 3, "nah,na", "Nah", "NAM", "Nahum"},
	{"Habacuc", 3, "hab", "Hab", "HAB", "Habakkuk"},
	{"Sofonías", 3, "sof,so", "Zeph", "ZEP", "Zephaniah"},
	{"Hageo", 2, "hag,ag", "Hag", "HAG", "Haggai"},
	{"Zacarías", 14, "zac,za", "Zech", "ZEC", "Zechariah"},
	{"Malaquías", 4, "mal,ml", "Mal", "MAL", "Malachi"},
	{"Mateo", 28, "mt,mat", "Matt", "MAT", "Matthew"},
	{"Marcos", 16, "mr,mc,mar", "Mark", "MRK", "Mark"},
	{"Lucas", 24, "lc,luc", "Luke", "LUK", "Luke"},
	{"Juan", 21, "jn", "John", "JHN", "John"},
	{"Hechos", 28, "hch,hec", "Acts", "ACT", "Acts"},
	{"Romanos", 16, "ro,rom,rm", "Rom", "ROM", "Romans"},
	{"1 Corintios", 16, "1co,1cor", "1Cor", "1CO", "1 Corinthians"},
	{"2 Corintios", 13, "2co,2cor", "2Cor", "2CO", "2 Corinthians"},
	{"Gálatas", 6, "ga,gal,gl", "Gal", "GAL", "Galatians"},
	{"Efesios", 6, "ef,efe", "Eph", "EPH", "Ephesians"},
	{"Filipenses", 4, "fil,flp", "Phil", "PHP", "Philippians"},
	{"Colosenses", 4, "col", "Col", "COL", "Colossians"},
	{"1 Tesalonicenses", 5, "1ts,1tes", "1Thess", "1TH", "1 Thessalonians"},
	{"2 Tesalonicenses", 3, "2ts,2tes", "2Thess", "2TH", "2 Thessalonians"},
	{"1 Timoteo", 6, "1ti,1tim,1tm", "1Tim", "1TI", "1 Timothy"},
	{"2 Timoteo", 4, "2ti,2tim,2tm", "2Tim", "2TI", "2 Timothy"},
	{"Tito", 3, "tit,tt", "Titus", "TIT", "Titus"},
	{"Filemón", 1, "flm,film", "Phlm", "PHM", "Philemon"},
	{"Hebreos", 13, "he,heb", "Heb", "HEB", "Hebrews"},
	{"Santiago", 5, "stg,sant,snt", "Jas", "JAS", "James"},
	{"1 Pedro", 5, "1p,1pe,1ped", "1Pet", "1PE", "1 Peter"},
	{"2 Pedro", 3, "2p,2pe,2ped", "2Pet", "2PE", "2 Peter"},
	{"1 Juan", 5, "1jn", "1John", "1JN", "1 John"},
	{"2 Juan", 1, "2jn", "2John", "2JN", "2 John"},
	{"3 Juan", 1, "3jn", "3John", "3JN", "3 John"},
	{"Judas", 1, "jud,jds", "Jude", "JUD", "Jude"},
	{"Apocalipsis", 22, "ap,apo,apoc", "Rev", "REV", "Revelation"},
};

QString junto(const QString &texto)
{
	return sinAdornos(texto).remove(u' ');
}

// «Primera de Samuel», «1ª Samuel», «1 S. Pedro» o «San Mateo» como los de la tabla.
QString comoNombre(const QString &texto)
{
	QStringList palabras = sinAdornos(texto).split(u' ', Qt::SkipEmptyParts);
	static const QStringList primero{u"i"_s,   u"primera"_s, u"primero"_s, u"primer"_s, u"1ª"_s,
									 u"1º"_s,  u"1a"_s,      u"1o"_s,      u"1er"_s,    u"1ro"_s, u"1ra"_s};
	static const QStringList segundo{u"ii"_s, u"segunda"_s, u"segundo"_s, u"2ª"_s,  u"2º"_s,
									 u"2a"_s, u"2o"_s,      u"2do"_s,     u"2da"_s};
	static const QStringList tercero{u"iii"_s, u"tercera"_s, u"tercero"_s, u"tercer"_s, u"3ª"_s, u"3º"_s,
									 u"3a"_s,  u"3o"_s,      u"3er"_s,     u"3ro"_s,    u"3ra"_s};
	static const QStringList santo{u"san"_s, u"santo"_s, u"santa"_s, u"s"_s};
	// Lo que puede ir entre el número y el nombre.
	static const QStringList relleno{u"ª"_s,     u"º"_s,        u"a"_s,     u"o"_s,     u"er"_s,
									 u"ro"_s,    u"ra"_s,       u"do"_s,    u"da"_s,    u"de"_s,
									 u"del"_s,   u"la"_s,       u"los"_s,   u"carta"_s, u"epistola"_s,
									 u"libro"_s, u"apostol"_s,  u"pablo"_s, u"san"_s,   u"s"_s};
	QString numero;
	if (palabras.size() > 1) {
		const QString &p = palabras.first();
		if (primero.contains(p))
			numero = u"1"_s;
		else if (segundo.contains(p))
			numero = u"2"_s;
		else if (tercero.contains(p))
			numero = u"3"_s;
		else if (p == u"1"_s || p == u"2"_s || p == u"3"_s)
			numero = p;
	}
	if (!numero.isEmpty()) {
		palabras.removeFirst();
		while (palabras.size() > 1 && relleno.contains(palabras.first()))
			palabras.removeFirst();
		return numero + u' ' + palabras.join(u' ');
	}
	// «Santo Evangelio según San Juan».
	static const QStringList antes{u"el"_s, u"santo"_s, u"evangelio"_s, u"segun"_s, u"de"_s};
	if (palabras.contains(u"evangelio"_s))
		while (palabras.size() > 1 && antes.contains(palabras.first()))
			palabras.removeFirst();
	if (palabras.size() > 1 && santo.contains(palabras.first()))
		palabras.removeFirst();
	const QString junta = palabras.join(u' ');
	static const std::pair<QString, QString> otros[] = {
		{u"hechos de los apostoles"_s, u"hechos"_s},
		{u"lamentaciones de jeremias"_s, u"lamentaciones"_s},
		{u"cantar de cantares"_s, u"cantares"_s},
		{u"el cantar de los cantares"_s, u"cantares"_s},
		{u"apocalipsis de juan"_s, u"apocalipsis"_s},
		{u"apocalipsis de san juan"_s, u"apocalipsis"_s},
		{u"revelacion"_s, u"apocalipsis"_s},
	};
	for (const auto &[asi, nombre] : otros)
		if (junta == asi)
			return nombre;
	return junta;
}

constexpr qint64 maximoBytes = 60 * 1024 * 1024;
constexpr int profundidadMaxima = 40;
constexpr int capituloMaximo = 200;
constexpr int versiculoMaximo = 250;
constexpr int largoMaximo = 8000;

// Un libro sin reconocer se guarda mientras se lee con este número más su posición.
constexpr int porPosicion = 100;

// Va juntando el texto de un versículo y lo guarda al cambiar.
class Recolector {
public:
	explicit Recolector(Biblia &biblia) : biblia_(biblia) {}
	void empezar(int libro, int capitulo, int versiculo, int hasta = 0)
	{
		cerrar();
		libro_ = libro;
		capitulo_ = capitulo;
		versiculo_ = versiculo;
		hasta_ = hasta;
	}
	void texto(const QString &t)
	{
		if (versiculo_ && texto_.size() < largoMaximo)
			texto_ += t;
	}
	void cerrar()
	{
		const QString limpio = texto_.simplified();
		const bool conocido = (libro_ >= 1 && libro_ <= Libros::cuantos) ||
							  (libro_ > porPosicion && libro_ <= porPosicion + Libros::cuantos);
		if (conocido && capitulo_ >= 1 && capitulo_ <= capituloMaximo && versiculo_ >= 1 &&
			versiculo_ <= versiculoMaximo && !limpio.isEmpty()) {
			biblia_.libros[libro_][capitulo_][versiculo_] = limpio;
			const int clave = Biblia::clave(libro_, capitulo_, versiculo_);
			if (hasta_ > versiculo_ && hasta_ <= versiculoMaximo)
				biblia_.unidos.insert(clave, hasta_);
			else
				biblia_.unidos.remove(clave);
		}
		versiculo_ = 0;
		texto_.clear();
	}

private:
	Biblia &biblia_;
	int libro_ = 0, capitulo_ = 0, versiculo_ = 0, hasta_ = 0;
	QString texto_;
};

// El último de «3-4» o «3a-4»; 0 si es uno solo.
int ultimoUnido(QStringView texto)
{
	const qsizetype raya = std::max(texto.indexOf(u'-'), texto.indexOf(QChar(u'–')));
	if (raya < 0)
		return 0;
	qsizetype n = raya + 1;
	while (n < texto.size() && texto.at(n).isDigit())
		++n;
	const QStringView cifras = texto.sliced(raya + 1, n - raya - 1);
	return !cifras.isEmpty() && cifras.size() <= 4 ? cifras.toInt() : 0;
}

void omitir(Biblia &biblia, const QString &nombre)
{
	const QString corto = nombre.simplified().left(40);
	if (!corto.isEmpty() && biblia.omitidos.size() < 100 && !biblia.omitidos.contains(corto))
		biblia.omitidos.append(corto);
}

// «3», «3-4» o «3a»: cuenta el primero.
int cifra(QStringView texto)
{
	qsizetype n = 0;
	while (n < texto.size() && texto.at(n).isDigit())
		++n;
	return n && n <= 4 ? texto.first(n).toInt() : 0;
}

// Los párrafos de USFM y USX que no son texto bíblico: títulos, encabezados,
// introducciones y notas.
bool esEncabezado(QStringView marca)
{
	static const QRegularExpression re(u"^(id|ide|h\\d?|toc\\d?|toca\\d?|mt\\d?|mte\\d?|ms\\d?|mr|s\\d?|sr|r|d|sp|rem|"
									   "sts|cl|cd|i[a-z]*\\d?)$"_s);
	return re.matchView(marca).hasMatch();
}

// Latin-1 con los signos que Windows pone entre 0x80 y 0x9F.
QString deWindows1252(const QByteArray &datos)
{
	static const char16_t altos[33] = u"€\u0081‚ƒ„…†‡ˆ‰Š‹Œ\u008DŽ\u008F\u0090‘’“”•–—˜™š›œ\u009DžŸ";
	QString texto = QString::fromLatin1(datos);
	for (QChar &c : texto)
		if (c.unicode() >= 0x80 && c.unicode() < 0xA0)
			c = altos[c.unicode() - 0x80];
	return texto;
}

// Qt no trae windows-1252 ni se le puede dar por hecho: se pasa a UTF-8 antes de leer,
// igual que UTF-16, y la declaración se corrige.
QByteArray aUtf8(const QByteArray &datos)
{
	static const QRegularExpression declarada(u"^(<\\?xml[^>]*?encoding\\s*=\\s*[\"'])([A-Za-z0-9_\\-]+)"_s);
	const bool utf16 = datos.startsWith("\xff\xfe") || datos.startsWith("\xfe\xff");
	QString texto;
	if (utf16) {
		QStringDecoder decodificar(QStringDecoder::Utf16);
		texto = decodificar.decode(datos);
		if (texto.startsWith(QChar(0xFEFF)))
			texto.remove(0, 1);
	} else {
		const QString cabeza = QString::fromLatin1(datos.left(200));
		const QString nombre = declarada.match(cabeza).captured(2).toLower();
		if (nombre != u"windows-1252"_s && nombre != u"cp1252"_s && nombre != u"iso-8859-1"_s &&
			nombre != u"latin1"_s)
			return datos;
		texto = deWindows1252(datos);
	}
	const QRegularExpressionMatch m = declarada.match(texto);
	if (m.hasMatch())
		texto.replace(m.capturedStart(2), m.capturedLength(2), u"utf-8"_s);
	return texto.toUtf8();
}

QString leerXml(const QByteArray &datos, Biblia &biblia)
{
	QXmlStreamReader xml(datos);
	xml.setEntityExpansionLimit(1);
	Recolector recolector(biblia);
	QString formato;
	int libro = 0, capitulo = 0, profundidad = 0, saltar = 0;
	bool enCabecera = false;
	// Para los libros sin reconocer de Zefania y OpenSong, que quizá se sepan por el sitio
	// que ocupan.
	int posicion = 0, reconocidos = 0;
	bool cuadran = true;
	QMap<int, QString> sinNombre;
	const auto entraLibro = [&](int hallado, const QString &nombre) {
		++posicion;
		if (hallado >= 1 && hallado <= Libros::cuantos) {
			++reconocidos;
			cuadran = cuadran && hallado == posicion;
			return hallado;
		}
		if (posicion > Libros::cuantos) {
			omitir(biblia, nombre);
			return 0;
		}
		sinNombre.insert(posicion, nombre);
		return porPosicion + posicion;
	};
	while (!xml.atEnd()) {
		const QXmlStreamReader::TokenType t = xml.readNext();
		if (t == QXmlStreamReader::DTD && !xml.entityDeclarations().isEmpty())
			return u"El archivo declara entidades: no se admite."_s;
		if (t == QXmlStreamReader::EntityReference)
			return u"El archivo usa entidades que no están definidas: no se admite."_s;
		if (t == QXmlStreamReader::StartElement) {
			if (++profundidad > profundidadMaxima)
				return u"El archivo tiene demasiados niveles: está dañado o hecho para hacer daño."_s;
			if (saltar) {
				++saltar;
				continue;
			}
			const QString n = xml.name().toString().toLower();
			const QXmlStreamAttributes a = xml.attributes();
			const auto valor = [&a](QLatin1StringView nombre) { return a.value(nombre).toString(); };
			if (formato.isEmpty()) {
				formato = n;
				if (n != u"xmlbible"_s && n != u"bible"_s && n != u"osis"_s && n != u"usx"_s)
					return u"No es una Biblia en ninguno de los formatos que se entienden."_s;
				if (n == u"xmlbible"_s)
					biblia.nombre = valor("biblename"_L1);
				continue;
			}
			// Un salto de línea o un verso nuevo no pegan dos palabras.
			if (n == u"br"_s || n == u"lb"_s || n == u"l"_s || n == u"lg"_s || n == u"p"_s)
				recolector.texto(u" "_s);
			if (n == u"note"_s || n == u"reference"_s || n == u"xref"_s) {
				saltar = 1;
			} else if (formato == u"xmlbible"_s) {
				if (n == u"biblebook"_s) {
					int hallado = cifra(a.value("bnumber"_L1));
					if (hallado < 1 || hallado > Libros::cuantos)
						hallado = Libros::buscar(valor("bname"_L1));
					const QString nombre = valor("bname"_L1);
					libro = entraLibro(hallado, nombre.isEmpty() ? u"número %1"_s.arg(valor("bnumber"_L1)) : nombre);
				} else if (n == u"chapter"_s) {
					capitulo = cifra(a.value("cnumber"_L1));
				} else if (n == u"vers"_s) {
					recolector.empezar(libro, capitulo, cifra(a.value("vnumber"_L1)),
									   ultimoUnido(a.value("vnumber"_L1)));
				} else if (n == u"caption"_s || n == u"remark"_s || n == u"prolog"_s) {
					saltar = 1;
				} else if (n == u"title"_s && biblia.nombre.isEmpty()) {
					biblia.nombre = xml.readElementText(QXmlStreamReader::SkipChildElements);
					--profundidad;
				}
			} else if (formato == u"bible"_s) {
				if (n == u"b"_s)
					libro = entraLibro(Libros::buscar(valor("n"_L1)), valor("n"_L1));
				else if (n == u"c"_s)
					capitulo = cifra(a.value("n"_L1));
				else if (n == u"v"_s)
					recolector.empezar(libro, capitulo, cifra(a.value("n"_L1)), ultimoUnido(a.value("n"_L1)));
				else if (n == u"h"_s)
					saltar = 1;
			} else if (formato == u"osis"_s) {
				if (n == u"osiswork"_s && a.hasAttribute("osisIDWork"_L1) && biblia.nombre.isEmpty())
					biblia.nombre = valor("osisIDWork"_L1);
				// El título de la obra está en la cabecera; los demás son encabezados.
				if (n == u"title"_s) {
					if (!enCabecera) {
						saltar = 1;
					} else {
						const QString titulo = xml.readElementText(QXmlStreamReader::SkipChildElements).trimmed();
						--profundidad;
						if (!titulo.isEmpty())
							biblia.nombre = titulo;
					}
				} else if (n == u"header"_s) {
					enCabecera = true;
				} else if (n == u"verse"_s) {
					if (a.hasAttribute("eID"_L1)) {
						recolector.cerrar();
					} else {
						// «Gen.1.1», o varios separados por espacios si vienen juntos.
						const QStringList varios = valor("osisID"_L1).split(u' ', Qt::SkipEmptyParts);
						const QStringList id = varios.value(0).split(u'.');
						const QStringList otro = varios.isEmpty() ? QStringList() : varios.last().split(u'.');
						if (id.size() == 3) {
							const int cual = Libros::buscar(id.at(0));
							if (!cual)
								omitir(biblia, id.at(0));
							const bool mismo = otro.size() == 3 && otro.at(0) == id.at(0) && otro.at(1) == id.at(1);
							recolector.empezar(cual, cifra(id.at(1)), cifra(id.at(2)), mismo ? cifra(otro.at(2)) : 0);
						}
					}
				}
			} else { // USX
				if (n == u"book"_s) {
					recolector.cerrar();
					libro = Libros::buscar(valor("code"_L1));
					if (!libro)
						omitir(biblia, valor("code"_L1));
					capitulo = 0;
					saltar = 1;
				} else if (n == u"chapter"_s) {
					recolector.cerrar();
					if (a.hasAttribute("number"_L1))
						capitulo = cifra(a.value("number"_L1));
				} else if (n == u"verse"_s) {
					if (a.hasAttribute("eid"_L1))
						recolector.cerrar();
					else
						recolector.empezar(libro, capitulo, cifra(a.value("number"_L1)),
										   ultimoUnido(a.value("number"_L1)));
				} else if (n == u"para"_s) {
					if (esEncabezado(a.value("style"_L1)))
						saltar = 1;
					else
						recolector.texto(u" "_s);
				}
			}
		} else if (t == QXmlStreamReader::EndElement) {
			--profundidad;
			if (saltar) {
				--saltar;
				continue;
			}
			const QString n = xml.name().toString().toLower();
			if (n == u"header"_s)
				enCabecera = false;
			// En OSIS el versículo puede envolver el texto o marcar solo dónde empieza.
			if ((formato == u"xmlbible"_s && n == u"vers"_s) || (formato == u"bible"_s && n == u"v"_s) ||
				(formato == u"osis"_s && (n == u"chapter"_s || n == u"div"_s)))
				recolector.cerrar();
		} else if (t == QXmlStreamReader::Characters && !saltar) {
			recolector.texto(xml.text().toString());
		}
	}
	recolector.cerrar();
	if (xml.hasError())
		return u"El archivo está roto (línea %1) y no se puede leer."_s.arg(xml.lineNumber());
	// La posición solo vale con los 66 libros justos y los reconocidos en su sitio.
	const bool vale = posicion == Libros::cuantos && reconocidos > 0 && cuadran;
	for (auto it = sinNombre.constBegin(); it != sinNombre.constEnd(); ++it) {
		const Biblia::Libro leido = biblia.libros.take(porPosicion + it.key());
		for (auto c = leido.constBegin(); c != leido.constEnd(); ++c)
			for (auto v = c->constBegin(); v != c->constEnd(); ++v) {
				const int hasta = biblia.unidos.take(Biblia::clave(porPosicion + it.key(), c.key(), v.key()));
				if (vale && hasta)
					biblia.unidos.insert(Biblia::clave(it.key(), c.key(), v.key()), hasta);
			}
		if (vale && !leido.isEmpty())
			biblia.libros.insert(it.key(), leido);
		else
			omitir(biblia, it.value());
	}
	return {};
}

QString leerUsfm(const QByteArray &datos, Biblia &biblia)
{
	QStringDecoder utf8(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
	QString texto = utf8.decode(datos);
	if (utf8.hasError())
		texto = deWindows1252(datos);
	// Las notas y referencias cruzadas van enteras fuera; de las palabras con datos, solo
	// la palabra.
	static const QRegularExpression notas(u"\\\\(f|x|fe|fig)\\s.*?\\\\\\1\\*"_s,
										  QRegularExpression::DotMatchesEverythingOption);
	static const QRegularExpression datosDePalabra(u"\\|[^\\\\\\n]*(?=\\\\)"_s);
	texto.remove(notas);
	texto.remove(datosDePalabra);
	static const QRegularExpression marca(u"\\\\\\+?([a-z]+\\d*)(\\*?)"_s);
	Recolector recolector(biblia);
	int libro = 0, capitulo = 0;
	bool fuera = false;
	qsizetype desde = 0;
	QRegularExpressionMatchIterator it = marca.globalMatch(texto);
	while (desde < texto.size()) {
		const QRegularExpressionMatch m = it.hasNext() ? it.next() : QRegularExpressionMatch();
		const qsizetype hasta = m.hasMatch() ? m.capturedStart() : texto.size();
		if (!fuera && hasta > desde)
			recolector.texto(texto.mid(desde, hasta - desde));
		if (!m.hasMatch())
			break;
		desde = m.capturedEnd();
		const QString nombre = m.captured(1);
		if (!m.captured(2).isEmpty())
			continue; // Fin de un estilo de letra.
		const auto resto = [&texto, &desde] {
			qsizetype i = desde;
			while (i < texto.size() && texto.at(i).isSpace())
				++i;
			qsizetype f = i;
			while (f < texto.size() && !texto.at(f).isSpace() && texto.at(f) != u'\\')
				++f;
			desde = f;
			return texto.mid(i, f - i);
		};
		if (nombre == u"id"_s) {
			recolector.cerrar();
			const QString codigo = resto();
			libro = Libros::buscar(codigo);
			if (!libro)
				omitir(biblia, codigo);
			capitulo = 0;
			fuera = true;
		} else if (nombre == u"c"_s) {
			recolector.cerrar();
			capitulo = cifra(resto());
			fuera = false;
		} else if (nombre == u"v"_s) {
			const QString numero = resto();
			recolector.empezar(libro, capitulo, cifra(numero), ultimoUnido(numero));
			fuera = false;
		} else if (esEncabezado(nombre)) {
			fuera = true;
		} else {
			fuera = false;
			recolector.texto(u" "_s);
		}
	}
	recolector.cerrar();
	return {};
}

} // namespace

namespace Libros {

QString nombre(int libro)
{
	return libro >= 1 && libro <= cuantos ? QString::fromUtf8(fichas[libro - 1].nombre) : QString();
}

int capitulos(int libro)
{
	return libro >= 1 && libro <= cuantos ? fichas[libro - 1].capitulos : 0;
}

QStringList abreviaturas(int libro)
{
	return libro >= 1 && libro <= cuantos ? QString::fromUtf8(fichas[libro - 1].cortas).split(u',') : QStringList();
}

int buscar(const QString &texto)
{
	const QString que = junto(comoNombre(texto));
	if (que.isEmpty())
		return 0;
	// Primero lo exacto: el español manda sobre los códigos de otros idiomas.
	for (int i = 1; i <= cuantos; ++i) {
		if (junto(nombre(i)) == que)
			return i;
		for (const QString &corta : abreviaturas(i))
			if (junto(corta) == que)
				return i;
	}
	for (int i = 1; i <= cuantos; ++i) {
		const Ficha &f = fichas[i - 1];
		for (const char *otro : {f.osis, f.usfm, f.ingles})
			if (junto(QString::fromLatin1(otro)) == que)
				return i;
	}
	// El comienzo del nombre, si solo lo tiene uno.
	int hallado = 0;
	for (int i = 1; i <= cuantos && que.size() >= 3; ++i)
		if (junto(nombre(i)).startsWith(que)) {
			if (hallado)
				return 0;
			hallado = i;
		}
	return hallado;
}

} // namespace Libros

std::optional<Cita> leerCita(const QString &texto)
{
	static const QRegularExpression re(u"^\\s*([1-3]?[\\.°]?\\s*\\p{L}[\\p{L}\\s\\.°]*?)\\.?\\s*(?:(\\d{1,3})"
									   "(?:\\s*[:\\.,\\s]\\s*(\\d{1,3}))?(?:\\s*[-–]\\s*(\\d{1,3}))?)?\\s*$"_s);
	const QRegularExpressionMatch m = re.match(texto.normalized(QString::NormalizationForm_C));
	if (!m.hasMatch())
		return std::nullopt;
	Cita c;
	c.libro = Libros::buscar(m.captured(1));
	if (!c.libro)
		return std::nullopt;
	if (!m.captured(2).isEmpty())
		c.capitulo = m.captured(2).toInt();
	if (!m.captured(3).isEmpty()) {
		c.versiculo = m.captured(3).toInt();
	} else if (Libros::capitulos(c.libro) == 1 && !m.captured(2).isEmpty()) {
		// En los libros de un capítulo, «Judas 3» es el versículo 3.
		c.versiculo = c.capitulo;
		c.capitulo = 1;
	} else if (!m.captured(4).isEmpty()) {
		return std::nullopt; // Un rango de capítulos no se admite.
	}
	if (!m.captured(4).isEmpty()) {
		c.hasta = m.captured(4).toInt();
		if (c.hasta == c.versiculo)
			c.hasta = 0;
		else if (c.hasta < 1)
			return std::nullopt;
	}
	if (c.capitulo < 1 || c.versiculo < 1)
		return std::nullopt;
	return c;
}

QString nombreDeCita(int libro, int capitulo, int versiculo, int hasta)
{
	const QString nombre = libro == 19 ? u"Salmo"_s : Libros::nombre(libro);
	QString cita = u"%1 %2:%3"_s.arg(nombre).arg(capitulo).arg(versiculo);
	if (hasta > versiculo)
		cita += u"-%1"_s.arg(hasta);
	return cita;
}

int Biblia::comienzo(int libro, int capitulo, int versiculo) const
{
	const Capitulo c = libros.value(libro).value(capitulo);
	auto it = c.upperBound(versiculo);
	if (it == c.constBegin())
		return 0;
	--it;
	return fin(libro, capitulo, it.key()) >= versiculo ? it.key() : 0;
}

int Biblia::ultimo(int libro, int capitulo) const
{
	const Capitulo c = libros.value(libro).value(capitulo);
	return c.isEmpty() ? 0 : fin(libro, capitulo, c.lastKey());
}

bool Biblia::hay(const Cita &c) const
{
	return comienzo(c.libro, c.capitulo, c.versiculo) != 0;
}

QString Biblia::texto(int libro, int capitulo, int versiculo) const
{
	return libros.value(libro).value(capitulo).value(comienzo(libro, capitulo, versiculo));
}

int Biblia::versiculos() const
{
	int n = 0;
	for (const Libro &l : libros)
		for (const Capitulo &c : l)
			n += int(c.size());
	return n;
}

bool Biblia::mover(Cita &cita, int sentido) const
{
	auto l = libros.constFind(cita.libro);
	if (l == libros.constEnd())
		return false;
	auto c = l->constFind(cita.capitulo);
	if (c == l->constEnd())
		return false;
	auto v = c->constFind(comienzo(cita.libro, cita.capitulo, cita.versiculo));
	if (v == c->constEnd())
		return false;
	if (sentido > 0) {
		if (++v == c->constEnd()) {
			if (++c == l->constEnd()) {
				if (++l == libros.constEnd())
					return false;
				c = l->constBegin();
			}
			v = c->constBegin();
		}
	} else {
		if (v == c->constBegin()) {
			if (c == l->constBegin()) {
				if (l == libros.constBegin())
					return false;
				--l;
				c = l->constEnd();
			}
			--c;
			v = c->constEnd();
		}
		--v;
	}
	cita = {l.key(), c.key(), v.key(), 0};
	return true;
}

QList<Cita> Biblia::buscar(const QString &texto, int maximo) const
{
	QList<Cita> lista;
	const QString que = sinAdornos(texto);
	if (que.size() < 3)
		return lista;
	if (indice_.isEmpty())
		for (auto l = libros.constBegin(); l != libros.constEnd(); ++l)
			for (auto c = l->constBegin(); c != l->constEnd(); ++c)
				for (auto v = c->constBegin(); v != c->constEnd(); ++v)
					indice_.append({Cita{l.key(), c.key(), v.key(), 0}, sinAdornos(v.value())});
	for (const auto &[cita, limpio] : std::as_const(indice_)) {
		if (limpio.contains(que))
			lista.append(cita);
		if (lista.size() == maximo)
			break;
	}
	return lista;
}

QStringList Biblia::faltas() const
{
	QStringList faltan, libroSin;
	for (int l = 1; l <= Libros::cuantos; ++l) {
		if (!libros.contains(l)) {
			libroSin.append(Libros::nombre(l));
			continue;
		}
		const Libro &libro = libros[l];
		QStringList capitulos;
		for (int c = 1; c <= Libros::capitulos(l); ++c)
			if (!libro.contains(c))
				capitulos.append(QString::number(c));
		if (!capitulos.isEmpty())
			faltan.append(u"%1: faltan capítulos (%2)."_s.arg(Libros::nombre(l),
															   capitulos.mid(0, 8).join(u", "_s) +
																   (capitulos.size() > 8 ? u"…"_s : QString())));
		for (auto c = libro.constBegin(); c != libro.constEnd(); ++c) {
			int cubiertos = 0;
			for (auto v = c->constBegin(); v != c->constEnd(); ++v)
				cubiertos += fin(l, c.key(), v.key()) - v.key() + 1;
			if (const int n = ultimo(l, c.key()) - cubiertos; n > 0)
				faltan.append(u"%1 %2: faltan %3 versículos."_s.arg(Libros::nombre(l)).arg(c.key()).arg(n));
		}
	}
	if (!libroSin.isEmpty())
		faltan.prepend(u"Faltan %1 libros: %2."_s.arg(libroSin.size())
						   .arg(libroSin.mid(0, 8).join(u", "_s) + (libroSin.size() > 8 ? u"…"_s : QString())));
	return faltan;
}

QByteArray Biblia::aJson() const
{
	QJsonObject todos;
	for (auto l = libros.constBegin(); l != libros.constEnd(); ++l) {
		QJsonObject libro;
		for (auto c = l->constBegin(); c != l->constEnd(); ++c) {
			QJsonObject capitulo;
			for (auto v = c->constBegin(); v != c->constEnd(); ++v) {
				QString numero = QString::number(v.key());
				if (const int hasta = fin(l.key(), c.key(), v.key()); hasta > v.key())
					numero += u"-%1"_s.arg(hasta);
				capitulo.insert(numero, v.value());
			}
			libro.insert(QString::number(c.key()), capitulo);
		}
		todos.insert(QString::number(l.key()), libro);
	}
	return QJsonDocument(QJsonObject{{u"nombre"_s, nombre}, {u"libros"_s, todos}}).toJson(QJsonDocument::Compact);
}

std::optional<Biblia> Biblia::deJson(const QByteArray &datos)
{
	const QJsonObject o = QJsonDocument::fromJson(datos).object();
	Biblia b;
	b.nombre = o[u"nombre"_s].toString();
	const QJsonObject todos = o[u"libros"_s].toObject();
	Recolector recolector(b);
	for (auto l = todos.constBegin(); l != todos.constEnd(); ++l) {
		const QJsonObject libro = l->toObject();
		for (auto c = libro.constBegin(); c != libro.constEnd(); ++c) {
			const QJsonObject capitulo = c->toObject();
			for (auto v = capitulo.constBegin(); v != capitulo.constEnd(); ++v) {
				recolector.empezar(l.key().toInt(), c.key().toInt(), cifra(v.key()), ultimoUnido(v.key()));
				recolector.texto(v->toString());
			}
		}
	}
	recolector.cerrar();
	if (b.libros.isEmpty())
		return std::nullopt;
	return b;
}

QStringList trocear(const QString &texto, int maximo)
{
	QStringList trozos;
	QString resto = texto.simplified();
	while (resto.size() > maximo) {
		// Se corta tras un signo si queda un trozo razonable; si no, en un espacio.
		qsizetype corte = -1;
		for (qsizetype i = maximo - 1; i > maximo / 2 && corte < 0; --i)
			if (resto.at(i) == u' ' && u".;:,?!"_s.contains(resto.at(i - 1)))
				corte = i;
		if (corte < 0)
			corte = resto.lastIndexOf(u' ', maximo);
		if (corte <= 0)
			corte = resto.indexOf(u' ', maximo);
		if (corte <= 0)
			break;
		trozos.append(resto.left(corte));
		resto = resto.mid(corte + 1);
	}
	if (!resto.isEmpty())
		trozos.append(resto);
	return trozos;
}

std::optional<Biblia> importarBiblia(const QStringList &rutas, QString *motivo)
{
	const auto fallo = [motivo](const QString &texto) {
		if (motivo)
			*motivo = texto;
		return std::optional<Biblia>();
	};
	// Una base de datos es una Biblia entera.
	if (rutas.size() == 1 && esSqlite(rutas.first()))
		return importarBibliaSqlite(rutas.first(), motivo);
	Biblia biblia;
	qint64 total = 0;
	for (const QString &ruta : rutas) {
		QFile f(ruta);
		if (!f.open(QIODevice::ReadOnly))
			return fallo(u"No se puede abrir «%1»."_s.arg(QFileInfo(ruta).fileName()));
		total += f.size();
		if (total > maximoBytes)
			return fallo(u"Demasiado grande para ser una Biblia."_s);
		const QByteArray datos = aUtf8(f.readAll());
		QByteArray comienzo = datos.left(400).trimmed();
		if (comienzo.startsWith("\xef\xbb\xbf"))
			comienzo = comienzo.mid(3).trimmed();
		QString error;
		if (comienzo.startsWith('<'))
			error = leerXml(datos, biblia);
		else if (datos.contains("\\id ") || datos.contains("\\c "))
			error = leerUsfm(datos, biblia);
		else
			error = u"No es una Biblia en ninguno de los formatos que se entienden."_s;
		if (!error.isEmpty())
			return fallo(u"«%1»: %2"_s.arg(QFileInfo(ruta).fileName(), error));
	}
	if (biblia.libros.isEmpty())
		return fallo(biblia.omitidos.isEmpty()
						 ? u"No se encontró ningún versículo."_s
						 : u"No se reconoció ningún libro: %1."_s.arg(biblia.omitidos.mid(0, 8).join(u", "_s)));
	biblia.nombre = Biblias::nombreLimpio(biblia.nombre.isEmpty() ? QFileInfo(rutas.first()).completeBaseName()
																  : biblia.nombre);
	return biblia;
}

Biblias::Biblias(const QString &carpeta) : carpeta_(carpeta + u"/biblias"_s) {}

QString Biblias::nombreLimpio(const QString &nombre)
{
	QString limpio;
	for (const QChar c : nombre.simplified())
		if (c.isLetterOrNumber() || u" -_()"_s.contains(c))
			limpio += c;
	limpio = limpio.simplified().left(60);
	return limpio.isEmpty() ? u"Biblia"_s : limpio;
}

QString Biblias::ruta(const QString &nombre) const
{
	return carpeta_ + u'/' + nombreLimpio(nombre) + u".json"_s;
}

QStringList Biblias::nombres() const
{
	QStringList lista;
	for (const QString &archivo : QDir(carpeta_).entryList({u"*.json"_s}, QDir::Files, QDir::Name | QDir::IgnoreCase))
		lista.append(QFileInfo(archivo).completeBaseName());
	return lista;
}

const Biblia *Biblias::abrir(const QString &nombre)
{
	if (nombre.isEmpty())
		return nullptr;
	if (nombre != abierta_) {
		QFile f(ruta(nombre));
		if (!f.open(QIODevice::ReadOnly))
			return nullptr;
		std::optional<Biblia> b = Biblia::deJson(f.read(maximoBytes * 2));
		if (!b)
			return nullptr;
		biblia_ = std::move(*b);
		biblia_.nombre = nombre;
		abierta_ = nombre;
	}
	return &biblia_;
}

QString Biblias::guardar(Biblia biblia)
{
	biblia.nombre = nombreLimpio(biblia.nombre);
	QDir().mkpath(carpeta_);
	QSaveFile f(ruta(biblia.nombre));
	const QByteArray datos = biblia.aJson();
	if (!f.open(QIODevice::WriteOnly) || f.write(datos) != datos.size() || !f.commit())
		return u"No se pudo guardar en la carpeta del programa."_s;
	abierta_.clear();
	return {};
}

void Biblias::quitar(const QString &nombre)
{
	QFile::remove(ruta(nombre));
	abierta_.clear();
}
