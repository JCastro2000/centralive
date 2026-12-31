#include "atajos.h"

#include <QJsonArray>

using namespace Qt::StringLiterals;

namespace Atajos {

bool valeEnSegundoPlano(const QString &teclas)
{
	// Qt las escribe con los modificadores delante; la tecla «+» queda como «Ctrl++».
	const QStringList partes = teclas.split(u'+', Qt::SkipEmptyParts);
	if (partes.isEmpty())
		return false;
	for (const char16_t *m : {u"Ctrl", u"Alt", u"Meta"})
		if (teclas.startsWith(QString::fromUtf16(m) + u'+') || teclas.contains(u'+' + QString::fromUtf16(m) + u'+'))
			return true;
	const QString &tecla = partes.last();
	if (teclas.endsWith(u'+') || !tecla.startsWith(u'F'))
		return false;
	const int n = tecla.mid(1).toInt();
	return n >= 1 && n <= 24;
}

QList<Atajo> deFabrica(const QString &accion)
{
	// Pocos y conocidos. Transmitir y grabar no tienen: un golpe de teclado no los toca.
	if (accion == u"lanzar"_s)
		return {{u"Space"_s}};
	if (accion == u"deshacer"_s)
		return {{u"Ctrl+Z"_s}};
	if (accion == u"rehacer"_s)
		return {{u"Ctrl+Y"_s}, {u"Ctrl+Shift+Z"_s}};
	if (accion == u"guardar"_s)
		return {{u"Ctrl+S"_s}};
	if (accion == u"patente"_s)
		return {{u"Ctrl+P"_s}};
	if (accion == u"atajos"_s)
		return {{u"Ctrl+Shift+A"_s}};
	if (accion == u"repeticion:guardar"_s)
		return {{u"Ctrl+R"_s}};
	// Las teclas que envían los mandos de presentaciones.
	if (accion == u"letra:siguiente"_s)
		return {{u"PgDown"_s}};
	if (accion == u"letra:anterior"_s)
		return {{u"PgUp"_s}};
	if (accion == u"culto:siguiente"_s)
		return {{u"Ctrl+Right"_s}};
	if (accion == u"culto:anterior"_s)
		return {{u"Ctrl+Left"_s}};
	if (accion == u"automatizacion:cancelar"_s)
		return {{u"Esc"_s}};
	if (accion == u"himnos"_s)
		return {{u"Ctrl+H"_s}};
	if (accion == u"verTodo"_s)
		return {{u"Ctrl+T"_s}};
	if (accion.startsWith(u"previo:"_s)) {
		const int n = accion.mid(7).toInt();
		if (n >= 1 && n <= entradas)
			return {{u"F%1"_s.arg(n)}};
	}
	return {};
}

QList<Atajo> de(const QJsonObject &cambios, const QString &accion)
{
	const auto it = cambios.constFind(accion);
	if (it == cambios.constEnd())
		return deFabrica(accion);
	QList<Atajo> lista;
	for (const QJsonValue &v : it->toArray()) {
		const QJsonObject o = v.toObject();
		const Atajo a{o[u"teclas"_s].toString(), o[u"global"_s].toBool()};
		if (!a.teclas.isEmpty() && lista.size() < porAccion)
			lista.append(a);
	}
	return lista;
}

void poner(QJsonObject &cambios, const QString &accion, const QList<Atajo> &atajos)
{
	if (atajos == deFabrica(accion)) {
		cambios.remove(accion);
		return;
	}
	QJsonArray lista;
	for (const Atajo &a : atajos)
		lista.append(QJsonObject{{u"teclas"_s, a.teclas}, {u"global"_s, a.global}});
	cambios.insert(accion, lista);
}

QString usadoPor(const QJsonObject &cambios, const QStringList &acciones, const QString &teclas, const QString &menos)
{
	for (const QString &accion : acciones) {
		if (accion == menos)
			continue;
		for (const Atajo &a : de(cambios, accion))
			if (a.teclas.compare(teclas, Qt::CaseInsensitive) == 0)
				return accion;
	}
	return {};
}

} // namespace Atajos
