#include "culto.h"

#include <QJsonArray>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

// En el orden de las enumeraciones.
const QStringList destinos{u"habitual"_s, u"youtube"_s, u"sala"_s, u"ambas"_s, u"pantalla"_s};
const QStringList puntos{u"texto"_s, u"himno"_s, u"lectura"_s, u"entrada"_s, u"automatizacion"_s};
const QStringList nombresDeRol{u""_s, u"general"_s, u"ptz"_s};
const QStringList pasos{u"lanzar"_s,  u"himno"_s,    u"versiculo"_s, u"quitarLetra"_s, u"patente"_s,
						u"video"_s,   u"volumen"_s,  u"silencio"_s,  u"negro"_s,       u"logo"_s,
						u"grabar"_s,  u"ptz"_s,      u"esperar"_s,   u"esperarCamara"_s,
						u"seguimiento"_s, u"automatizacion"_s, u"alternar"_s,
						u"retornoPrevio"_s, u"retornoIgual"_s, u"retornoNegro"_s};

QString texto(const QUuid &id)
{
	return id.isNull() ? QString() : id.toString(QUuid::WithoutBraces);
}

QUuid uuid(const QJsonObject &o, const QString &clave)
{
	return QUuid::fromString(o[clave].toString());
}

QUuid propio(const QJsonObject &o)
{
	const QUuid id = uuid(o, u"id"_s);
	return id.isNull() ? QUuid::createUuid() : id;
}

} // namespace

const OrdenCulto *Culto::orden(const QUuid &id) const
{
	const auto it = std::ranges::find(ordenes, id, &OrdenCulto::id);
	return it == ordenes.end() ? nullptr : &*it;
}

OrdenCulto *Culto::orden(const QUuid &id)
{
	const auto it = std::ranges::find(ordenes, id, &OrdenCulto::id);
	return it == ordenes.end() ? nullptr : &*it;
}

const Automatizacion *Culto::automatizacion(const QUuid &id) const
{
	const auto it = std::ranges::find(automatizaciones, id, &Automatizacion::id);
	return it == automatizaciones.end() ? nullptr : &*it;
}

int Culto::casillaLibre() const
{
	for (int n = 1; n <= casillas; ++n)
		if (std::ranges::find(automatizaciones, n, &Automatizacion::casilla) == automatizaciones.end())
			return n;
	return 0;
}

QUuid Culto::agregarOrden(const QDate &fecha, const QString &nombre, const QUuid &origen)
{
	OrdenCulto nuevo{QUuid::createUuid(), fecha, nombre, {}};
	if (const OrdenCulto *o = orden(origen))
		for (Punto p : o->puntos) {
			p.id = QUuid::createUuid();
			nuevo.puntos.append(p);
		}
	ordenes.append(nuevo);
	actual = nuevo.id;
	return nuevo.id;
}

QJsonObject Culto::aJson() const
{
	QJsonArray deOrdenes;
	for (const OrdenCulto &o : ordenes) {
		QJsonArray lista;
		for (const Punto &p : o.puntos) {
			QJsonObject q{{u"id"_s, texto(p.id)}, {u"tipo"_s, puntos[int(p.tipo)]}, {u"texto"_s, p.texto}};
			if (p.himno)
				q[u"himno"_s] = p.himno;
			if (!p.entrada.isNull())
				q[u"entrada"_s] = texto(p.entrada);
			if (!p.automatizacion.isNull())
				q[u"automatizacion"_s] = texto(p.automatizacion);
			if (p.destino != DestinoCulto::Habitual)
				q[u"destino"_s] = destinos[int(p.destino)];
			if (!p.nota.isEmpty())
				q[u"nota"_s] = p.nota;
			lista.append(q);
		}
		deOrdenes.append(QJsonObject{{u"id"_s, texto(o.id)},
									 {u"fecha"_s, o.fecha.toString(Qt::ISODate)},
									 {u"nombre"_s, o.nombre},
									 {u"puntos"_s, lista}});
	}
	QJsonArray deAutomatizaciones;
	for (const Automatizacion &a : automatizaciones) {
		QJsonArray lista;
		for (const Paso &p : a.pasos)
			lista.append(QJsonObject{{u"tipo"_s, pasos[int(p.tipo)]},
									 {u"rol"_s, nombresDeRol[int(p.rol)]},
									 {u"entrada"_s, texto(p.entrada)},
									 {u"destino"_s, destinos[int(p.destino)]},
									 {u"corte"_s, p.corte},
									 {u"activar"_s, p.activar},
									 {u"numero"_s, p.numero},
									 {u"texto"_s, p.texto},
									 {u"volumen"_s, p.volumen},
									 {u"ms"_s, p.ms},
									 {u"automatizacion"_s, texto(p.automatizacion)}});
		deAutomatizaciones.append(QJsonObject{
			{u"id"_s, texto(a.id)}, {u"nombre"_s, a.nombre}, {u"casilla"_s, a.casilla}, {u"pasos"_s, lista}});
	}
	QJsonObject o;
	if (!deOrdenes.isEmpty()) {
		o[u"ordenes"_s] = deOrdenes;
		o[u"actual"_s] = texto(actual);
	}
	if (!deAutomatizaciones.isEmpty())
		o[u"automatizaciones"_s] = deAutomatizaciones;
	if (!(roles == Roles()))
		o[u"roles"_s] = QJsonObject{{u"pantalla"_s, texto(roles.pantalla)}};
	return o;
}

