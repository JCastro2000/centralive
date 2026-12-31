#include "lectura_programa.h"

#include "biblia.h"
#include "himnos.h" // sinAdornos

#include <QRegularExpression>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

// Lo que un lector de fotos suele confundir con un número.
const QString parecidos = u"lIi|!OoQSBZ"_s;

QString aNumero(const QString &leido)
{
	QString n = leido;
	for (QChar &c : n) {
		if (QStringView(u"lIi|!").contains(c))
			c = u'1';
		else if (QStringView(u"OoQ").contains(c))
			c = u'0';
		else if (c == u'S')
			c = u'5';
		else if (c == u'B')
			c = u'8';
		else if (c == u'Z')
			c = u'2';
	}
	return n;
}

bool tieneCifra(const QString &t)
{
	return std::ranges::any_of(t, [](QChar c) { return c.isDigit(); });
}

const QString cifra = u"[0-9lIi|!OoQSBZ]"_s;

struct Hallado {
	int desde = 0;
	int largo = 0;
	Propuesta propuesta;
};

// «Himno 123», «H. 45», «HNO 12», «#200», con las lecturas torcidas habituales.
QList<Hallado> himnosEn(const QString &linea)
{
	static const QRegularExpression re(
		u"(?<![\\p{L}\\d])(?:(h[iíl1|](?:m|rn)n?[o0]s?)|(hn[o0]|h(?=\\s*[.#]|\\s*\\d))|(#))"
		"\\s*[.:]?\\s*(?:n(?:úm(?:ero)?|um(?:ero)?|ro|[°ºo0])?\\s*\\.?\\s*[°º]?\\s*)?#?\\s*"
		"([0-9lIi|!OoQSBZ](?:[ ]?[0-9lIi|!OoQSBZ]){0,3})(?![\\p{L}\\d])"_s,
		QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
	QList<Hallado> lista;
	auto it = re.globalMatch(linea);
	while (it.hasNext()) {
		const QRegularExpressionMatch m = it.next();
		QString leido = m.captured(4);
		const bool partido = leido.contains(u' ');
		leido.remove(u' ');
		// Sin la palabra «himno» delante, «Hno. Oli» es una persona.
		if (m.captured(1).isEmpty() && !tieneCifra(leido))
			continue;
		const int numero = aNumero(leido).toInt();
		if (numero < 1 || numero > 9999)
			continue;
		Propuesta p;
		p.tipo = TipoPunto::Himno;
		p.himno = numero;
		p.texto = u"Himno %1"_s.arg(numero);
		if (partido || aNumero(leido) != leido)
			p.duda = u"El número se leyó como «%1»."_s.arg(m.captured(4));
		lista.append({int(m.capturedStart()), int(m.capturedLength()), p});
	}
	return lista;
}

// Las letras de diferencia entre dos palabras, hasta 2.
int distancia(const QString &a, const QString &b)
{
	if (std::abs(a.size() - b.size()) > 1)
		return 2;
	QList<int> fila(b.size() + 1);
	for (int j = 0; j <= b.size(); ++j)
		fila[j] = j;
	for (int i = 1; i <= a.size(); ++i) {
		int diagonal = fila[0];
		fila[0] = i;
		for (int j = 1; j <= b.size(); ++j) {
			const int antes = fila[j];
			fila[j] = std::min({fila[j] + 1, fila[j - 1] + 1, diagonal + (a[i - 1] == b[j - 1] ? 0 : 1)});
			diagonal = antes;
		}
	}
	return std::min<int>(2, fila[b.size()]);
}

// El libro de ese nombre; «aproximado» si solo se parece por una letra.
int libroDe(const QString &nombre, bool *aproximado)
{
	*aproximado = false;
	if (const int libro = Libros::buscar(nombre))
		return libro;
	const QString que = sinAdornos(nombre).remove(u' ');
	if (que.size() < 5)
		return 0;
	int hallado = 0;
	for (int i = 1; i <= Libros::cuantos; ++i)
		if (distancia(que, sinAdornos(Libros::nombre(i)).remove(u' ')) == 1) {
			if (hallado)
				return 0;
			hallado = i;
		}
	*aproximado = hallado != 0;
	return hallado;
}

QList<Hallado> citasEn(const QString &linea)
{
	// Donde empieza cada número de capítulo; el libro son las palabras de justo antes.
	static const QRegularExpression re(
		u"(?<![\\p{L}\\d])(\\d[0-9lIOo]{0,2}|[lI]\\d{1,2})(?![\\p{L}\\d])"
		"(?:\\s*[:;.,]\\s*([0-9lIOo]{1,3})(?![\\p{L}\\d]))?"
		"(?:\\s*[-–—]\\s*([0-9lIOo]{1,3})(?![\\p{L}\\d]))?"_s,
		QRegularExpression::UseUnicodePropertiesOption);
	static const QRegularExpression palabra(u"[1-3Il]?[.°º]?\\s*\\p{L}+\\.?"_s,
											QRegularExpression::UseUnicodePropertiesOption);
	QList<Hallado> lista;
	int consumido = 0;
	auto it = re.globalMatch(linea);
	while (it.hasNext()) {
		const QRegularExpressionMatch m = it.next();
		if (m.capturedStart() < consumido)
			continue;
		const QString antes = linea.mid(consumido, m.capturedStart() - consumido);
		QList<int> comienzos;
		for (int i = 0; i < antes.size(); ++i)
			if (!antes[i].isSpace() && (i == 0 || antes[i - 1].isSpace() || antes[i - 1] == u'.'))
				comienzos.append(i);
		// De lo más largo a lo más corto: «1 Juan» antes que «Juan».
		for (const int desde : comienzos) {
			QString nombre = antes.mid(desde).trimmed();
			if (nombre.count(u' ') > 4)
				continue;
			if (nombre.endsWith(u'.'))
				nombre.chop(1);
			static const QRegularExpression santo(u"^(?:san|s\\.|santo evangelio (?:según|de)|evangelio (?:según|de))\\s+"_s,
												  QRegularExpression::CaseInsensitiveOption);
			nombre.remove(santo);
			// «I Juan» y «l Juan» son «1 Juan».
			static const QRegularExpression romano(u"^(I{1,3}|l)[.°º]?\\s+"_s);
			if (const QRegularExpressionMatch r = romano.match(nombre); r.hasMatch())
				nombre = u"%1 "_s.arg(r.captured(1) == u"l"_s ? 1 : r.captured(1).size()) + nombre.mid(r.capturedLength());
			static const QRegularExpression forma(u"^(?:[1-3][.°º]?\\s*(?:de\\s+)?)?\\p{L}[\\p{L}\\s.]*$"_s,
												  QRegularExpression::UseUnicodePropertiesOption);
			if (!forma.match(nombre).hasMatch())
				continue;
			nombre.replace(QRegularExpression(u"^([1-3])[.°º]?\\s*de\\s+"_s), u"\\1 "_s);
			bool aproximado = false;
			const int libro = libroDe(nombre, &aproximado);
			if (!libro)
				continue;
			const QString solo = sinAdornos(nombre).remove(u' ');
			// «a las 10» no es una cita: sin versículo hace falta un nombre reconocible.
			if (m.captured(2).isEmpty() && solo.size() < 3)
				continue;
			const QString capitulo = aNumero(m.captured(1));
			QString resto = capitulo;
			if (!m.captured(2).isEmpty())
				resto += u":"_s + aNumero(m.captured(2));
			if (!m.captured(3).isEmpty())
				resto += u"-"_s + aNumero(m.captured(3));
			const std::optional<Cita> c = leerCita(Libros::nombre(libro) + u' ' + resto);
			if (!c)
				continue;
			Propuesta p;
			p.tipo = TipoPunto::Lectura;
			p.texto = (libro == 19 ? u"Salmo"_s : Libros::nombre(libro)) + u' ' + resto;
			if (aproximado)
				p.duda = u"El libro se leyó como «%1»."_s.arg(nombre);
			else if (aNumero(m.captured(0)) != m.captured(0))
				p.duda = u"Los números se leyeron como «%1»."_s.arg(m.captured(0));
			else if (c->capitulo > Libros::capitulos(libro))
				p.duda = u"%1 no tiene tantos capítulos."_s.arg(Libros::nombre(libro));
			else if (c->hasta && c->hasta < c->versiculo)
				p.duda = u"El rango está al revés."_s;
			const int inicio = consumido + desde;
			consumido = int(m.capturedEnd());
			lista.append({inicio, consumido - inicio, p});
			break;
		}
	}
	return lista;
}

QString limpiar(QString t)
{
	static const QRegularExpression puntos(u"(?:\\s*[.·…_]){3,}\\s*|\\s*…+\\s*"_s);
	static const QRegularExpression bordes(u"^[\\s\\-–—:;,.·•*|()\\[\\]]+|[\\s\\-–—:;,·•*|(\\[]+$"_s);
	t.replace(puntos, u" "_s);
	t.remove(bordes);
	return t.simplified();
}

bool esFecha(const QString &t)
{
	static const QRegularExpression fecha(
		u"\\b\\d{1,2}\\s*(?:[/\\-]\\s*\\d{1,2}\\s*[/\\-]\\s*\\d{2,4}|de\\s+(?:enero|febrero|marzo|abril|mayo|"
		"junio|julio|agosto|septiembre|setiembre|octubre|noviembre|diciembre))\\b"_s,
		QRegularExpression::CaseInsensitiveOption);
	return fecha.match(t).hasMatch();
}

bool esEncabezado(const QString &t)
{
	const QString s = sinAdornos(t);
	static const QRegularExpression re(u"^(programa|orden del (culto|servicio)|culto (de|del)|programacion|bienvenidos$)"_s);
	return re.match(s).hasMatch();
}

// Si la línea se entiende sola: sirve para saber si dos columnas son dos listas.
bool seEntiendeSola(const QString &t)
{
	static const QRegularExpression partes(
		u"^(oracion|himno|canto|lectura|sermon|mensaje|anuncios|ofrenda|diezmos|bienvenida|alabanza|despedida|"
		"doxologia|especial|video|escuela|testimonio|momento|predicacion|bendicion|invocacion|apertura|cierre)\\b"_s);
	return partes.match(sinAdornos(t)).hasMatch() || !himnosEn(t).isEmpty() || !citasEn(t).isEmpty();
}

void porFilas(QList<LineaLeida> &lineas)
{
	std::stable_sort(lineas.begin(), lineas.end(), [](const LineaLeida &a, const LineaLeida &b) {
		return a.caja.center().y() < b.caja.center().y();
	});
	QList<LineaLeida> filas;
	QList<LineaLeida> fila;
	const auto cerrar = [&] {
		if (fila.isEmpty())
			return;
		std::stable_sort(fila.begin(), fila.end(),
						 [](const LineaLeida &a, const LineaLeida &b) { return a.caja.x() < b.caja.x(); });
		LineaLeida una = fila.first();
		for (int i = 1; i < fila.size(); ++i) {
			una.texto += u' ' + fila.at(i).texto;
			una.caja = una.caja.united(fila.at(i).caja);
		}
		filas.append(una);
		fila.clear();
	};
	for (const LineaLeida &l : std::as_const(lineas)) {
		if (!fila.isEmpty() && std::abs(l.caja.center().y() - fila.first().caja.center().y()) >
								   0.6 * std::min(l.caja.height(), fila.first().caja.height()))
			cerrar();
		fila.append(l);
	}
	cerrar();
	lineas = filas;
}

// Dos listas una al lado de la otra se leen una tras otra; una tabla, por filas.
QList<LineaLeida> ordenar(QList<LineaLeida> lineas)
{
	if (lineas.isEmpty() || std::ranges::any_of(lineas, [](const LineaLeida &l) { return l.caja.isEmpty(); }))
		return lineas;
	QRectF todo;
	for (const LineaLeida &l : std::as_const(lineas))
		todo = todo.united(l.caja);
	// El hueco vertical: donde empiezan las de la derecha sin que las cruce casi ninguna.
	for (const double parte : {0.5, 0.45, 0.55, 0.4, 0.6, 0.35, 0.65}) {
		const double x = todo.x() + todo.width() * parte;
		QList<LineaLeida> izquierda, derecha, cruzan;
		for (const LineaLeida &l : std::as_const(lineas))
			(l.caja.right() <= x ? izquierda : l.caja.x() >= x ? derecha : cruzan).append(l);
		if (izquierda.size() < 3 || derecha.size() < 3 || cruzan.size() > 2)
			continue;
		const auto solas = std::ranges::count_if(derecha, [](const LineaLeida &l) { return seEntiendeSola(l.texto); });
		if (solas * 2 < derecha.size())
			break;
		porFilas(izquierda);
		porFilas(derecha);
		porFilas(cruzan);
		// Los títulos a todo lo ancho, antes.
		return cruzan + izquierda + derecha;
	}
	porFilas(lineas);
	return lineas;
}

// «Himno» en una línea y «25» en la otra, o «Juan» y «3:16».
QList<LineaLeida> unirPartidas(const QList<LineaLeida> &lineas)
{
	static const QRegularExpression abierta(u"(?:(?<![\\p{L}])(?:himno|hno|h\\.)|[:\\-–#]|n[°º])\\s*$"_s,
											QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression numero(u"^\\s*[:\\-–#]?\\s*\\d"_s);
	static const QRegularExpression libro(u"(?<![\\p{L}])((?:[1-3]\\s*)?\\p{L}{4,})\\s*$"_s,
										  QRegularExpression::UseUnicodePropertiesOption);
	static const QRegularExpression capitulo(u"^\\s*\\d{1,3}\\s*(?:[:]\\s*\\d|$)"_s);
	QList<LineaLeida> salida;
	for (const LineaLeida &l : lineas) {
		if (!salida.isEmpty()) {
			const QString antes = salida.last().texto;
			const QRegularExpressionMatch m = libro.match(antes);
			if ((abierta.match(antes).hasMatch() && numero.match(l.texto).hasMatch()) ||
				(m.hasMatch() && capitulo.match(l.texto).hasMatch() && Libros::buscar(m.captured(1)))) {
				salida.last().texto += u' ' + l.texto;
				salida.last().caja = salida.last().caja.united(l.caja);
				continue;
			}
		}
		salida.append(l);
	}
	return salida;
}

} // namespace

QList<LineaLeida> lineasDeTexto(const QString &texto)
{
	QList<LineaLeida> lista;
	static const QRegularExpression salto(u"[\\r\\n]+"_s);
	for (const QString &l : texto.split(salto, Qt::SkipEmptyParts))
		if (!l.trimmed().isEmpty())
			lista.append({l.trimmed(), {}});
	return lista;
}

bool citaDeCapitulo(const QString &cita)
{
	static const QRegularExpression re(u"\\p{L}\\.?\\s*\\d{1,3}\\s*$"_s,
									   QRegularExpression::UseUnicodePropertiesOption);
	const std::optional<Cita> c = leerCita(cita);
	return c && Libros::capitulos(c->libro) > 1 && re.match(cita).hasMatch();
}

Propuesta puntoDeTexto(const QString &texto)
{
	const QString t = texto.simplified();
	Propuesta p;
	p.texto = p.leido = t;
	// «Himno 25», «25», «H 25», «#25».
	static const QRegularExpression himno(u"^(?:(?:himno|hno|h)\\.?\\s*)?#?\\s*(\\d{1,4})$"_s,
										  QRegularExpression::CaseInsensitiveOption);
	if (const QRegularExpressionMatch m = himno.match(t); m.hasMatch() && m.captured(1).toInt()) {
		p.tipo = TipoPunto::Himno;
		p.himno = m.captured(1).toInt();
		p.texto = u"Himno %1"_s.arg(p.himno);
		return p;
	}
	if (const std::optional<Cita> c = leerCita(t); c && std::ranges::any_of(t, [](QChar x) { return x.isDigit(); })) {
		p.tipo = TipoPunto::Lectura;
		return p;
	}
	return p;
}

QList<Propuesta> analizarPrograma(const QList<LineaLeida> &lineas, const TituloDeHimno &titulo)
{
	QList<Propuesta> salida;
	for (const LineaLeida &linea : unirPartidas(ordenar(lineas))) {
		const QString t = linea.texto.simplified();
		if (std::ranges::count_if(t, [](QChar c) { return c.isLetterOrNumber(); }) < 2)
			continue;
		QList<Hallado> hallados = himnosEn(t);
		for (const Hallado &h : citasEn(t)) {
			const bool encima = std::ranges::any_of(hallados, [&h](const Hallado &o) {
				return h.desde < o.desde + o.largo && o.desde < h.desde + h.largo;
			});
			if (!encima)
				hallados.append(h);
		}
		std::ranges::sort(hallados, {}, &Hallado::desde);
		if (hallados.isEmpty()) {
			Propuesta p;
			p.texto = limpiar(t);
			if (p.texto.size() < 2)
				continue;
			p.leido = t;
			p.caja = linea.caja;
			p.incluir = !esFecha(t) && !esEncabezado(t);
			// Poca letra para tanto signo: seguramente ruido de la foto.
			const auto letras = std::ranges::count_if(p.texto, [](QChar c) { return c.isLetter(); });
			if (letras * 10 < p.texto.size() * 6 && p.incluir) {
				p.duda = u"No se entiende bien."_s;
				p.incluir = letras >= 4;
			}
			salida.append(p);
			continue;
		}
		for (int i = 0; i < hallados.size(); ++i) {
			Propuesta p = hallados.at(i).propuesta;
			p.leido = t;
			p.caja = linea.caja;
			if (p.tipo == TipoPunto::Himno && titulo) {
				const QString oficial = titulo(p.himno);
				const int desde = hallados.at(i).desde + hallados.at(i).largo;
				const int hasta = i + 1 < hallados.size() ? hallados.at(i + 1).desde : int(t.size());
				// Si el programa trae el título, tiene que parecerse al del número.
				const QStringList leidas = sinAdornos(t.mid(desde, hasta - desde)).split(u' ', Qt::SkipEmptyParts);
				const QStringList suyas = sinAdornos(oficial).split(u' ', Qt::SkipEmptyParts);
				const auto comunes = std::ranges::count_if(
					leidas, [&suyas](const QString &w) { return w.size() > 3 && suyas.contains(w); });
				const auto largas = std::ranges::count_if(leidas, [](const QString &w) { return w.size() > 3; });
				if (oficial.isEmpty())
					p.duda = u"El himno %1 no está en el himnario."_s.arg(p.himno);
				else if (largas >= 2 && !comunes && p.duda.isEmpty())
					p.duda = u"Lo que acompaña al número no se parece al título."_s;
			}
			salida.append(p);
		}
	}
	return salida;
}
