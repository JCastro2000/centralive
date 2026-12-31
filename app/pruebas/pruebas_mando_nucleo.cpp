// El control de juego sin SDL ni pantalla: la palanca convertida en velocidades, qué
// control manda, los ajustes, «Enseñar este control» y el zoom con velocidad.

#include "comun.h"

#include "mando.h"
#include "mando_ensenar.h"

#include <cmath>

using namespace Mando;

namespace {

Estado palanca(double x, double y)
{
	Estado e;
	e.lx = x;
	e.ly = y;
	return e;
}

void probarConversion()
{
	Ajustes a;
	Conversor c;
	// Zona muerta radial: ni la deriva ni la diagonal pequeña mueven.
	COMPROBAR(c.convertir(palanca(0.14, 0), a).quieto() && c.convertir(palanca(0.1, -0.1), a).quieto());
	Visca::Movimiento m = c.convertir(palanca(1, 0), a);
	COMPROBAR(m.pan == 1 && m.tilt == 0 && m.velPan == 24 && m.zoom == 0 && m.velZoom == -1);
	c.reiniciar();
	m = c.convertir(palanca(0.575, 0), a); // La mitad del recorrido útil: un cuarto.
	COMPROBAR(m.pan == 1 && m.velPan == 6);
	// Sin temblar entre dos velocidades.
	QList<int> vistas;
	for (const double x : {0.588, 0.592, 0.586, 0.593, 0.587})
		vistas.append(c.convertir(palanca(x, 0), a).velPan);
	COMPROBAR(vistas.count(vistas.first()) == vistas.size());
	// En el borde de la zona muerta tampoco.
	c.reiniciar();
	COMPROBAR(!c.convertir(palanca(0.16, 0), a).quieto());
	COMPROBAR(!c.convertir(palanca(0.14, 0), a).quieto() && c.convertir(palanca(0.11, 0), a).quieto());
	// Diagonales, con arriba hacia Y negativa.
	c.reiniciar();
	m = c.convertir(palanca(0.71, -0.71), a);
	COMPROBAR(m.pan == 1 && m.tilt == 1 && m.velPan > 12 && m.velTilt > 10);
	m = c.convertir(palanca(-1, 0.05), a);
	COMPROBAR(m.pan == -1 && m.tilt == 0);
	a.invertirVertical = true;
	COMPROBAR(c.convertir(palanca(0, -1), a).tilt == -1);
	a.invertirVertical = false;
	// Cruceta despacio; L3 la frena.
	c.reiniciar();
	Estado e;
	e.pulsados = 1u << CrucetaDerecha;
	m = c.convertir(e, a);
	COMPROBAR(m.pan == 1 && m.velPan == 3);
	e = palanca(1, 0);
	e.pulsados = 1u << PalancaIzquierda;
	COMPROBAR(c.convertir(e, a).velPan == 3);
	// Gatillos: proporcional, izquierdo aleja.
	c.reiniciar();
	e = {};
	e.zd = 1;
	m = c.convertir(e, a);
	COMPROBAR(m.zoom == 1 && m.velZoom == 7 && !m.pan);
	e.zd = 0;
	e.zi = 0.5;
	m = c.convertir(e, a);
	COMPROBAR(m.zoom == -1 && m.velZoom >= 2 && m.velZoom <= 4);
	e.zi = 0.05;
	COMPROBAR(c.convertir(e, a).quieto());

	COMPROBAR(Visca::zoom(1) == QByteArray::fromHex("8101040702ff"));
	COMPROBAR(Visca::zoom(1, 7) == QByteArray::fromHex("8101040727ff"));
	COMPROBAR(Visca::zoom(-1, 0) == QByteArray::fromHex("8101040730ff"));
	COMPROBAR(Visca::zoom(0, 5) == QByteArray::fromHex("8101040700ff"));
}

void probarReparto()
{
	Ajustes a;
	Reparto r;
	const Estado quieto, gira = palanca(1, 0);
	const auto dos = [](const Estado &x, const Estado &y) {
		return QList<Lectura>{{1, u"a"_s, x}, {2, u"b"_s, y}};
	};
	// Conectado con la palanca inclinada: nada hasta que pase por el centro.
	COMPROBAR(r.mirar({{1, u"a"_s, gira}}, a, 0).activo == 0 && r.mirar({{1, u"a"_s, gira}}, a, 900).activo == 0);
	r.mirar({{1, u"a"_s, quieto}}, a, 1000);
	r.mirar({{1, u"a"_s, quieto}}, a, 1100);
	COMPROBAR(r.listo(1) && r.mirar({{1, u"a"_s, gira}}, a, 1120).activo == 1);
	// Llega el segundo, repitiendo al primero: no le quita el mando.
	for (qint64 t = 1200; t < 1800; t += 50)
		r.mirar(dos(quieto, quieto), a, t);
	COMPROBAR(r.mirar(dos(gira, gira), a, 1900).activo == 1);
	// Solo el segundo, con el primero en reposo: ahora manda el segundo.
	r.mirar(dos(quieto, quieto), a, 2000);
	r.mirar(dos(quieto, quieto), a, 2300);
	COMPROBAR(r.mirar(dos(quieto, gira), a, 2320).activo == 2);
	// Elegido: solo ese.
	a.elegido = u"a"_s;
	r.mirar(dos(quieto, quieto), a, 2400);
	r.mirar(dos(quieto, quieto), a, 2700);
	COMPROBAR(r.mirar(dos(quieto, gira), a, 2720).activo != 2);
	COMPROBAR(r.mirar(dos(gira, quieto), a, 2740).activo == 1);
	// Un toque que entró y salió entre dos lecturas cuenta una vez.
	QList<Lectura> toque{{1, u"a"_s, quieto, 1u << Sur}};
	COMPROBAR(r.mirar(toque, a, 2800).nuevos == 1u << Sur);
}

void probarAjustes()
{
	Ajustes a;
	COMPROBAR(a.accion(HombroDerecho) == u"ptz:alternar"_s && a.accion(HombroIzquierdo) == u"lanzar"_s);
	COMPROBAR(a.accion(PalancaIzquierda) == accionLento);
	// De fábrica, solo esos dos tocan lo que está al aire.
	for (auto it = a.acciones.constBegin(); it != a.acciones.constEnd(); ++it)
		COMPROBAR(it.value().startsWith(u"ptz:"_s) || it.value().startsWith(u"mando:"_s) ||
				  it.key() == HombroIzquierdo);
	COMPROBAR(Ajustes::deJson(a.aJson()) == a && a.aJson()[u"botones"_s].toObject().isEmpty());
	a.asignar(Norte, u"negro"_s);
	a.quitar(u"ptz:1"_s);
	a.zonaMuerta = 20;
	a.elegido = u"x"_s;
	a.ensenados.insert(u"g"_s, u"g,n,"_s);
	COMPROBAR(Ajustes::deJson(a.aJson()) == a && a.accion(Sur).isEmpty() && a.accion(Norte) == u"negro"_s);
}

void probarEnsenanza()
{
	Ensenanza n;
	// Ejes 0 a 3 de las palancas, 4 y 5 gatillos que reposan en un extremo.
	Crudo reposo{{0, 0, 0, 0, -32768, -32768}, QList<bool>(8, false), {0}};
	n.empezar(reposo);
	qint64 t = 0;
	const auto hacer = [&](const Crudo &c) {
		n.mirar(c, t += 300);
		n.mirar(c, t += 300);
		n.mirar(reposo, t += 300);
	};
	const auto eje = [&](int i, int v) {
		Crudo c = reposo;
		c.ejes[i] = v;
		return c;
	};
	hacer(eje(0, 30000));
	hacer(eje(0, 30000)); // Repetir el mismo eje no vale para otra cosa.
	COMPROBAR(n.paso() == 1);
	hacer(eje(1, -30000)); // Al revés: se anota invertido.
	n.saltar();
	n.saltar();
	n.mirar(reposo, t += 300);
	hacer(eje(4, 32767));
	hacer(eje(5, 32767));
	Crudo a = reposo;
	a.botones[2] = true;
	hacer(a);
	Crudo arriba = reposo;
	arriba.sombreros[0] = 1;
	while (n.paso() < 16)
		n.saltar();
	n.mirar(reposo, t += 300);
	hacer(arriba);
	const QString s = n.asignacion(u"abc"_s, u"Raro, de pruebas"_s);
	COMPROBAR(s == u"abc,Raro  de pruebas,leftx:a0,lefty:a1~,lefttrigger:a4,righttrigger:a5,a:b2,dpup:h0.1,"
				   "platform:Windows,"_s);
	n.atras();
	COMPROBAR(n.paso() == 16);
}

} // namespace

int main()
{
	probarConversion();
	probarReparto();
	probarAjustes();
	probarEnsenanza();
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