Culto Culto::deJson(const QJsonObject &o)
{
	Culto c;
	for (const QJsonValue &v : o[u"ordenes"_s].toArray()) {
		const QJsonObject q = v.toObject();
		OrdenCulto orden{propio(q), QDate::fromString(q[u"fecha"_s].toString(), Qt::ISODate),
						 q[u"nombre"_s].toString(), {}};
		for (const QJsonValue &w : q[u"puntos"_s].toArray()) {
			const QJsonObject r = w.toObject();
			const int tipo = int(puntos.indexOf(r[u"tipo"_s].toString()));
			if (tipo < 0)
				continue;
			orden.puntos.append({propio(r), TipoPunto(tipo), r[u"texto"_s].toString(), r[u"himno"_s].toInt(),
								 uuid(r, u"entrada"_s), uuid(r, u"automatizacion"_s),
								 DestinoCulto(std::max<qsizetype>(0, destinos.indexOf(r[u"destino"_s].toString()))),
								 r[u"nota"_s].toString()});
		}
		c.ordenes.append(orden);
	}
	c.actual = uuid(o, u"actual"_s);
	if (!c.orden(c.actual) && !c.ordenes.isEmpty())
		c.actual = c.ordenes.last().id;
	for (const QJsonValue &v : o[u"automatizaciones"_s].toArray()) {
		const QJsonObject q = v.toObject();
		Automatizacion a{propio(q), q[u"nombre"_s].toString(),
						 std::clamp(q[u"casilla"_s].toInt(), 0, casillas), {}};
		for (const QJsonValue &w : q[u"pasos"_s].toArray()) {
			const QJsonObject r = w.toObject();
			const int tipo = int(pasos.indexOf(r[u"tipo"_s].toString()));
			// Un paso que no se conoce no se adivina.
			if (tipo < 0)
				continue;
			Paso p;
			p.tipo = TipoPaso(tipo);
			p.rol = Rol(std::max<qsizetype>(0, nombresDeRol.indexOf(r[u"rol"_s].toString())));
			p.entrada = uuid(r, u"entrada"_s);
			p.destino = DestinoCulto(std::max<qsizetype>(0, destinos.indexOf(r[u"destino"_s].toString())));
			p.corte = r[u"corte"_s].toBool();
			p.activar = r[u"activar"_s].toBool(true);
			p.numero = r[u"numero"_s].toInt();
			p.texto = r[u"texto"_s].toString();
			p.volumen = std::clamp(r[u"volumen"_s].toInt(100), 0, 100);
			p.ms = std::clamp(r[u"ms"_s].toInt(1000), 0, 600000);
			p.automatizacion = uuid(r, u"automatizacion"_s);
			a.pasos.append(p);
		}
		c.automatizaciones.append(a);
	}
	const QJsonObject r = o[u"roles"_s].toObject();
	c.roles = {uuid(r, u"pantalla"_s)};
	return c;
}

Automatizacion plantillaHimno()
{
	const auto paso = [](TipoPaso tipo, Rol rol = Rol::Ninguno, DestinoCulto destino = DestinoCulto::Habitual) {
		Paso p;
		p.tipo = tipo;
		p.rol = rol;
		p.destino = destino;
		return p;
	};
	Paso musicos = paso(TipoPaso::Ptz);
	musicos.texto = u"Músicos"_s;
	return {QUuid::createUuid(),
			u"Himno"_s,
			0,
			{paso(TipoPaso::Lanzar, Rol::General, DestinoCulto::YouTube), musicos, paso(TipoPaso::EsperarCamara),
			 paso(TipoPaso::Lanzar, Rol::Ptz, DestinoCulto::YouTube), paso(TipoPaso::Himno)}};
}
