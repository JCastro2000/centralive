// Himnos y Biblia sin ventana: partes, búsqueda, cambios guardados, citas e
// importadores. Todo el texto es inventado.
#include "comun.h"

#include "biblia.h"
#include "himnos.h"
#include "letras.h"

#include <QElapsedTimer>
#include <QStringEncoder>

namespace {

Himno himno(int numero, const QString &titulo, const QStringList &diapositivas)
{
	return {numero, titulo, {}, diapositivas};
}

QStringList nombres(const Himno &h)
{
	QStringList lista;
	for (const Parte &p : partesDe(h))
		lista.append(p.nombre);
	return lista;
}

QByteArray comoJson(const QList<Himno> &himnos)
{
	QJsonArray lista;
	for (const Himno &h : himnos)
		lista.append(QJsonObject{{u"numero"_s, h.numero},
								 {u"titulo"_s, h.titulo},
								 {u"diapositivas"_s, QJsonArray::fromStringList(h.diapositivas)}});
	return QJsonDocument(lista).toJson();
}

void probarPartes()
{
	const Himno h = himno(1, u"Uno"_s,
						  {u"1. a uno\na dos"_s, u"a tres\na cuatro"_s, u"coro uno\ncoro dos"_s,
						   u"coro tres\ncoro cuatro"_s, u"2. b uno\nb dos"_s, u"coro uno\ncoro dos"_s,
						   u"coro tres\ncoro cuatro"_s});
	COMPROBAR(nombres(h) == QStringList{u"Estrofa 1 · primera parte"_s, u"Estrofa 1 · segunda parte"_s,
										u"Coro · primera parte"_s, u"Coro · segunda parte"_s, u"Estrofa 2"_s,
										u"Coro · primera parte"_s, u"Coro · segunda parte"_s});
	// El número de estrofa no se proyecta y las líneas quedan como estaban.
	COMPROBAR(partesDe(h).first().texto == u"a uno\na dos"_s);
	// Sin números, cada trozo suelto va en la misma estrofa; «Coro:» marca el coro.
	COMPROBAR(nombres(himno(2, u"Dos"_s, {u"x\ny"_s, u"Coro: z\nw"_s, u"v\nu"_s})) ==
			  QStringList{u"Estrofa 1"_s, u"Coro"_s, u"Estrofa 2"_s});
	// Con estrofas numeradas, lo que sigue sin número tras el coro es la misma estrofa.
	COMPROBAR(nombres(himno(4, u"Cuatro"_s, {u"1. a"_s, u"c\nc"_s, u"b"_s, u"c\nc"_s, u"2. d"_s})) ==
			  QStringList{u"Estrofa 1"_s, u"Coro"_s, u"Estrofa 1"_s, u"Coro"_s, u"Estrofa 2"_s});
	// Y la que empieza sin número es la 1 aunque luego venga «2.».
	COMPROBAR(nombres(himno(5, u"Cinco"_s, {u"a"_s, u"c\nc"_s, u"b"_s, u"c\nc"_s, u"2. d"_s})) ==
			  QStringList{u"Estrofa 1"_s, u"Coro"_s, u"Estrofa 1"_s, u"Coro"_s, u"Estrofa 2"_s});
	// Más de dos líneas se parten de dos en dos.
	const QList<Parte> largas = partesDe(himno(3, u"Tres"_s, {u"1. l1\nl2\nl3"_s}));
	COMPROBAR(largas.size() == 2 && largas[0].texto == u"l1\nl2"_s && largas[1].texto == u"l3"_s);
}

void probarHimnario()
{
	QTemporaryDir carpeta;
	const QString base = carpeta.path(), archivo = base + u"/entrada.json"_s;
	const QList<Himno> tres{himno(1, u"Canción del río"_s, {u"Agua clara,\ncorre el agua."_s}),
							himno(2, u"Segunda"_s, {u"Habla del río 1\ny nada más."_s}),
							himno(12, u"Río, número doce"_s, {u"Otra letra."_s})};
	escribir(archivo, comoJson(tres));
	Himnario h(base);
	COMPROBAR(h.cuantos() == 0 && h.buscar(u"1"_s).isEmpty());
	COMPROBAR(h.importar(archivo).isEmpty() && h.cuantos() == 3);
	// El número exacto va primero; después el título y después la letra.
	COMPROBAR(h.buscar(u"2"_s) == QList<int>{2});
	COMPROBAR(h.buscar(u"1"_s).first() == 1);
	COMPROBAR(h.buscar(u"RIO"_s) == QList<int>{1, 12, 2});
	COMPROBAR(h.buscar(u"cancion"_s) == QList<int>{1});
	COMPROBAR(h.buscar(u"agua clara corre"_s) == QList<int>{1});
	COMPROBAR(h.siguienteNumero() == 13 && !h.buscar(414));

	Himno corregido = *h.buscar(2);
	corregido.titulo = u"Segunda corregida"_s;
	COMPROBAR(h.guardar(corregido).isEmpty() && h.cambiado(2));
	COMPROBAR(h.quitar(12).isEmpty() && h.quitado(12) && !h.buscar(12));
	COMPROBAR(h.guardar(himno(20, u"Nuevo"_s, {u"Letra nueva."_s})).isEmpty());
	COMPROBAR(!h.guardar(himno(21, u"Vacío"_s, {})).isEmpty());
	// El importado no se toca, y todo sigue al volver a abrir.
	COMPROBAR(leer(base + u"/himnos/himnario.json"_s) == leer(archivo));
	{
		Himnario otro(base);
		COMPROBAR(otro.cuantos() == 3 && otro.buscar(2)->titulo == u"Segunda corregida"_s && otro.buscar(20) &&
				  otro.quitado(12));
	}
	// Con los cambios dañados vale la copia anterior.
	escribir(base + u"/himnos/cambios.json"_s, "{ roto");
	{
		Himnario otro(base);
		COMPROBAR(!otro.aviso().isEmpty() && otro.buscar(2)->titulo == u"Segunda corregida"_s);
	}
	COMPROBAR(h.volverAlOriginal(2).isEmpty() && h.buscar(2)->titulo == u"Segunda"_s && !h.cambiado(2));
	COMPROBAR(h.volverAlOriginal(12).isEmpty() && h.buscar(12));
	COMPROBAR(!h.volverAlOriginal(20).isEmpty());
	// Un archivo que no vale no estropea lo que hay.
	for (const QByteArray &malo : {QByteArray("no"), QByteArray("[]"), QByteArray("[{\"numero\":1}]"),
								   comoJson({tres[0], tres[0]})}) {
		escribir(base + u"/malo.json"_s, malo);
		COMPROBAR(!h.importar(base + u"/malo.json"_s).isEmpty());
	}
	COMPROBAR(h.cuantos() == 4);

	// El himnario dañado: vale la copia, se avisa y la copia buena no se pisa.
	const QString datos = base + u"/himnos/"_s;
	const QByteArray bueno = leer(datos + u"himnario.json.bak"_s);
	COMPROBAR(!bueno.isEmpty());
	escribir(datos + u"himnario.json"_s, "[ roto");
	{
		Himnario otro(base);
		COMPROBAR(otro.cuantos() >= 3 && otro.aviso().contains(u"copia anterior"_s));
		COMPROBAR(otro.importar(archivo).isEmpty() && otro.aviso().isEmpty());
	}
	COMPROBAR(leer(datos + u"himnario.json.bak"_s) == bueno);
	// Lo mismo con los cambios: guardar encima de uno dañado conserva la copia.
	const QByteArray cambios = leer(datos + u"cambios.json.bak"_s);
	escribir(datos + u"cambios.json"_s, "{ roto");
	{
		Himnario otro(base);
		COMPROBAR(otro.guardar(himno(30, u"Otro"_s, {u"Letra."_s})).isEmpty());
	}
	COMPROBAR(leer(datos + u"cambios.json.bak"_s) == cambios);
}

void probarEstiloDeLetra()
{
	EstiloLetra e = EstiloLetra::deFabrica(true);
	COMPROBAR(e.franja && !e.referencia && !EstiloLetra::deFabrica(false).franja);
	e.tamano = 72;
	e.archivoFondo = u"C:/x.mp4"_s;
	COMPROBAR(EstiloLetra::deJson(e.aJson(), EstiloLetra()) == e);
	COMPROBAR(EstiloLetra::deJson({{u"tamano"_s, 9999}, {u"color"_s, 3}}, e).tamano == 200);
}

void probarCitas()
{
	COMPROBAR(leerCita(u"Juan 3:16"_s) == Cita{43, 3, 16, 0});
	COMPROBAR(leerCita(u"Sal 23:1-4"_s) == Cita{19, 23, 1, 4});
	COMPROBAR(leerCita(u"1 co 13"_s) == Cita{46, 13, 1, 0});
	COMPROBAR(leerCita(u"jn 3 16"_s) == Cita{43, 3, 16, 0});
	COMPROBAR(leerCita(u"génesis 1.1"_s) == Cita{1, 1, 1, 0});
	COMPROBAR(leerCita(u"Cantar de los cantares 2:4"_s) == Cita{22, 2, 4, 0});
	COMPROBAR(leerCita(u"judas 3"_s) == Cita{65, 1, 3, 0});
	COMPROBAR(leerCita(u"apoc. 22:21"_s) == Cita{66, 22, 21, 0});
	COMPROBAR(!leerCita(u"el pastor"_s) && !leerCita(u"Juan 3:0"_s) && !leerCita(u""_s));
	// Como vienen los nombres en los archivos y como se escriben.
	const std::pair<QString, int> formas[] = {
		{u"San Mateo"_s, 40},		  {u"S. Juan"_s, 43},			  {u"San Juan"_s, 43},
		{u"1 San Pedro"_s, 60},		  {u"Santiago"_s, 59},			  {u"Hechos de los Apóstoles"_s, 44},
		{u"Lamentaciones de Jeremías"_s, 25},  {u"Cantar de los Cantares"_s, 22},
		{u"Primera de Samuel"_s, 9},  {u"1 de Samuel"_s, 9},		  {u"1ª Samuel"_s, 9},
		{u"1.ª Samuel"_s, 9},		  {u"I Samuel"_s, 9},			  {u"II Reyes"_s, 12},
		{u"Salmo"_s, 19},			  {u"Segunda de Corintios"_s, 47},  {u"3 S. Juan"_s, 64},
		{u"Santo Evangelio según San Lucas"_s, 42},
	};
	for (const auto &[forma, libro] : formas) {
		const auto c = leerCita(forma + u" 1:1"_s);
		if (Libros::buscar(forma) != libro || !c || c->libro != libro)
			std::printf("nombre «%s»\n", qPrintable(forma));
		COMPROBAR(Libros::buscar(forma) == libro && c && c->libro == libro);
	}
	// Rangos: al revés se guarda así para poder decirlo; de capítulos no hay.
	COMPROBAR(leerCita(u"Sal 23:4-1"_s) == Cita{19, 23, 4, 1});
	COMPROBAR(leerCita(u"Sal 23:4-4"_s) == Cita{19, 23, 4, 0});
	COMPROBAR(leerCita(u"judas 3-5"_s) == Cita{65, 1, 3, 5});
	COMPROBAR(!leerCita(u"gn 1-3"_s));
	// Todos los libros, por su nombre y por cada abreviatura, con y sin espacios.
	QHash<QString, int> vistas;
	for (int libro = 1; libro <= Libros::cuantos; ++libro) {
		QStringList formas = Libros::abreviaturas(libro);
		formas.append(Libros::nombre(libro));
		for (const QString &forma : formas) {
			const auto c = leerCita(forma + u" 1:1"_s);
			if (!c || c->libro != libro)
				std::printf("cita «%s»\n", qPrintable(forma));
			COMPROBAR(c && c->libro == libro);
			const auto sin = leerCita(sinAdornos(forma).toUpper() + u" 1:1"_s);
			COMPROBAR(sin && sin->libro == libro);
		}
	}
	// La diapositiva: un texto largo se divide sin cortar palabras ni perder nada.
	const QString largo = u"palabra inventada, otra más. "_s.repeated(30).trimmed();
	const QStringList trozos = trocear(largo);
	COMPROBAR(trozos.size() > 3 && trozos.join(u' ') == largo);
	for (const QString &t : trozos)
		COMPROBAR(t.size() <= 190 && largo.contains(t));
	COMPROBAR(trocear(u"corto"_s) == QStringList{u"corto"_s});
}

std::optional<Biblia> importar(const QString &carpeta, const QByteArray &datos, QString *motivo = nullptr,
							   const QString &nombre = u"prueba.xml"_s)
{
	escribir(carpeta + u'/' + nombre, datos);
	return importarBiblia({carpeta + u'/' + nombre}, motivo);
}

// Dos versículos de Génesis 1 y uno de Juan 3, con notas que no deben salir.
bool bien(const std::optional<Biblia> &b)
{
	return b && b->versiculos() == 3 && b->texto(1, 1, 1) == u"Primer texto ñandú."_s &&
		   b->texto(1, 1, 2) == u"Segundo texto."_s && b->texto(43, 3, 16) == u"Tercer texto."_s;
}

void probarImportadores()
{
	QTemporaryDir carpeta;
	const QString c = carpeta.path();
	const auto zefania = importar(c, R"(<?xml version="1.0" encoding="utf-8"?>
<XMLBIBLE biblename="Versión de prueba"><INFORMATION><title>Otra</title></INFORMATION>
<BIBLEBOOK bnumber="1" bname="Génesis"><CHAPTER cnumber="1">
<VERS vnumber="1">Primer texto <NOTE>nota</NOTE>ñandú.</VERS><VERS vnumber="2">Segundo texto.</VERS>
</CHAPTER></BIBLEBOOK><BIBLEBOOK bnumber="43"><CHAPTER cnumber="3"><VERS vnumber="16">Tercer texto.</VERS>
</CHAPTER></BIBLEBOOK></XMLBIBLE>)");
	COMPROBAR(bien(zefania) && zefania->nombre == u"Versión de prueba"_s);
	const auto opensong = importar(c, R"(<?xml version="1.0"?><bible>
<b n="Génesis"><c n="1"><v n="1">Primer texto ñandú.</v><v n="2">Segundo texto.</v></c></b>
<b n="John"><c n="3"><v n="16">Tercer texto.</v></c></b></bible>)");
	COMPROBAR(bien(opensong));
	// OSIS, con el versículo envolviendo el texto y marcando solo dónde empieza.
	const auto osis = importar(c, R"(<osis><osisText osisIDWork="ZZ"><header><work><title>De OSIS</title></work></header>
<div type="book" osisID="Gen"><chapter osisID="Gen.1"><title>Un encabezado</title>
<verse osisID="Gen.1.1">Primer texto <note>nota</note>ñandú.</verse>
<verse sID="a" osisID="Gen.1.2"/>Segundo <w>texto</w>.<verse eID="a"/></chapter></div>
<div type="book"><chapter><verse osisID="John.3.16">Tercer texto.</verse></chapter></div></osisText></osis>)");
	COMPROBAR(bien(osis) && osis->nombre == u"De OSIS"_s);
	const auto usx = importar(c, R"(<usx version="3.0"><book code="GEN" style="id">Génesis</book>
<para style="h">Génesis</para><chapter number="1" style="c"/><para style="s1">Encabezado</para>
<para style="p"><verse number="1" style="v"/>Primer texto <note>nota</note>ñandú.<verse number="2"/>Segundo</para>
<para style="q1">texto.<verse eid="x"/></para><book code="JHN"/><chapter number="3"/>
<para style="p"><verse number="16"/>Tercer texto.</para></usx>)");
	COMPROBAR(bien(usx));
	// USFM: un archivo por libro.
	escribir(c + u"/gen.usfm"_s, "\\id GEN prueba\n\\h Génesis\n\\mt Génesis\n\\c 1\n\\s1 Encabezado\n\\p\n"
								 "\\v 1 Primer \\w texto|lemma=\"x\"\\w* \\f + \\ft nota\\f*\xc3\xb1" "and\xc3\xba.\n"
								 "\\v 2 Segundo \\add texto\\add*.\n");
	escribir(c + u"/jhn.usfm"_s, "\\id JHN\n\\c 3\n\\p\n\\v 16 Tercer texto.\n");
	QString motivo;
	const auto usfm = importarBiblia({c + u"/gen.usfm"_s, c + u"/jhn.usfm"_s}, &motivo);
	if (!bien(usfm) && usfm)
		std::printf("usfm: «%s» «%s»\n", qPrintable(usfm->texto(1, 1, 1)), qPrintable(usfm->texto(1, 1, 2)));
	COMPROBAR(bien(usfm));

	// Versículos unidos en cada formato: citar el segundo enseña el texto de los dos.
	const auto unido = [&](const std::optional<Biblia> &b) {
		return b && b->hay({1, 1, 4, 0}) && b->comienzo(1, 1, 4) == 3 && b->fin(1, 1, 3) == 4 &&
			   b->texto(1, 1, 4) == u"Juntos."_s && b->texto(1, 1, 3) == u"Juntos."_s &&
			   b->faltas().filter(u"versículos"_s).isEmpty();
	};
	const QByteArray unidos[] = {
		"<XMLBIBLE><BIBLEBOOK bnumber=\"1\"><CHAPTER cnumber=\"1\"><VERS vnumber=\"1\">a</VERS><VERS vnumber=\"2\">b"
		"</VERS><VERS vnumber=\"3-4\">Juntos.</VERS><VERS vnumber=\"5\">e</VERS></CHAPTER></BIBLEBOOK></XMLBIBLE>",
		"<bible><b n=\"Génesis\"><c n=\"1\"><v n=\"1\">a</v><v n=\"2\">b</v><v n=\"3-4\">Juntos.</v><v n=\"5\">e</v>"
		"</c></b></bible>",
		"<osis><osisText><div type=\"book\"><chapter><verse osisID=\"Gen.1.1\">a</verse><verse osisID=\"Gen.1.2\">b"
		"</verse><verse osisID=\"Gen.1.3 Gen.1.4\">Juntos.</verse><verse osisID=\"Gen.1.5\">e</verse></chapter></div>"
		"</osisText></osis>",
		"<usx><book code=\"GEN\"/><chapter number=\"1\"/><para style=\"p\"><verse number=\"1\"/>a<verse number=\"2\"/>"
		"b<verse number=\"3-4\"/>Juntos.<verse number=\"5\"/>e</para></usx>",
		"\\id GEN\n\\c 1\n\\v 1 a\n\\v 2 b\n\\v 3-4 Juntos.\n\\v 5 e\n",
	};
	for (const QByteArray &datos : unidos) {
		const auto b = importar(c, datos);
		COMPROBAR(unido(b));
		if (!b)
			continue;
		Cita cita{1, 1, 4, 0};
		COMPROBAR(b->mover(cita, 1) && cita == Cita{1, 1, 5, 0});
		COMPROBAR(b->mover(cita, -1) && cita == Cita{1, 1, 3, 0});
		COMPROBAR(unido(Biblia::deJson(b->aJson())));
	}

	// Un libro que no se reconoce se dice.
	const auto ajeno = importar(c, "<bible><b n=\"Rut\"><c n=\"1\"><v n=\"1\">a</v></c></b><b n=\"Libro Raro\"><c n=\"1\">"
								   "<v n=\"1\">b</v></c></b></bible>");
	COMPROBAR(ajeno && ajeno->versiculos() == 1 && ajeno->omitidos == QStringList{u"Libro Raro"_s});
	// Con los 66 justos se usa la posición, si los reconocidos cuadran con la suya.
	const auto entera = [](bool enOrden) {
		QByteArray xml = "<bible>";
		for (int l = 1; l <= 66; ++l) {
			// El tercero no se reconoce; el segundo, fuera de sitio si se pide.
			QString nombre = Libros::nombre(!enOrden && l == 1 ? 2 : !enOrden && l == 2 ? 1 : l);
			if (l == 3)
				nombre = u"Libro Raro"_s;
			xml += "<b n=\"" + nombre.toUtf8() + "\"><c n=\"1\"><v n=\"1\">libro " + QByteArray::number(l) + "</v></c></b>";
		}
		return xml + "</bible>";
	};
	const auto porSitio = importar(c, entera(true));
	COMPROBAR(porSitio && porSitio->texto(3, 1, 1) == u"libro 3"_s && porSitio->omitidos.isEmpty() &&
			  porSitio->libros.size() == 66);
	const auto sinSitio = importar(c, entera(false));
	COMPROBAR(sinSitio && !sinSitio->libros.contains(3) && sinSitio->libros.size() == 65 &&
			  sinSitio->omitidos == QStringList{u"Libro Raro"_s});

	// Codificaciones: lo que declara el archivo, y UTF-16.
	const QString conTildes = u"Canción del ñandú «así»."_s;
	const auto unVersiculo = [](const QByteArray &codificacion, const QByteArray &texto) {
		return "<?xml version=\"1.0\" encoding=\"" + codificacion + "\"?><bible><b n=\"G\xe9nesis\"><c n=\"1\"><v n=\"1\">" +
			   texto + "</v></c></b></bible>";
	};
	// «“así”» solo existe en windows-1252.
	const auto ventanas =
		importar(c, unVersiculo("windows-1252", "Canci\xf3n del \xf1" "and\xfa \x93" "as\xed\x94."));
	COMPROBAR(ventanas && ventanas->texto(1, 1, 1) == u"Canción del ñandú “así”."_s);
	const auto latino = importar(c, unVersiculo("ISO-8859-1", "Canci\xf3n del \xf1" "and\xfa \xab" "as\xed\xbb."));
	COMPROBAR(latino && latino->texto(1, 1, 1) == conTildes);
	const QString enUnicode = u"<?xml version=\"1.0\" encoding=\"utf-16\"?><bible><b n=\"Génesis\"><c n=\"1\"><v n=\"1\">"_s +
							  conTildes + u"</v></c></b></bible>"_s;
	QStringEncoder a16(QStringEncoder::Utf16, QStringEncoder::Flag::WriteBom);
	const QByteArray dieciseis = a16.encode(enUnicode);
	const auto ancho = importar(c, dieciseis);
	COMPROBAR(ancho && ancho->texto(1, 1, 1) == conTildes);
	// Las figuras de USFM fuera, y un salto de línea no pega dos palabras.
	const auto figura = importar(c, "\\id GEN\n\\c 1\n\\v 1 Antes \\fig dibujo|src=\"x.jpg\"\\fig*después.\n");
	COMPROBAR(figura && figura->texto(1, 1, 1) == u"Antes después."_s);
	const auto salto = importar(c, "<XMLBIBLE><BIBLEBOOK bnumber=\"1\"><CHAPTER cnumber=\"1\"><VERS vnumber=\"1\">una<BR/>dos"
								   "</VERS></CHAPTER></BIBLEBOOK></XMLBIBLE>");
	COMPROBAR(salto && salto->texto(1, 1, 1) == u"una dos"_s);
	const auto renglon = importar(c, "<osis><osisText><div><chapter><verse osisID=\"Gen.1.1\">una<lb/>dos</verse></chapter>"
									 "</div></osisText></osis>");
	COMPROBAR(renglon && renglon->texto(1, 1, 1) == u"una dos"_s);

	// Incompleta: se importa y se dice lo que falta.
	const QStringList faltas = zefania->faltas();
	COMPROBAR(faltas.first().startsWith(u"Faltan 64 libros"_s) &&
			  faltas.filter(u"Génesis: faltan capítulos"_s).size() == 1);
	const auto hueco = importar(c, "<bible><b n=\"Rut\"><c n=\"1\"><v n=\"1\">a</v><v n=\"5\">b</v></c></b></bible>");
	COMPROBAR(hueco && hueco->faltas().contains(u"Rut 1: faltan 3 versículos."_s));

	// Rotos, vacíos, ajenos y malintencionados: un motivo claro y nada más.
	const auto rechaza = [&](const QByteArray &datos, const QString &dice) {
		QString m;
		const bool mal = !importar(c, datos, &m);
		if (!mal || !m.contains(dice))
			std::printf("motivo: «%s»\n", qPrintable(m));
		COMPROBAR(mal && m.contains(dice));
	};
	rechaza("<bible><b n=\"Rut\"><c n=\"1\"><v n=\"1\">a</v>", u"roto"_s);
	rechaza("\x89PNG\r\n\x1a\n lo que sea", u"formatos"_s);
	rechaza("<html><body/></html>", u"formatos"_s);
	rechaza("<bible></bible>", u"ningún versículo"_s);
	rechaza("<?xml version=\"1.0\"?><!DOCTYPE bible [<!ENTITY a \"aaaaaaaaaa\"><!ENTITY b \"&a;&a;&a;&a;&a;&a;\">]>"
			"<bible><b n=\"Rut\"><c n=\"1\"><v n=\"1\">&b;</v></c></b></bible>",
			u"entidades"_s);
	rechaza("<!DOCTYPE bible [<!ENTITY x SYSTEM \"file:///C:/Windows/win.ini\">]><bible><b n=\"Rut\"><c n=\"1\">"
			"<v n=\"1\">&x;</v></c></b></bible>",
			u"entidades"_s);
	rechaza("<bible>" + QByteArray("<a>").repeated(100000), u"niveles"_s);
	// Enorme: se rechaza por el tamaño, sin leerlo entero en memoria.
	{
		QFile grande(c + u"/enorme.xml"_s);
		COMPROBAR(grande.open(QIODevice::WriteOnly) && grande.resize(61 * 1024 * 1024));
		grande.close();
		QString m;
		COMPROBAR(!importarBiblia({grande.fileName()}, &m) && m.contains(u"grande"_s));
	}
	// Números disparatados y libros que no existen se dejan fuera.
	const auto raros = importar(c, "<bible><b n=\"Nada\"><c n=\"1\"><v n=\"1\">a</v></c></b><b n=\"Rut\">"
								   "<c n=\"999999999\"><v n=\"1\">b</v></c><c n=\"1\"><v n=\"-3\">c</v><v n=\"1\">d</v>"
								   "</c></b></bible>");
	COMPROBAR(raros && raros->versiculos() == 1);

	// El nombre no sirve para salirse de la carpeta.
	COMPROBAR(!Biblias::nombreLimpio(u"..\\..\\x/y:z*?"_s).contains(u'.'));
	Biblias instaladas(c + u"/datos"_s);
	Biblia b = *zefania;
	b.nombre = u"../../fuera"_s;
	COMPROBAR(instaladas.guardar(b).isEmpty() && instaladas.nombres() == QStringList{u"fuera"_s});
	COMPROBAR(QFile::exists(c + u"/datos/biblias/fuera.json"_s));
	const Biblia *abierta = instaladas.abrir(u"fuera"_s);
	COMPROBAR(abierta && abierta->texto(43, 3, 16) == u"Tercer texto."_s);
	instaladas.quitar(u"fuera"_s);
	COMPROBAR(instaladas.nombres().isEmpty() && !instaladas.abrir(u"fuera"_s));
}

void probarRecorrido()
{
	Biblia b;
	b.libros[1][1] = {{1, u"uno"_s}, {2, u"dos palabras raras"_s}};
	b.libros[1][2] = {{1, u"tres"_s}};
	b.libros[2][1] = {{1, u"Cuatro PALABRAS rarás"_s}};
	Cita c{1, 1, 2, 0};
	COMPROBAR(b.mover(c, 1) && c == Cita{1, 2, 1, 0});
	COMPROBAR(b.mover(c, 1) && c == Cita{2, 1, 1, 0});
	COMPROBAR(!b.mover(c, 1));
	COMPROBAR(b.mover(c, -1) && c == Cita{1, 2, 1, 0});
	COMPROBAR(b.mover(c, -1) && c == Cita{1, 1, 2, 0});
	c = {1, 1, 1, 0};
	COMPROBAR(!b.mover(c, -1));
	COMPROBAR(b.buscar(u"palabras raras"_s) == QList<Cita>{{1, 1, 2, 0}, {2, 1, 1, 0}});
	COMPROBAR(b.buscar(u"no"_s).isEmpty());
}

} // namespace

void probarLetras()
{
	probarPartes();
	probarHimnario();
	probarEstiloDeLetra();
	probarCitas();
	probarImportadores();
	probarRecorrido();
}
