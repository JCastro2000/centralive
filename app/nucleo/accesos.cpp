#include "accesos.h"

#include <QCryptographicHash>
#include <QRandomGenerator>

using namespace Qt::StringLiterals;

namespace {

// Sin salir antes al primer carácter distinto: el tiempo no dice cuánto se acertó.
bool iguales(const QString &a, const QString &b)
{
	const QByteArray x = QCryptographicHash::hash(a.toUtf8(), QCryptographicHash::Sha256);
	const QByteArray y = QCryptographicHash::hash(b.toUtf8(), QCryptographicHash::Sha256);
	int distinto = 0;
	for (int i = 0; i < x.size(); ++i)
		distinto |= x[i] ^ y[i];
	return distinto == 0;
}

QByteArray fichaNueva()
{
	quint32 azar[8];
	QRandomGenerator::system()->fillRange(azar);
	return QByteArray(reinterpret_cast<const char *>(azar), sizeof(azar)).toHex();
}

} // namespace

QString nombreDeNivel(Acceso nivel)
{
	return nivel == Acceso::Operador ? u"Operador"_s : nivel == Acceso::Ayudante ? u"Ayudante"_s : QString();
}

Acceso nivelDeOrden(const QString &orden)
{
	static const QHash<QString, Acceso> ordenes{
		{u"himno.poner"_s, Acceso::Ayudante},     {u"biblia.poner"_s, Acceso::Ayudante},
		{u"letra.quitar"_s, Acceso::Ayudante},    {u"patente.mostrar"_s, Acceso::Ayudante},
		{u"patente.quitar"_s, Acceso::Ayudante},  {u"lanzar"_s, Acceso::Operador},
		{u"video.reproducir"_s, Acceso::Operador}, {u"video.inicio"_s, Acceso::Operador},
		{u"negro"_s, Acceso::Operador},           {u"logo"_s, Acceso::Operador},
		{u"camara.posicion"_s, Acceso::Operador}, {u"camara.detener"_s, Acceso::Operador},
		{u"camara.alternar"_s, Acceso::Operador},
		{u"seguimiento.pausar"_s, Acceso::Operador}, {u"orden.siguiente"_s, Acceso::Operador},
		{u"orden.anterior"_s, Acceso::Operador},     {u"orden.punto"_s, Acceso::Operador},
		{u"automatizacion.ejecutar"_s, Acceso::Operador},
		{u"automatizacion.detener"_s, Acceso::Operador},
		{u"retorno.previo"_s, Acceso::Operador},  {u"retorno.igual"_s, Acceso::Operador},
		{u"retorno.negro"_s, Acceso::Operador},
	};
	return ordenes.value(orden, Acceso::Ninguno);
}

Acceso nivelDeConsulta(const QString &consulta)
{
	if (consulta == u"himnos"_s || consulta == u"himno"_s || consulta == u"biblia"_s)
		return Acceso::Ayudante;
	if (consulta == u"miniatura"_s)
		return Acceso::Operador;
	return Acceso::Ninguno;
}

QString nombreLimpioDePersona(const QString &nombre)
{
	QString limpio;
	for (const QChar c : nombre.simplified())
		if (c.isLetterOrNumber() || c.isSpace() || c == u'.' || c == u'-' || c == u'\'')
			limpio += c;
	limpio = limpio.left(30).trimmed();
	return limpio.isEmpty() ? u"Sin nombre"_s : limpio;
}

QString claveNueva(int largo)
{
	static const QString letras = u"abcdefghijkmnpqrstuvwxyz23456789"_s;
	QString clave;
	for (int i = 0; i < largo; ++i)
		clave += letras.at(QRandomGenerator::system()->bounded(int(letras.size())));
	return clave;
}

