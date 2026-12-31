#include "himnos.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

constexpr qint64 maximoBytes = 20 * 1024 * 1024;
constexpr int maximoHimnos = 5000;
constexpr int maximoDiapositivas = 300;

QString ordinal(int n)
{
	static const QStringList nombres{u"primera"_s, u"segunda"_s, u"tercera"_s, u"cuarta"_s,
									 u"quinta"_s,  u"sexta"_s,   u"séptima"_s, u"octava"_s};
	return n <= nombres.size() ? nombres.at(n - 1) + u" parte"_s : u"parte %1"_s.arg(n);
}

QJsonObject aJson(const Himno &h)
{
	return {{u"numero"_s, h.numero},
			{u"titulo"_s, h.titulo},
			{u"autor"_s, h.autor},
			{u"diapositivas"_s, QJsonArray::fromStringList(h.diapositivas)}};
}

std::optional<Himno> deJson(const QJsonObject &o)
{
	Himno h;
	h.numero = o[u"numero"_s].toInt();
	h.titulo = o[u"titulo"_s].toString().trimmed();
	h.autor = o[u"autor"_s].toString();
	const QJsonArray partes = o[u"diapositivas"_s].toArray();
	if (h.numero < 1 || h.numero > 99999 || partes.size() > maximoDiapositivas)
		return std::nullopt;
	for (const QJsonValue &v : partes)
		if (const QString texto = v.toString().trimmed(); !texto.isEmpty())
			h.diapositivas.append(texto);
	if (h.diapositivas.isEmpty())
		return std::nullopt;
	return h;
}

bool escribir(const QString &ruta, const QByteArray &datos)
{
	QSaveFile f(ruta);
	return f.open(QIODevice::WriteOnly) && f.write(datos) == datos.size() && f.commit();
}

} // namespace

QList<Parte> partesDe(const Himno &himno)
{
	static const QRegularExpression numerada(u"^\\s*(\\d{1,2})\\s*[\\.\\)]\\s*"_s);
	static const QRegularExpression coro(u"^\\s*coro\\s*[:\\.]?\\s*"_s, QRegularExpression::CaseInsensitiveOption);
	QHash<QString, int> veces;
	for (const QString &d : himno.diapositivas)
		++veces[sinAdornos(d)];

	struct Trozo {
		bool coro;
		int estrofa;
		QString texto;
		int bloque;
	};
	QList<Trozo> trozos;
	int estrofa = 0, bloque = 0;
	// Con estrofas numeradas, lo que sigue sin número tras el coro es de la misma estrofa.
	const bool numeradas = std::any_of(himno.diapositivas.cbegin(), himno.diapositivas.cend(),
									   [](const QString &d) { return numerada.match(d).hasMatch(); });
	for (const QString &diapositiva : himno.diapositivas) {
		QString texto = diapositiva.trimmed();
		const QRegularExpressionMatch n = numerada.match(texto);
		const QRegularExpressionMatch c = coro.match(texto);
		const bool esCoro = !n.hasMatch() && (c.hasMatch() || veces.value(sinAdornos(diapositiva)) > 1);
		bool nuevo = trozos.isEmpty() || trozos.last().coro != esCoro;
		if (n.hasMatch()) {
			texto = texto.mid(n.capturedLength());
			estrofa = n.captured(1).toInt();
			nuevo = true;
		} else if (esCoro) {
			texto = texto.mid(c.hasMatch() ? c.capturedLength() : 0);
		} else if (nuevo && (!numeradas || !estrofa)) {
			++estrofa;
		}
		if (nuevo)
			++bloque;
		// Las pocas que traen más de dos líneas se parten de dos en dos.
		const QStringList lineas = texto.split(u'\n', Qt::SkipEmptyParts);
		for (qsizetype i = 0; i < lineas.size(); i += 2)
			trozos.append({esCoro, estrofa, lineas.mid(i, 2).join(u'\n').trimmed(), bloque});
	}

	QHash<int, int> enBloque, puestas;
	for (const Trozo &t : trozos)
		++enBloque[t.bloque];
	QList<Parte> partes;
	for (const Trozo &t : trozos) {
		QString nombre = t.coro ? u"Coro"_s : u"Estrofa %1"_s.arg(t.estrofa);
		if (enBloque.value(t.bloque) > 1)
			nombre += u" · "_s + ordinal(++puestas[t.bloque]);
		partes.append({nombre, t.texto});
	}
	return partes;
}

