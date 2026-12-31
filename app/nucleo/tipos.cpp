#include "tipos.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QJsonDocument>
#include <QUrl>

#include <algorithm>

using namespace Qt::StringLiterals;

int siguienteElemento(const QList<Elemento> &elementos, int desde, int paso, bool vuelta)
{
	const int n = int(elementos.size());
	int i = desde;
	for (int vistos = 0; vistos < n; ++vistos) {
		i += paso;
		if (i < 0 || i >= n) {
			if (!vuelta)
				return -1;
			i = paso > 0 ? 0 : n - 1;
		}
		if (elementos.at(i).activo)
			return i;
	}
	return -1;
}

QString textoCuenta(qint64 ms)
{
	const qint64 s = (std::max<qint64>(0, ms) + 999) / 1000;
	const QString segundos = u"%1"_s.arg(s % 60, 2, 10, u'0');
	if (s < 3600)
		return u"%1:%2"_s.arg(s / 60).arg(segundos);
	return u"%1:%2:%3"_s.arg(s / 3600).arg(s / 60 % 60, 2, 10, u'0').arg(segundos);
}

QTime horaDe(const QString &texto)
{
	const QTime sinSegundos = QTime::fromString(texto.trimmed(), u"H:mm"_s);
	return sinSegundos.isValid() ? sinSegundos : QTime::fromString(texto.trimmed(), u"H:mm:ss"_s);
}

qint64 restanteHasta(const QTime &ahora, const QTime &hora)
{
	return hora.isValid() ? std::max(0, ahora.msecsTo(hora)) : 0;
}

qint64 duracionDeCuenta(const QJsonObject &ajustes)
{
	return qint64(std::clamp(ajustes[u"segundos"_s].toInt(cuentaPredeterminadaS), 1, 24 * 3600)) * 1000;
}

QString textoDeCuenta(const QJsonObject &ajustes, qint64 restanteMs)
{
	const QString final = ajustes[u"textoFinal"_s].toString();
	return restanteMs <= 0 && !final.isEmpty() ? final : textoCuenta(restanteMs);
}

// Dónde está «usuario:clave@»: desde «desde», hasta «fin» (la arroba). No se usa QUrl
// porque reescribe la dirección, y tiene que volver a quedar como se escribió.
static bool credencialesEn(const QString &d, qsizetype *desde, qsizetype *fin)
{
	const qsizetype esquema = d.indexOf(u"://"_s);
	if (esquema < 0)
		return false;
	*desde = esquema + 3;
	const auto arrobaAntesDe = [&d, desde](qsizetype limite) {
		if (limite < 0)
			limite = d.size();
		return limite > *desde ? d.lastIndexOf(u'@', limite - 1) : -1;
	};
	// Una clave puede llevar «?» o «#» sin escapar; lo de después de «?x=» ya no es la clave.
	*fin = arrobaAntesDe(d.indexOf(u'/', *desde));
	static const QRegularExpression consulta(u"\\?[^@]*="_s);
	if (*fin >= *desde && d.mid(*desde, *fin - *desde).contains(consulta))
		*fin = arrobaAntesDe(d.indexOf(u'?', *desde));
	return *fin >= *desde;
}

static const QString tapado = u"***"_s;

static const QRegularExpression &parametroSecreto()
{
	// También en la ruta: hay cámaras con «/user=admin&password=…».
	static const QRegularExpression r(u"(?<=[?&/;])(token|password|passphrase|pass|pwd|key|auth|secret)="_s,
									  QRegularExpression::CaseInsensitiveOption);
	return r;
}

// Dónde acaba el valor. En la consulta solo lo corta «&»: un token puede llevar «/».
static qsizetype finDeValor(const QString &d, qsizetype desde)
{
	const qsizetype pregunta = d.indexOf(u'?');
	const bool enLaRuta = pregunta < 0 || desde <= pregunta;
	qsizetype i = desde;
	while (i < d.size() && d[i] != u'&' && !(enLaRuta && (d[i] == u'/' || d[i] == u'?')))
		++i;
	return i;
}

