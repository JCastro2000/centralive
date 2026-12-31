#include "historial.h"

using namespace Qt::StringLiterals;

void Historial::anotar(const QString &accion, const Proyecto &antes)
{
	if (antes == sesion_.proyecto())
		return;
	deshacer_.append({accion, antes});
	if (deshacer_.size() > maximo)
		deshacer_.removeFirst();
	rehacer_.clear();
}

QString Historial::deshacer()
{
	return puedeDeshacer() ? pasar(deshacer_, rehacer_) : u"No hay nada que deshacer."_s;
}

QString Historial::rehacer()
{
	return puedeRehacer() ? pasar(rehacer_, deshacer_) : u"No hay nada que rehacer."_s;
}

QString Historial::pasar(QList<Paso> &desde, QList<Paso> &hacia)
{
	const Paso actual{desde.last().accion, sesion_.proyecto()};
	const QString motivo = sesion_.restaurar(desde.last().proyecto);
	if (motivo.isEmpty()) {
		desde.removeLast();
		hacia.append(actual);
	}
	return motivo;
}
