// El seguimiento sin motor ni ventana: un simulador de persona y cámara para el control,
// y el enlace y la vigilancia con un ayudante de verdad en otro proceso (sin detector).

#include "comun.h"
#include "guion.h"
#include "rastreador.h"
#include "seguidor.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QProcess>
#include <QThread>

#include <cmath>
#include <deque>
#include <vector>

#define NOMINMAX
#include <windows.h>

using namespace Seguimiento;

namespace {

// ---- El simulador -------------------------------------------------------------
// Ángulos en grados. La imagen que se analiza llega con 200 ms de retraso y la cámara
// obedece 100 ms después de la orden.

struct Actor {
	double pan = 0, tilt = 8; // Dónde está su cabeza.
	double ancho = 12;        // Grados.
	int color = 0;
	bool visible = true;
};

struct Mundo {
	std::vector<Actor> actores{Actor()};
	double pan = 0, tilt = 0, zoom = 0;
	Ajustes ajustes;
	Conductor conductor;
	Objetivo objetivo;
	Camara camara;
	qint64 t = 0;
	int paso = 50;
	std::deque<std::pair<qint64, Mando>> enCamino;
	std::deque<std::pair<qint64, QList<Persona>>> imagenes;
	QList<Persona> vistas;
	Mando orden, efectiva;
	qint64 imagenEn = -1000;
	std::vector<int> pans; // Lo que se fue pidiendo.
	int retrasoImagen = 200, retrasoOrden = 100;
	int voltear = 0;