QString sinAdornos(const QString &texto)
{
	const QString suelto = texto.normalized(QString::NormalizationForm_D);
	QString limpio;
	limpio.reserve(suelto.size());
	bool espacio = false;
	for (const QChar c : suelto) {
		if (c.isLetterOrNumber()) {
			if (espacio && !limpio.isEmpty())
				limpio += u' ';
			espacio = false;
			limpio += c.toCaseFolded();
		} else if (!c.isMark()) {
			espacio = true;
		}
	}
	return limpio;
}

QList<Himno> leerHimnario(const QByteArray &datos, QString *motivo)
{
	const auto fallo = [motivo](const QString &texto) {
		if (motivo)
			*motivo = texto;
		return QList<Himno>();
	};
	if (datos.size() > maximoBytes)
		return fallo(u"El archivo es demasiado grande para ser un himnario."_s);
	const QJsonDocument documento = QJsonDocument::fromJson(datos);
	if (!documento.isArray() || documento.array().isEmpty() || documento.array().size() > maximoHimnos)
		return fallo(u"El archivo no es un himnario: se espera la lista de himnos en JSON."_s);
	QList<Himno> himnos;
	QHash<int, bool> vistos;
	for (const QJsonValue &v : documento.array()) {
		const std::optional<Himno> h = deJson(v.toObject());
		if (!h || vistos.contains(h->numero))
			return fallo(u"El himnario está dañado: el himno en la posición %1 no tiene número y letra, o su número "
						 "está repetido."_s.arg(himnos.size() + 1));
		vistos.insert(h->numero, true);
		himnos.append(*h);
	}
	return himnos;
}

Himnario::Himnario(const QString &carpeta) : carpeta_(carpeta + u"/himnos"_s)
{
	cargar();
}

void Himnario::cargar()
{
	original_.clear();
	cambios_.clear();
	aviso_.clear();
	// Si el himnario se dañó, vale la copia de antes.
	bool danado = false;
	for (const QString &nombre : {u"/himnario.json"_s, u"/himnario.json.bak"_s}) {
		QFile f(carpeta_ + nombre);
		if (!f.open(QIODevice::ReadOnly))
			continue;
		QString motivo;
		const QList<Himno> himnos = leerHimnario(f.read(maximoBytes + 1), &motivo);
		if (himnos.isEmpty()) {
			danado = true;
			aviso_ = motivo;
			continue;
		}
		for (const Himno &h : himnos)
			original_.insert(h.numero, h);
		if (danado || nombre.endsWith(u".bak"_s))
			aviso_ = u"El himnario estaba dañado: se usa la copia anterior."_s;
		break;
	}
	// Si los cambios se dañaron, vale la copia de antes.
	for (const QString &nombre : {u"/cambios.json"_s, u"/cambios.json.bak"_s}) {
		QFile f(carpeta_ + nombre);
		if (!f.open(QIODevice::ReadOnly))
			continue;
		const QJsonDocument d = QJsonDocument::fromJson(f.read(maximoBytes));
		if (!d.isObject()) {
			aviso_ = u"Los cambios de los himnos estaban dañados: se recupera la copia anterior."_s;
			continue;
		}
		const QJsonObject o = d.object();
		for (auto it = o.constBegin(); it != o.constEnd(); ++it)
			if (const int numero = it.key().toInt(); numero > 0) {
				if (it->isNull())
					cambios_.insert(numero, std::nullopt);
				else if (const std::optional<Himno> h = deJson(it->toObject()))
					cambios_.insert(numero, h);
			}
		break;
	}
	componer();
}

// Guarda como .bak lo que hay, solo si se puede leer: una copia dañada no pisa una buena.
static void respaldar(const QString &ruta, bool (*sirve)(const QByteArray &))
{
	QFile f(ruta);
	if (!f.open(QIODevice::ReadOnly) || !sirve(f.read(maximoBytes + 1)))
		return;
	f.close();
	QFile::remove(ruta + u".bak"_s);
	QFile::copy(ruta, ruta + u".bak"_s);
}

static bool esHimnario(const QByteArray &datos)
{
	QString motivo;
	return !leerHimnario(datos, &motivo).isEmpty();
}

