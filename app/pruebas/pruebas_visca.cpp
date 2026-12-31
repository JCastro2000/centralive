// Los mensajes VISCA y cuándo se manda cada orden. Sin red.

#include "comun.h"
#include "visca.h"

namespace {

QByteArray h(const char *hex)
{
	return QByteArray::fromHex(hex);
}

void probarMensajes()
{
	using namespace Visca;
	COMPROBAR(mover(-1, 1, 12, 10) == h("810106010c0a0101ff"));
	COMPROBAR(mover(1, -1, 24, 20) == h("8101060118140202ff"));
	COMPROBAR(mover(0, 1, 99, 0) == h("8101060118010301ff"));
	COMPROBAR(detener() == h("8101060103030303ff"));
	COMPROBAR(zoom(1) == h("8101040702ff") && zoom(-1) == h("8101040703ff") && zoom(0) == h("8101040700ff"));
	COMPROBAR(leerZoom() == h("81090447ff") && leerPosicion() == h("81090612ff"));
	COMPROBAR(fijarZoom(0x1a2b) == h("81010447010a020bff"));
	COMPROBAR(guardarMemoria(0) == h("8101043f0100ff") && recordarMemoria(15) == h("8101043f020fff"));
	COMPROBAR(recordarMemoria(99) == h("8101043f020fff"));

	const auto ack = leer(h("9041ff")), fin = leer(h("9052ff")), error = leer(h("906041ff")),
			   sintaxis = leer(h("906002ff"));
	COMPROBAR(ack && ack->tipo == Tipo::Confirmacion && ack->socket == 1);
	COMPROBAR(fin && fin->tipo == Tipo::Fin && fin->socket == 2);
	COMPROBAR(error && error->tipo == Tipo::Error && error->error == 0x41);
	COMPROBAR(sintaxis && sintaxis->tipo == Tipo::Error && sintaxis->error == 2 && sintaxis->socket == 0);
	for (const char *mala : {"", "90ff", "8141ff", "9141ff", "9041", "9072ff", "90414141ff"})
		COMPROBAR(!leer(h(mala)));
	const auto z = leer(h("905001020304ff"));
	COMPROBAR(z && z->tipo == Tipo::Datos && zoomDe(*z) == 0x1234 && !posicionDe(*z));
	const auto p = leer(h("90500f0f07000001000fff"));
	COMPROBAR(p && posicionDe(*p) == QPoint(-144, 271) && !zoomDe(*p));
	const auto cinco = leer(h("90500f0f0f0f0f00000100ff"));
	COMPROBAR(cinco && posicionDe(*cinco) == QPoint(-1, 16));
	COMPROBAR(!posicionDe(*leer(h("9050ff0000000000ff00ff"))));

	const QByteArray paquete = conCabecera(tipoOrden, 0x01020304, detener());
	COMPROBAR(paquete == h("0100000901020304") + detener());
	const auto leido = sinCabecera(paquete);
	COMPROBAR(leido && leido->tipo == tipoOrden && leido->secuencia == 0x01020304 && leido->datos == detener());
	COMPROBAR(!sinCabecera(paquete.left(7)) && !sinCabecera(paquete.left(12)));

	QByteArray flujo = h("9041ff9051ff90");
	COMPROBAR(cortar(flujo) == QList<QByteArray>{h("9041ff"), h("9051ff")} && flujo == h("90"));
	flujo = QByteArray(100, 'x');
	COMPROBAR(cortar(flujo).isEmpty() && flujo.isEmpty());
}

// Todo lo que sale en un intervalo, preguntando cada milisegundo, con sus tiempos.
QList<std::pair<qint64, QByteArray>> durante(Visca::Ordenes &o, qint64 desde, qint64 hasta, bool renovando = false)
{
	QList<std::pair<qint64, QByteArray>> salida;
	for (qint64 t = desde; t < hasta; ++t) {
		if (renovando && t % 100 == 0)
			o.renovar(t);
		if (const auto m = o.siguiente(t))
			salida.append({t, *m});
	}
	return salida;
}

void probarOrdenes()
{
	using namespace Visca;
	const QByteArray izquierda = mover(-1, 0, 12, 10), derecha = mover(1, 0, 12, 10);
	Ordenes o;
	COMPROBAR(!o.siguiente(0) && !o.moviendo());

	// Al cambiar se envía; después, cada 300 ms.
	o.mover({-1}, 1000);
	auto s = durante(o, 1000, 1900, true);
	COMPROBAR(s.size() == 3 && s[0] == std::pair(qint64(1000), izquierda) && s[1].first == 1300 &&
			  s[2] == std::pair(qint64(1600), izquierda));
	// Un cambio enseguida respeta los 50 ms.
	o.mover({1}, 1900);
	s = durante(o, 1900, 1901);
	COMPROBAR(s.size() == 1 && s[0].second == derecha);
	o.mover({-1}, 1910);
	s = durante(o, 1910, 2000);
	COMPROBAR(s.size() == 1 && s[0] == std::pair(qint64(1950), izquierda));

	// Soltar: la parada sale ya, sin esperar, y se repite.
	o.mover({}, 1960);
	s = durante(o, 1960, 3000);
	COMPROBAR(s.size() == Ordenes::paradas && s[0] == std::pair(qint64(1960), detener()));
	for (int i = 1; i < s.size(); ++i)
		COMPROBAR(s[i].second == detener() && s[i].first - s[i - 1].first >= Ordenes::separacionMs);
	COMPROBAR(!o.moviendo() && !o.parando());
	// Soltar sin moverse no manda nada.
	o.mover({}, 3000);
	COMPROBAR(durante(o, 3000, 3500).isEmpty());

	// Sin renovar, a los 500 ms se para sola.
	o.mover({0, 1}, 5000);
	s = durante(o, 5000, 7000);
	qint64 parada = -1;
	for (const auto &[t, m] : s)
		if (parada < 0 && m == detener())
			parada = t;
	COMPROBAR(parada > 5000 + Ordenes::topeMs - 5 && parada <= 5000 + Ordenes::topeMs + 2);
	COMPROBAR(s.last().second == detener() && !o.moviendo());
	COMPROBAR(!o.renovar(7000));
	// Renovar tarde tampoco la resucita.
	o.mover({1}, 8000);
	o.siguiente(8000);
	COMPROBAR(!o.renovar(8000 + Ordenes::topeMs + 1));

	// Giro y zoom por separado.
	Ordenes z;
	z.mover({1, 0, 1}, 0);
	s = durante(z, 0, 100, true);
	COMPROBAR(s.size() == 2 && s[0].second == derecha && s[1] == std::pair(qint64(50), zoom(1)));
	z.mover({0, 0, 1}, 100);
	s = durante(z, 100, 600, true);
	COMPROBAR(s.first().second == detener() && std::ranges::count(s, zoom(0), &std::pair<qint64, QByteArray>::second) == 0);
	z.mover({}, 600);
	s = durante(z, 600, 1200);
	COMPROBAR(s.size() == Ordenes::paradas && s[0].second == zoom(0));

	// Detener, aunque no se moviera: las dos cosas.
	z.detener();
	s = durante(z, 2000, 3000);
	COMPROBAR(s.size() == 2 * Ordenes::paradas && s[0].second == detener() && s[1].second == zoom(0) &&
			  s[0].first == 2000 && s[1].first <= 2001);
}

} // namespace

void probarVisca()
{
	probarMensajes();
	probarOrdenes();
}