	Mundo() { ajustes.zoomAutomatico = false; }
	double campo() const { return 60 * (1 - 0.85 * zoom); }
	Persona proyectar(const Actor &a, int id) const
	{
		const double w = a.ancho / campo(), h = w * 3.2;
		const double x = 0.5 + (a.pan - pan) / campo();
		const double cabeza = 0.5 - (a.tilt - tilt) / (campo() * 9 / 16);
		const double arriba = cabeza - std::min(0.13 * h, 0.35 * w * 16 / 9);
		return {id, QRectF(x - w / 2, arriba, w, h).intersected(QRectF(0, 0, 1, 1)), 0.9f, ropa(a.color)};
	}
	void avanzar(int ms)
	{
		for (const qint64 fin = t + ms; t < fin; t += paso) {
			while (!enCamino.empty() && enCamino.front().first <= t) {
				efectiva = enCamino.front().second;
				enCamino.pop_front();
			}
			const double s = paso / 1000.0;
			pan += efectiva.pan * 4.0 * s * (1 - 0.6 * zoom);
			tilt += efectiva.tilt * 3.0 * s * (1 - 0.6 * zoom);
			zoom = std::clamp(zoom + efectiva.zoom * 0.25 * s, 0.0, 1.0);
			if (t - imagenEn >= 80) {
				imagenEn = t;
				QList<Persona> ahora;
				for (size_t i = 0; i < actores.size(); ++i)
					if (actores[i].visible) {
						const Persona p = proyectar(actores[i], int(i) + 1);
						if (p.caja.width() > 0.01 && p.caja.height() > 0.05)
							ahora.append(p);
					}
				imagenes.emplace_back(t + retrasoImagen, ahora);
			}
			while (!imagenes.empty() && imagenes.front().first <= t) {
				vistas = imagenes.front().second;
				imagenes.pop_front();
			}
			const auto elegida = objetivo.actualizar(vistas, t);
			camara.zoom = zoom;
			orden = conductor.avanzar(elegida, ajustes, camara, t);
			enCamino.emplace_back(t + retrasoOrden, orden);
			pans.push_back(orden.pan);
		}
	}
	void elegir(int actor = 0)
	{
		avanzar(500);
		const Persona p = proyectar(actores[size_t(actor)], 0);
		COMPROBAR(objetivo.elegir({p.caja.center().x(), p.caja.top() + 0.05}, vistas, t));
	}
	double x(int actor = 0) const { return 0.5 + (actores[size_t(actor)].pan - pan) / campo(); }
	// Cuántas veces cambió de sentido el giro desde «desde».
	int vaivenes(size_t desde = 0) const
	{
		int n = 0, antes = 0;
		for (size_t i = desde; i < pans.size(); ++i)
			if (pans[i]) {
				const int sentido = pans[i] > 0 ? 1 : -1;
				n += antes && sentido != antes;
				antes = sentido;
			}
		return n;
	}
};

void probarEncuadre()
{
	// Camina de un lado a otro: se la mantiene encuadrada y al parar la cámara para.
	Mundo m;
	m.elegir();
	double peor = 0;
	for (int i = 0; i < 100; ++i) {
		m.actores[0].pan += 0.6; // 6 grados por segundo.
		m.avanzar(100);
		if (i > 20)
			peor = std::max(peor, std::abs(m.x() - 0.5));
	}
	COMPROBAR(peor < 0.32);
	const size_t alParar = m.pans.size();
	m.avanzar(5000);
	COMPROBAR(std::abs(m.x() - 0.5) <= m.ajustes.mediaZona() + 0.01);
	COMPROBAR(m.orden.quieta());
	COMPROBAR(m.vaivenes(alParar) == 0);

	// Quieta a un lado, con poco y con mucho acercamiento: llega sin pasarse ni oscilar.
	for (const double zoom : {0.0, 0.5, 0.85}) {
		for (const double movimiento : {0.0, 1.0}) {
			Mundo n;
			n.zoom = zoom;
			n.ajustes.movimiento = movimiento;
			n.actores[0].ancho = 12 * n.campo() / 60;
			n.actores[0].tilt = 0;
			n.actores[0].pan = 0.4 * n.campo();
			n.elegir();
			n.avanzar(12000);
			COMPROBAR(std::abs(n.x() - 0.5) <= n.ajustes.mediaZona() + 0.01);
			COMPROBAR(n.orden.quieta());
			COMPROBAR(n.vaivenes() == 0);
			if (n.vaivenes()) {
				std::printf("zoom %.2f mov %.0f:", zoom, movimiento);
				for (size_t i = 0; i < 100; i += 2)
					std::printf(" %d", n.pans[i]);
				std::printf("\n");
			}
		}
	}

	// Dentro de la zona quieta no se mueve.
	Mundo q;
	q.actores[0].tilt = 4.5;
	q.elegir();
	for (int i = 0; i < 40; ++i) {
		q.actores[0].pan = i % 2 ? 4 : -4;
		q.avanzar(200);
	}
	COMPROBAR(q.pan == 0);
}

// Un minuto de culto con distintos retrasos entre lo que pasa y lo que la cámara hace:
// la persona cambia de sitio y vuelve a quedar encuadrada, sin vaivenes.
void probarRetrasos()
{
	for (const int retraso : {100, 250, 400}) {
		for (const double movimiento : {0.7, 1.0}) {
			Mundo m;
			m.ajustes.movimiento = movimiento;
			m.retrasoImagen = retraso * 2 / 3;
			m.retrasoOrden = retraso - m.retrasoImagen;
			m.elegir();
			// Seis recorridos de 10 s: camina (a 7 grados por segundo) y se queda.
			const double sitios[] = {20, -15, -12, 25, 0, 14};
			for (const double sitio : sitios) {
				const size_t desde = m.pans.size();
				for (int i = 0; i < 100; ++i) {
					m.actores[0].pan += std::clamp(sitio - m.actores[0].pan, -0.7, 0.7);
					m.avanzar(100);
				}
				const bool bien = std::abs(m.x() - 0.5) <= m.ajustes.mediaZona() + 0.02 && m.orden.quieta() &&
								  m.vaivenes(desde) == 0;
				if (!bien)
					std::printf("retraso %d, movimiento %.1f, a %.0f: x %.3f, vaivenes %d\n", retraso, movimiento,
								sitio, m.x(), m.vaivenes(desde));
				COMPROBAR(bien);
			}
			COMPROBAR(m.t >= 60000);
		}
	}
}

// El fallo 5: la respuesta no depende de cuántas veces por segundo se calcule.
void probarTiempo()
{
	double giro[2];
	int i = 0;
	for (const int paso : {25, 100}) {
		Mundo m;
		m.actores[0].pan = 25;
		m.elegir();
		m.paso = paso;
		m.avanzar(1000);
		giro[i++] = m.pan;
	}
	COMPROBAR(giro[0] > 3);
	COMPROBAR(std::abs(giro[0] - giro[1]) < 0.2 * giro[0]);
}

Persona persona(double x, double y = 0.25, int color = 0, int id = 1)
{
	return {id, QRectF(x - 0.1, y, 0.2, 0.6), 0.9f, ropa(color)};
}

// El fallo 6: «Movimiento» también cambia cuánto se suaviza la posición. Un salto de un
// instante mueve la cámara en «rápido» y no en «suave».
void probarSuavizado()
{
	for (const double movimiento : {0.0, 1.0}) {
		Ajustes a;
		a.zoomAutomatico = false;
		a.movimiento = movimiento;
		Conductor d;
		qint64 t = 0;
		for (; t < 1000; t += 50)
			d.avanzar(persona(0.5), a, Camara(), t);
		int mayor = 0;
		for (; t < 1100; t += 50)
			mayor = std::max(mayor, d.avanzar(persona(0.72), a, Camara(), t).pan);
		COMPROBAR(movimiento == 0 ? mayor > 0 : mayor == 0);
	}
}

// El fallo 3: ni se detiene en seco por un cuadro ni al perderla.
void probarPerdida()
{
	Ajustes a;
	a.zoomAutomatico = false;
	Camara c;
	Conductor d;
	qint64 t = 0;
	Mando o;
	for (; t < 2000; t += 50)
		o = d.avanzar(persona(0.9), a, c, t);
	const int rapido = o.pan;
	COMPROBAR(rapido >= 6);
	// Arranque progresivo.
	Conductor e;
	e.avanzar(persona(0.9), a, c, 0);
	COMPROBAR(e.avanzar(persona(0.9), a, c, 50).pan < rapido / 2);

	COMPROBAR(d.avanzar(std::nullopt, a, c, t).pan == rapido);
	COMPROBAR(d.avanzar(persona(0.9), a, c, t += 50).pan == rapido);

	int antes = rapido, mayorSalto = 0;
	const qint64 desde = t;
	for (t += 50; t < desde + 3000; t += 50) {
		o = d.avanzar(std::nullopt, a, c, t);
		mayorSalto = std::max(mayorSalto, antes - o.pan);
		antes = o.pan;
		if (t - desde < Conductor::margenMs)
			COMPROBAR(o.pan == rapido);
	}
	COMPROBAR(o.quieta());
	COMPROBAR(mayorSalto < rapido / 2);
	COMPROBAR(d.perdida());
	COMPROBAR(o.volverA == -1);

	// Con «volver a una posición», se pide una sola vez.
	a.alPerder = AlPerder::Volver;
	a.posicionAlPerder = 3;
	Conductor f;
	int pedidas = 0;
	for (t = 0; t < 1000; t += 50)
		f.avanzar(persona(0.5), a, c, t);
	for (; t < 8000; t += 50)
		pedidas += f.avanzar(std::nullopt, a, c, t).volverA == 3;
	COMPROBAR(pedidas == 1);
}

// El fallo 2: a quien baja de la zona quieta se le sigue, aunque pase del límite de
// captación; ese límite solo vale para elegir sola.
void probarBajar()
{
	Mundo m;
	m.ajustes.limiteCaptacion = 0.6;
	m.elegir();
	m.actores[0].tilt = -5;
	m.avanzar(1500);
	m.actores[0].tilt = -9;
	m.avanzar(5000);
	COMPROBAR(m.tilt < -5);
	COMPROBAR(m.objetivo.id() != 0);

	Objetivo o;
	COMPROBAR(!o.elegirSola({persona(0.5, 0.7)}, 0.6, 0));
	COMPROBAR(o.elegirSola({persona(0.5, 0.7), persona(0.8, 0.2, 1, 2)}, 0.6, 0));
	COMPROBAR(o.id() == 2);
}

// El fallo 4: no se pasa a otra persona.
void probarOtraPersona()
{
	Mundo m;
	m.actores[0].pan = -12;
	m.actores.push_back({12, 8, 12, 4, true});
	m.elegir(0);
	// Se cruzan.
	for (int i = 0; i < 60; ++i) {
		m.actores[0].pan += 0.4;
		m.actores[1].pan -= 0.4;
		m.avanzar(100);
	}
	m.avanzar(3000);
	COMPROBAR(std::abs(m.x(0) - 0.5) < 0.2);
	// La elegida desaparece con la otra al lado: la cámara se queda quieta.
	m.actores[1].pan = m.actores[0].pan + 10;
	m.avanzar(500);
	m.actores[0].visible = false;
	m.avanzar(3000);
	const double quieta = m.pan;
	for (int i = 0; i < 40; ++i) {
		m.actores[1].pan += 0.3;
		m.avanzar(100);
	}
	COMPROBAR(m.pan == quieta);
	COMPROBAR(m.conductor.perdida());
	// Vuelve, lejos de donde estaba: se la reconoce por la ropa.
	m.actores[0].pan = m.pan - 20;
	m.actores[0].visible = true;
	m.avanzar(6000);
	COMPROBAR(std::abs(m.x(0) - 0.5) < 0.2);

	// Si los números se intercambian, manda la ropa.
	Objetivo o;
	o.elegirSola({persona(0.4, 0.2, 0, 1)}, 1, 0);
	const auto v = o.actualizar({persona(0.45, 0.2, 4, 1), persona(0.38, 0.2, 0, 2)}, 80);
	COMPROBAR(v && v->id == 2);
	// Dos vestidos igual y sin número: no se adivina.
	Objetivo p;
	p.elegirSola({persona(0.5, 0.2, 0, 1)}, 1, 0);
	COMPROBAR(!p.actualizar({persona(0.45, 0.2, 0, 7), persona(0.55, 0.2, 0, 8)}, 80));
	// Cambiar de sitio con otra ropa no es ella.
	COMPROBAR(!p.actualizar({persona(0.5, 0.2, 3, 9)}, 160));

	// El rastreador conserva los números al cruzarse.
	Rastreador r;
	int a = 0, b = 0;
	for (int i = 0; i <= 20; ++i) {
		const auto lista = r.actualizar({persona(0.2 + i * 0.03, 0.2, 0, 0), persona(0.8 - i * 0.03, 0.2, 4, 0)}, i * 80);
		if (!i) {
			a = lista[0].id;
			b = lista[1].id;
		}
		COMPROBAR(lista[0].id == a && lista[1].id == b && a != b);
	}
	const auto lisa = [](uchar b, uchar g, uchar r) {
		QByteArray imagen(64 * 64 * 4, '\0');
		for (int i = 0; i < imagen.size(); i += 4) {
			imagen[i] = char(b);
			imagen[i + 1] = char(g);
			imagen[i + 2] = char(r);
		}
		return firmaDe(reinterpret_cast<const uchar *>(imagen.constData()), 64, 64, 64 * 4, {0, 0, 1, 1});
	};
	const Firma roja = lisa(30, 30, 200), azul = lisa(200, 30, 30);
	COMPROBAR(parecido(roja, roja) > 0.99);
	COMPROBAR(parecido(roja, azul) < 0.1);
}

void probarZoomYLimites()
{
	Ajustes a;
	Camara c;
	Conductor d;
	Persona lejos{1, QRectF(0.45, 0.30, 0.1, 0.4), 0.9f, ropa(0)};
	Mando o;
	qint64 t = 0;
	for (; t < 900; t += 50)
		o = d.avanzar(lejos, a, c, t);
	COMPROBAR(o.zoom == 0); // Espera un segundo antes de tocar el zoom.
	for (; t < 2000; t += 50)
		o = d.avanzar(lejos, a, c, t);
	COMPROBAR(o.zoom == 1);
	o = d.avanzar(Persona{1, QRectF(0.34, 0.27, 0.32, 0.73), 0.9f, ropa(0)}, a, c, t);
	COMPROBAR(o.zoom == 0);
	a.zoomAutomatico = false;
	Conductor e;
	for (t = 0; t < 3000; t += 50)
		o = e.avanzar(lejos, a, c, t);
	COMPROBAR(o.zoom == 0);

	a.limiteDerecho = 100;
	a.signoPan = 1;
	c.posicion = QPoint(100, 0);
	Conductor f;
	for (t = 0; t < 1000; t += 50)
		o = f.avanzar(persona(0.9), a, c, t);
	COMPROBAR(o.pan == 0);
	c.posicion = QPoint(50, 0);
	for (; t < 2000; t += 50)
		o = f.avanzar(persona(0.9), a, c, t);
	COMPROBAR(o.pan > 0);

	// Una cámara que cuenta al revés: el límite de la derecha es un número menor.
	a.signoPan = -1;
	a.limiteDerecho = -100;
	c.posicion = QPoint(-100, 0);
	Conductor g;
	for (t = 0; t < 1000; t += 50)
		o = g.avanzar(persona(0.9), a, c, t);
	COMPROBAR(o.pan == 0);
	c.posicion = QPoint(-50, 0);
	for (; t < 2000; t += 50)
		o = g.avanzar(persona(0.9), a, c, t);
	COMPROBAR(o.pan > 0);

	a.perfil = Perfil::Cuerpo;
	a.alPerder = AlPerder::Volver;
	a.posicionAlPerder = 2;
	a.altura = 0.1;
	a.limiteArriba = -5;
	COMPROBAR(Ajustes::deJson(a.aJson()) == a);
	COMPROBAR(Ajustes::deJson({}) == Ajustes());
}

// ---- Con el ayudante en otro proceso ------------------------------------------

struct Montaje {
	Ayudante::Tiempos tiempos{5000, 600, 100, 800, 60000};
	std::unique_ptr<Seguidor> seguidor;
	std::vector<Mando> ordenes;
	Camara camara;
	QElapsedTimer reloj;
	Guion guion;
	QByteArray imagen = QByteArray(416 * 234 * 4, '\0');
	bool conVideo = true, congelada = false;
	uchar contador = 0;