Direccion separarDireccion(const QString &direccion, const QList<QPair<QString, QString>> &anteriores)
{
	QString texto = direccion.trimmed();
	Direccion d;
	qsizetype desde = 0, arroba = 0;
	if (credencialesEn(texto, &desde, &arroba)) {
		const QString credenciales = texto.mid(desde, arroba - desde);
		const qsizetype dos = credenciales.indexOf(u':');
		const auto leer = [](const QString &t) { return QUrl::fromPercentEncoding(t.toUtf8()); };
		d.usuario = leer(dos < 0 ? credenciales : credenciales.left(dos));
		if (dos >= 0)
			d.clave = leer(credenciales.mid(dos + 1));
		texto.remove(desde, arroba + 1 - desde);
	}
	QList<QPair<QString, QString>> quedan = anteriores;
	qsizetype posicion = 0;
	while (true) {
		const QRegularExpressionMatch m = parametroSecreto().match(texto, posicion);
		if (!m.hasMatch())
			break;
		const qsizetype valor = m.capturedEnd();
		const qsizetype fin = finDeValor(texto, valor);
		posicion = valor;
		if (fin == valor)
			continue;
		const QString nombre = m.captured(1);
		QString secreto = texto.mid(valor, fin - valor);
		// El que no se tocó sigue valiendo lo que valía.
		const auto antes = std::ranges::find_if(quedan, [&nombre](const auto &p) {
			return p.first.compare(nombre, Qt::CaseInsensitive) == 0;
		});
		if (secreto == tapado)
			secreto = antes == quedan.end() ? QString() : antes->second;
		if (antes != quedan.end())
			quedan.erase(antes);
		d.secretos.append({nombre, secreto});
		texto.replace(valor, fin - valor, tapado);
		posicion = valor + tapado.size();
	}
	d.limpia = texto;
	return d;
}

QString conCredenciales(const Direccion &d)
{
	QString texto = d.limpia;
	QList<QPair<QString, QString>> quedan = d.secretos;
	bool conFrase = false;
	qsizetype posicion = 0;
	while (true) {
		const QRegularExpressionMatch m = parametroSecreto().match(texto, posicion);
		if (!m.hasMatch())
			break;
		const qsizetype valor = m.capturedEnd();
		posicion = valor;
		conFrase |= m.captured(1).compare(u"passphrase"_s, Qt::CaseInsensitive) == 0;
		if (quedan.isEmpty() || texto.mid(valor, finDeValor(texto, valor) - valor) != tapado)
			continue;
		const QString secreto = quedan.takeFirst().second;
		texto.replace(valor, tapado.size(), secreto);
		posicion = valor + secreto.size();
	}
	const auto escrito = [](const QString &t) {
		return QString::fromLatin1(QUrl::toPercentEncoding(t, "!$'()*+,;="));
	};
	if (texto.startsWith(u"srt:"_s, Qt::CaseInsensitive)) {
		if (!d.clave.isEmpty() && !conFrase)
			texto += (texto.contains(u'?') ? u"&passphrase="_s : u"?passphrase="_s) + escrito(d.clave);
		return texto;
	}
	const qsizetype esquema = texto.indexOf(u"://"_s);
	if (esquema >= 0 && (!d.usuario.isEmpty() || !d.clave.isEmpty())) {
		QString credenciales = escrito(d.usuario);
		if (!d.clave.isEmpty())
			credenciales += u':' + escrito(d.clave);
		texto.insert(esquema + 3, credenciales + u'@');
	}
	return texto;
}

QString textoDeSecretos(const QList<QPair<QString, QString>> &secretos)
{
	if (secretos.isEmpty())
		return {};
	QJsonArray lista;
	for (const auto &[nombre, valor] : secretos)
		lista.append(QJsonArray{nombre, valor});
	return QString::fromUtf8(QJsonDocument(lista).toJson(QJsonDocument::Compact));
}

QList<QPair<QString, QString>> secretosDeTexto(const QString &texto)
{
	QList<QPair<QString, QString>> secretos;
	for (const QJsonValue &v : QJsonDocument::fromJson(texto.toUtf8()).array())
		secretos.append({v.toArray().at(0).toString(), v.toArray().at(1).toString()});
	return secretos;
}

QList<Persona> personas(const QJsonObject &ajustes)
{
	QList<Persona> lista;
	for (const QJsonValue &v : ajustes[u"personas"_s].toArray())
		lista.append({v[u"nombre"_s].toString(), v[u"cargo"_s].toString()});
	return lista;
}

int personaActual(const QJsonObject &ajustes)
{
	const int n = int(ajustes[u"personas"_s].toArray().size());
	return n ? std::clamp(ajustes[u"actual"_s].toInt(), 0, n - 1) : -1;
}

QJsonObject conPersonas(QJsonObject ajustes, const QList<Persona> &lista, int actual)
{
	QJsonArray a;
	for (const Persona &p : lista)
		a.append(QJsonObject{{u"nombre"_s, p.nombre}, {u"cargo"_s, p.cargo}});
	ajustes[u"personas"_s] = a;
	ajustes[u"actual"_s] = std::clamp(actual, 0, std::max(0, int(lista.size()) - 1));
	return ajustes;
}