QString motivoDeClaves(const QString &ayudante, const QString &operador)
{
	if (ayudante.size() < Accesos::claveMinima || operador.size() < Accesos::claveMinima)
		return u"Cada clave necesita al menos %1 caracteres."_s.arg(Accesos::claveMinima);
	if (ayudante == operador)
		return u"La clave de Ayudante y la de Operador tienen que ser distintas."_s;
	return {};
}

void Accesos::ponerClaves(const QString &ayudante, const QString &operador)
{
	if (ayudante == ayudante_ && operador == operador_)
		return;
	ayudante_ = ayudante;
	operador_ = operador;
	sesiones_.clear();
}

Accesos::Resultado Accesos::entrar(const QString &ip, const QString &clave, const QString &nombre, qint64 ahora)
{
	if (bloqueado(ip))
		return {{}, Acceso::Ninguno, u"Este equipo está bloqueado."_s, 403};
	Intentos &i = intentos_[ip];
	recientes_.removeIf([ahora](qint64 t) { return ahora - t > 10 * 60 * 1000; });
	if (ahora < i.hasta || recientes_.size() >= intentosEnTotal)
		return {{}, Acceso::Ninguno, u"Demasiados intentos. Espera unos minutos."_s, 429};
	if (ahora - i.ultimo > esperaMs)
		i.fallos = 0;
	Acceso nivel = Acceso::Ninguno;
	// Se comparan las dos siempre.
	const bool esOperador = iguales(clave, operador_) && !operador_.isEmpty();
	const bool esAyudante = iguales(clave, ayudante_) && !ayudante_.isEmpty();
	if (esOperador)
		nivel = Acceso::Operador;
	else if (esAyudante)
		nivel = Acceso::Ayudante;
	if (nivel == Acceso::Ninguno) {
		i.ultimo = ahora;
		recientes_.append(ahora);
		if (++i.fallos >= intentosPorEquipo) {
			i.hasta = ahora + esperaMs;
			i.fallos = 0;
		}
		return {{}, Acceso::Ninguno, u"Clave incorrecta."_s, 401};
	}
	intentos_.remove(ip);
	sesiones_.removeIf([ahora](const auto &s) { return ahora - s.value().vistoMs > duracionMs; });
	if (sesiones_.size() >= sesionesMaximas) {
		// Sale la que hace más que no se ve.
		auto vieja = sesiones_.begin();
		for (auto s = sesiones_.begin(); s != sesiones_.end(); ++s)
			if (s->vistoMs < vieja->vistoMs)
				vieja = s;
		sesiones_.erase(vieja);
	}
	const QByteArray ficha = fichaNueva();
	sesiones_.insert(ficha, {++siguiente_, nombreLimpioDePersona(nombre), ip, nivel, ahora});
	return {QString::fromLatin1(ficha), nivel, {}, 200};
}

const Conectado *Accesos::sesion(const QByteArray &ficha, const QString &ip, qint64 ahora)
{
	const auto s = sesiones_.find(ficha);
	if (ficha.isEmpty() || s == sesiones_.end())
		return nullptr;
	if (ahora - s->vistoMs > duracionMs || bloqueado(ip)) {
		sesiones_.erase(s);
		return nullptr;
	}
	if (s->ip != ip)
		return nullptr;
	s->vistoMs = ahora;
	return &*s;
}

void Accesos::salir(const QByteArray &ficha)
{
	sesiones_.remove(ficha);
}

QList<Conectado> Accesos::conectados(qint64 ahora)
{
	sesiones_.removeIf([ahora](const auto &s) { return ahora - s.value().vistoMs > duracionMs; });
	QList<Conectado> lista = sesiones_.values();
	std::ranges::sort(lista, {}, &Conectado::id);
	return lista;
}

void Accesos::expulsar(quint64 id)
{
	sesiones_.removeIf([id](const auto &s) { return s.value().id == id; });
}

void Accesos::bloquear(const QString &ip)
{
	if (!bloqueado(ip))
		bloqueados_.append(ip);
	sesiones_.removeIf([&ip](const auto &s) { return s.value().ip == ip; });
}