	explicit Montaje(const QStringList &argumentos = {})
	{
		seguidor = std::make_unique<Seguidor>(falso(), argumentos, tiempos);
		seguidor->alOrdenar = [this](const Mando &o) { ordenes.push_back(o); };
		seguidor->camara = [this] { return camara; };
		Ajustes a;
		a.zoomAutomatico = false;
		seguidor->ponerAjustes(a);
		guion.personas = {persona(0.85, 0.2, 2)};
		guion.personas[0].id = 2;
		reloj.start();
	}
	static QString falso() { return QCoreApplication::applicationDirPath() + u"/seguimiento_falso.exe"_s; }
	void vuelta()
	{
		const qint64 t = reloj.elapsed();
		if (conVideo && seguidor->quiereCuadro(t)) {
			escribirGuion(reinterpret_cast<uchar *>(imagen.data()), guion);
			if (!congelada)
				imagen[3 * 416 * 4] = char(++contador);
			seguidor->cuadro(reinterpret_cast<const uchar *>(imagen.constData()), 416, 234, 416 * 4, t);
		}
		seguidor->atender(t);
		QThread::msleep(10);
	}
	// Verdadero si se cumple antes de «ms».
	bool hasta(const std::function<bool()> &que, int ms = 4000)
	{
		QElapsedTimer espera;
		espera.start();
		while (espera.elapsed() < ms) {
			vuelta();
			if (que())
				return true;
		}
		return false;
	}
	void durante(int ms)
	{
		hasta([] { return false; }, ms);
	}
	bool siguiendo() const { return !ordenes.empty() && ordenes.back().pan > 0; }
	bool parada() const { return !ordenes.empty() && ordenes.back().quieta(); }
};

void probarSeguidor()
{
	Montaje m;
	m.seguidor->mirar(true);
	COMPROBAR(m.hasta([&] { return !m.seguidor->vista().personas.isEmpty(); }));
	// Mirando sin seguir no se manda nada a la cámara.
	m.durante(200);
	COMPROBAR(m.ordenes.empty());
	COMPROBAR(m.seguidor->situacion() == Situacion::Pausado);
	COMPROBAR(!m.seguidor->elegir({0.1, 0.1}));
	COMPROBAR(m.seguidor->elegir({0.85, 0.5}));
	COMPROBAR(m.seguidor->siguiendo());
	COMPROBAR(m.hasta([&] { return m.siguiendo(); }));
	COMPROBAR(m.seguidor->situacion() == Situacion::Siguiendo);
	COMPROBAR(m.seguidor->vista().elegida != 0);

	// Pausar: una parada y nada más, para no pisar el movimiento a mano.
	m.seguidor->pausar();
	COMPROBAR(m.parada());
	const size_t tras = m.ordenes.size();
	m.durante(300);
	COMPROBAR(m.ordenes.size() == tras);

	// Se pierde el video.
	m.seguidor->seguir(true);
	COMPROBAR(m.hasta([&] { return m.siguiendo(); }));
	m.conVideo = false;
	COMPROBAR(m.hasta([&] { return m.parada(); }, 1500));
	COMPROBAR(m.seguidor->situacion() == Situacion::SinVideo || m.seguidor->situacion() == Situacion::SinAnalisis);
	m.conVideo = true;
	COMPROBAR(m.hasta([&] { return m.siguiendo(); }));
	// La imagen se congela.
	m.congelada = true;
	COMPROBAR(m.hasta([&] { return m.parada(); }, 2000));
	COMPROBAR(m.seguidor->situacion() == Situacion::SinVideo);
	m.congelada = false;
	COMPROBAR(m.hasta([&] { return m.siguiendo(); }));

	// La cámara no responde.
	m.camara.responde = false;
	m.durante(50);
	COMPROBAR(m.parada());
	COMPROBAR(m.seguidor->situacion() == Situacion::SinCamara);
	m.camara.responde = true;
	COMPROBAR(m.hasta([&] { return m.siguiendo(); }));

	// El ayudante se cierra: parada, reinicio y se vuelve a la misma persona.
	const int antes = m.seguidor->ayudante().generacion();
	m.guion.orden = Guion::Morir;
	COMPROBAR(m.hasta([&] { return m.parada(); }, 1500));
	m.guion.orden = Guion::Ver;
	COMPROBAR(m.hasta([&] { return m.seguidor->ayudante().generacion() > antes && m.siguiendo(); }));
	// Una caída en marcha no quita la tarjeta.
	COMPROBAR(!m.seguidor->ayudante().procesadorPorFallo() && m.seguidor->ayudante().usaTarjeta());

	// El ayudante se cuelga.
	const qint64 colgado = m.seguidor->ayudante().proceso();
	m.guion.orden = Guion::Colgarse;
	COMPROBAR(m.hasta([&] { return m.parada(); }, 1500));
	COMPROBAR(m.hasta([&] { return m.seguidor->ayudante().estado() == Ayudante::Estado::Reiniciando; }, 2000));
	m.guion.orden = Guion::Ver;
	COMPROBAR(m.hasta([&] { return m.siguiendo(); }));
	COMPROBAR(m.seguidor->ayudante().proceso() != colgado);
	// Dos en un minuto, sí.
	COMPROBAR(m.seguidor->ayudante().procesadorPorFallo() && !m.seguidor->ayudante().usaTarjeta());

	// Cerrar el programa en pleno movimiento para la cámara (el fallo 1).
	m.seguidor.reset();
	COMPROBAR(m.parada());
}

void probarReintentos()
{
	// Si se cae al arrancar, se reintenta esperando cada vez más.
	Montaje m({u"--morir"_s});
	m.seguidor->seguir(true);
	std::vector<qint64> arranques;
	int generacion = 0;
	m.hasta([&] {
		if (m.seguidor->ayudante().generacion() != generacion) {
			generacion = m.seguidor->ayudante().generacion();
			arranques.push_back(m.reloj.elapsed());
		}
		return arranques.size() >= 4;
	}, 5000);
	COMPROBAR(arranques.size() == 4);
	if (arranques.size() == 4)
		COMPROBAR(arranques[3] - arranques[2] > arranques[1] - arranques[0] + 150);
	COMPROBAR(m.ordenes.empty());

	Montaje n({u"--sin-modelo"_s});
	n.seguidor->seguir(true);
	COMPROBAR(n.hasta([&] { return n.seguidor->situacion() == Situacion::NoInstalado; }));

	Seguidor nada(u"C:/no/existe/seguimiento.exe"_s);
	nada.seguir(true);
	nada.atender(0);
	COMPROBAR(nada.situacion() == Situacion::NoInstalado);
}

// Si con la tarjeta se muere antes de estar listo, sigue con el procesador.
void probarSinTarjeta()
{
	Montaje m({u"--morir-con-tarjeta"_s});
	m.seguidor->seguir(true);
	COMPROBAR(m.hasta([&] { return m.seguidor->ayudante().estado() == Ayudante::Estado::Listo; }));
	COMPROBAR(m.seguidor->ayudante().generacion() == 2);
	COMPROBAR(m.seguidor->ayudante().procesadorPorFallo() && !m.seguidor->ayudante().usaTarjeta());
	// Vale hasta cerrar el programa, también tras pararlo o cambiar los argumentos.
	m.seguidor->ayudante().parar();
	m.seguidor->ayudante().ponerArgumentos({u"--morir-con-tarjeta"_s});
	m.seguidor->ayudante().arrancar(m.reloj.elapsed());
	COMPROBAR(m.hasta([&] { return m.seguidor->ayudante().estado() == Ayudante::Estado::Listo; }));
	COMPROBAR(m.seguidor->ayudante().generacion() == 3);
}

// El ayudante no sobrevive al programa: se mata de golpe a un «programa» y el suyo se va.
int hacerDePadre()
{
	Seguidor s(Montaje::falso());
	s.seguir(true);
	std::printf("%lld\n", static_cast<long long>(s.ayudante().proceso()));
	std::fflush(stdout);
	Sleep(20000);
	return 0;
}

void probarMuerteDelPrograma()
{
	QProcess padre;
	padre.start(QCoreApplication::applicationFilePath(), {u"--padre"_s});
	COMPROBAR(padre.waitForReadyRead(5000));
	const DWORD hijo = padre.readAllStandardOutput().trimmed().toUInt();
	const HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, hijo);
	COMPROBAR(h != nullptr);
	padre.kill();
	padre.waitForFinished(3000);
	if (h) {
		COMPROBAR(WaitForSingleObject(h, 3000) == WAIT_OBJECT_0);
		CloseHandle(h);
	}
}

} // namespace

int main(int argc, char **argv)
{
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
	QCoreApplication app(argc, argv);
	if (app.arguments().contains(u"--padre"_s))
		return hacerDePadre();
	probarEncuadre();
	probarRetrasos();
	probarTiempo();
	probarSuavizado();
	probarPerdida();
	probarBajar();
	probarOtraPersona();
	probarZoomYLimites();
	probarSeguidor();
	probarReintentos();
	probarSinTarjeta();
	probarMuerteDelPrograma();
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
