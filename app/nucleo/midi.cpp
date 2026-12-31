#include "midi.h"

#include <QStringList>

using namespace Qt::StringLiterals;

std::optional<MensajeMidi> MensajeMidi::de(quint32 crudo)
{
	const int estado = crudo & 0xFF;
	const int tipo = estado & 0xF0;
	MensajeMidi m;
	m.canal = (estado & 0x0F) + 1;
	m.numero = (crudo >> 8) & 0x7F;
	m.valor = (crudo >> 16) & 0x7F;
	if (tipo == 0x90 || tipo == 0x80) {
		m.tipo = Tipo::Nota;
		if (tipo == 0x80)
			m.valor = 0;
	} else if (tipo == 0xB0) {
		m.tipo = Tipo::Mando;
	} else {
		return std::nullopt;
	}
	return m;
}

QString MensajeMidi::clave() const
{
	return u"%1:%2:%3"_s.arg(tipo == Tipo::Nota ? u"nota"_s : u"mando"_s).arg(canal).arg(numero);
}

QString nombreDeClaveMidi(const QString &clave)
{
	const QStringList p = clave.split(u':');
	if (p.size() != 3)
		return clave;
	return u"%1 %2 (canal %3)"_s.arg(p[0] == u"nota"_s ? u"Nota"_s : u"Mando"_s, p[2], p[1]);
}

bool esVolumenMidi(const QString &accion)
{
	return accion.startsWith(u"volumen:"_s);
}

QString claveMidiDe(const QJsonObject &asignacion, const QString &accion)
{
	for (auto it = asignacion.constBegin(); it != asignacion.constEnd(); ++it)
		if (it.value().toString() == accion)
			return it.key();
	return {};
}

void quitarMidi(QJsonObject &asignacion, const QString &accion)
{
	for (QString clave = claveMidiDe(asignacion, accion); !clave.isEmpty(); clave = claveMidiDe(asignacion, accion))
		asignacion.remove(clave);
}

void asignarMidi(QJsonObject &asignacion, const QString &clave, const QString &accion)
{
	quitarMidi(asignacion, accion);
	asignacion.insert(clave, accion);
}

std::optional<OrdenMidi> LectorMidi::leer(const QJsonObject &asignacion, const MensajeMidi &mensaje)
{
	const QString clave = mensaje.clave();
	const int antes = ultimos_.value(clave, 0);
	ultimos_.insert(clave, mensaje.valor);
	const QString accion = asignacion.value(clave).toString();
	if (accion.isEmpty())
		return std::nullopt;
	if (esVolumenMidi(accion)) {
		if (mensaje.tipo != MensajeMidi::Tipo::Mando)
			return std::nullopt;
		return OrdenMidi{accion, mensaje.valor / 127.0};
	}
	const bool pulsa = mensaje.tipo == MensajeMidi::Tipo::Nota ? mensaje.valor > 0
															   : mensaje.valor >= 64 && antes < 64;
	if (!pulsa)
		return std::nullopt;
	return OrdenMidi{accion, -1};
}