static bool sonCambios(const QByteArray &datos)
{
	return QJsonDocument::fromJson(datos).isObject();
}

void Himnario::componer()
{
	himnos_.clear();
	indice_.clear();
	for (auto it = original_.constBegin(); it != original_.constEnd(); ++it)
		himnos_.insert(it.key(), it.value());
	for (auto it = cambios_.constBegin(); it != cambios_.constEnd(); ++it) {
		if (it.value())
			himnos_.insert(it.key(), *it.value());
		else
			himnos_.remove(it.key());
	}
	for (const Himno &h : std::as_const(himnos_)) {
		QStringList letra;
		for (const Parte &p : partesDe(h))
			letra.append(p.texto);
		indice_.insert(h.numero, {sinAdornos(h.titulo), sinAdornos(letra.join(u' '))});
	}
}

QString Himnario::importar(const QString &ruta)
{
	QFile f(ruta);
	if (!f.open(QIODevice::ReadOnly))
		return u"No se puede abrir el archivo."_s;
	const QByteArray datos = f.read(maximoBytes + 1);
	QString motivo;
	if (leerHimnario(datos, &motivo).isEmpty())
		return motivo;
	QDir().mkpath(carpeta_);
	const QString destino = carpeta_ + u"/himnario.json"_s;
	respaldar(destino, esHimnario);
	if (!escribir(destino, datos))
		return u"No se pudo guardar en la carpeta del programa."_s;
	// Desde el primero hay una copia a la que volver.
	if (!QFile::exists(destino + u".bak"_s))
		QFile::copy(destino, destino + u".bak"_s);
	cargar();
	return {};
}

const Himno *Himnario::buscar(int numero) const
{
	const auto it = himnos_.constFind(numero);
	return it == himnos_.constEnd() ? nullptr : &it.value();
}

QList<int> Himnario::buscar(const QString &texto, int maximo) const
{
	const QString que = sinAdornos(texto);
	QList<int> lista;
	if (que.isEmpty())
		return lista;
	bool esNumero = false;
	const int numero = que.toInt(&esNumero);
	if (esNumero && himnos_.contains(numero))
		lista.append(numero);
	for (const bool enTitulo : {true, false})
		for (auto it = indice_.constBegin(); it != indice_.constEnd() && lista.size() < maximo; ++it)
			if ((enTitulo ? it->titulo : it->letra).contains(que) && !lista.contains(it.key()))
				lista.append(it.key());
	return lista;
}

int Himnario::siguienteNumero() const
{
	return himnos_.isEmpty() ? 1 : himnos_.lastKey() + 1;
}

QString Himnario::escribirCambios(const QMap<int, std::optional<Himno>> &antes)
{
	QJsonObject o;
	for (auto it = cambios_.constBegin(); it != cambios_.constEnd(); ++it)
		o.insert(QString::number(it.key()), it.value() ? QJsonValue(aJson(*it.value())) : QJsonValue());
	QDir().mkpath(carpeta_);
	const QString destino = carpeta_ + u"/cambios.json"_s;
	respaldar(destino, sonCambios);
	const bool escrito = escribir(destino, QJsonDocument(o).toJson());
	if (!escrito)
		cambios_ = antes;
	componer();
	return escrito ? QString() : u"No se pudo guardar el cambio."_s;
}

QString Himnario::guardar(const Himno &himno)
{
	const std::optional<Himno> h = deJson(aJson(himno));
	if (!h)
		return u"El himno necesita un número y al menos una parte con letra."_s;
	const auto antes = cambios_;
	// Igual que el original: no hay nada que guardar aparte.
	if (original_.value(h->numero) == *h)
		cambios_.remove(h->numero);
	else
		cambios_.insert(h->numero, h);
	return escribirCambios(antes);
}

QString Himnario::quitar(int numero)
{
	const auto antes = cambios_;
	if (original_.contains(numero))
		cambios_.insert(numero, std::nullopt);
	else
		cambios_.remove(numero);
	return escribirCambios(antes);
}

QString Himnario::volverAlOriginal(int numero)
{
	if (!original_.contains(numero))
		return u"Ese himno no está en el himnario original."_s;
	const auto antes = cambios_;
	cambios_.remove(numero);
	return escribirCambios(antes);
}
