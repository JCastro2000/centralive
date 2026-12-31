// La cámara PTZ contra una cámara inventada en 127.0.0.1: la conexión, la parada
// garantizada, la página y el cambio a la cámara general. Abre ventanas: con
// lanzador.exe. Con una carpeta, guarda capturas. Nada sale de este PC.

#include "tipos_comun.h"

#include "camara_control.h"
#include "camara_falsa.h"
#include "camara_pagina.h"
#include "ejemplo.h"
#include "teclado.h"

#include <QKeyEvent>
#include <QListWidget>
#include <QProcess>
#include <QWheelEvent>

#include <thread>

#define NOMINMAX
#include <windows.h>

namespace {

using Modo = CamaraFalsa::Modo;
const QByteArray PARAR = Visca::detener();
const QByteArray PARAR_ZOOM = Visca::zoom(0);
const QString LOCAL = u"127.0.0.1"_s;

// Lo que se espera una parada pedida: bastante menos que el tope, para que no la tape.
constexpr int prontoMs = 300;

bool paraPronto(const CamaraFalsa &c, qint64 desde)
{
	llega([&] { return c.llego(PARAR, desde) >= 0 && !c.moviendoAMano(); }, 1500);
	const qint64 t = c.llego(PARAR, desde);
	if (t < 0 || t - desde > prontoMs)
		std::printf("  la parada tardó %lld ms\n", t < 0 ? -1LL : (long long)(t - desde));
	return t >= 0 && t - desde <= prontoMs && !c.moviendoAMano();
}

// Ya no llegan órdenes de movimiento.
bool quieta(const CamaraFalsa &c)
{
	const qint64 desde = ahoraCamara() + 100;
	esperar(800);
	return !c.moviendoAMano() && c.movimientos(desde) == 0;
}

DestinoPtz destino(const CamaraFalsa &c, EnlacePtz tipo = EnlacePtz::Udp)
{
	return {LOCAL, c.puerto(), tipo};
}

// Mantiene pedido un movimiento como lo haría la ventana.
void sostener(ConexionPtz &x, int ms)
{
	QElapsedTimer t;
	t.start();
	while (t.elapsed() < ms) {
		x.renovar();
		QThread::msleep(30);
	}
}

ResultadoPtz resultado(ConexionPtz &x, int numero, int ms = 8000)
{
	llega([&] { return x.resultado(numero) != ResultadoPtz::Pendiente; }, ms);
	return x.resultado(numero);
}

// ---- La conexión, sin ventana -----------------------------------------------------------

void probarConexionMovimiento()
{
	CamaraFalsa c;
	ConexionPtz x;
	COMPROBAR(x.estado() == ConexionEstado::SinConfigurar);
	x.mover({1});
	esperar(150);
	COMPROBAR(c.recibidos().isEmpty());
	x.configurar(destino(c));
	COMPROBAR(llega([&] { return x.estado() == ConexionEstado::Conectada; }));

	Visca::Movimiento m{-1, 1, 0, 8, 6};
	qint64 desde = ahoraCamara();
	x.mover(m);
	sostener(x, 1000);
	const QByteArray orden = Visca::mover(-1, 1, 8, 6);
	const int veces = c.cuantos(orden, desde);
	std::printf("en 1 s de movimiento llegó %d veces\n", veces);
	COMPROBAR(veces >= 3 && veces <= 5 && c.moviendoAMano() && c.pan() < -100);
	desde = ahoraCamara();
	x.soltar();
	COMPROBAR(paraPronto(c, desde));
	esperar(400);
	// Varias veces, por si se pierde alguna.
	COMPROBAR(c.cuantos(PARAR, desde) == Visca::Ordenes::paradas);
	COMPROBAR(quieta(c));

	// Aunque se pierdan las dos primeras paradas.
	x.mover(m);
	sostener(x, 200);
	c.perderParadas = 2;
	desde = ahoraCamara();
	x.soltar();
	COMPROBAR(paraPronto(c, desde));

	// El tope: nadie renueva.
	desde = ahoraCamara();
	x.mover({1});
	QThread::msleep(1100);
	const qint64 parada = c.llego(PARAR, desde);
	std::printf("sin renovar se paró a los %lld ms\n", (long long)(parada - desde));
	COMPROBAR(parada >= 0 && parada - desde >= 400 && parada - desde <= 800 && !c.moviendoAMano());
	COMPROBAR(!x.renovar() && quieta(c));

	// Zoom.
	desde = ahoraCamara();
	x.mover({0, 0, 1});
	sostener(x, 300);
	COMPROBAR(c.zoom() > 100 && c.cuantos(Visca::zoom(1), desde) >= 1);
	x.soltar();
	COMPROBAR(llega([&] { return !c.moviendoAMano() && c.llego(PARAR_ZOOM, desde) >= 0; }, 500));
}

void probarConexionParadas()
{
	// Cerrar: la conexión se destruye mientras se mueve.
	{
		CamaraFalsa c;
		auto x = std::make_unique<ConexionPtz>();
		x->configurar(destino(c));
		x->mover({1, 0, 1});
		sostener(*x, 300);
		COMPROBAR(c.moviendoAMano());
		const qint64 desde = ahoraCamara();
		x.reset();
		COMPROBAR(ahoraCamara() - desde < 1500);
		COMPROBAR(paraPronto(c, desde));
		COMPROBAR(c.llego(PARAR_ZOOM, desde) >= 0 && c.cuantos(PARAR, desde) >= 2);
	}
	// Cambiar de dirección: se para la anterior y la nueva no recibe nada del movimiento.
	{
		CamaraFalsa vieja, nueva;
		ConexionPtz x;
		x.configurar(destino(vieja));
		x.mover({1});
		sostener(x, 300);
		const qint64 desde = ahoraCamara();
		x.configurar(destino(nueva));
		COMPROBAR(paraPronto(vieja, desde));
		sostener(x, 500);
		COMPROBAR(nueva.movimientos() == 0 && vieja.movimientos(desde + 100) == 0);
		// Y a «sin configurar».
		x.mover({1});
		sostener(x, 300);
		const qint64 otra = ahoraCamara();
		x.configurar({});
		COMPROBAR(paraPronto(nueva, otra));
		COMPROBAR(llega([&] { return x.estado() == ConexionEstado::SinConfigurar; }));
	}
}

void probarConexionPosiciones()
{
	CamaraFalsa c;
	ConexionPtz x;
	x.configurar(destino(c));
	COMPROBAR(resultado(x, x.guardar(3)) == ResultadoPtz::PorRespuesta);
	COMPROBAR(c.cuantos(Visca::guardarMemoria(3)) == 1);

	c.viajeMs = 700;
	qint64 desde = ahoraCamara();
	int n = x.ir(3, 3000);
	esperar(300);
	COMPROBAR(x.resultado(n) == ResultadoPtz::Pendiente);
	COMPROBAR(resultado(x, n) == ResultadoPtz::PorRespuesta);
	COMPROBAR(ahoraCamara() - desde >= 700 && ahoraCamara() - desde < 2500);
	COMPROBAR(c.cuantos(Visca::recordarMemoria(3), desde) == 1);

	// El retraso pedido se respeta.
	c.viajeMs = 100;
	desde = ahoraCamara();
	n = x.ir(3, 3000, 400);
	COMPROBAR(resultado(x, n) == ResultadoPtz::PorRespuesta);
	COMPROBAR(c.llego(Visca::recordarMemoria(3), desde) - desde >= 395);

	// Se pierde la orden: se reenvía.
	c.perderMemorias = 1;
	desde = ahoraCamara();
	n = x.ir(2, 3000);
	COMPROBAR(resultado(x, n) == ResultadoPtz::PorRespuesta && c.cuantos(Visca::recordarMemoria(2), desde) == 1);

	c.error = true;
	COMPROBAR(resultado(x, x.ir(2, 3000)) == ResultadoPtz::Error);
	COMPROBAR(resultado(x, x.guardar(2)) == ResultadoPtz::Error);
	c.error = false;

	// Confirma pero nunca avisa de la llegada: por tiempo, con margen.
	c.sinFin = true;
	desde = ahoraCamara();
	COMPROBAR(resultado(x, x.ir(1, 500)) == ResultadoPtz::PorTiempo);
	COMPROBAR(ahoraCamara() - desde >= 5400);
	c.sinFin = false;

	// Muda: por el tiempo configurado.
	c.muda = true;
	desde = ahoraCamara();
	COMPROBAR(resultado(x, x.ir(1, 900)) == ResultadoPtz::PorTiempo);
	const qint64 tardo = ahoraCamara() - desde;
	COMPROBAR(tardo >= 900 && tardo < 2000);
	COMPROBAR(resultado(x, x.guardar(1)) == ResultadoPtz::SinRespuesta);
	c.muda = false;

	// Detener cancela el viaje y manda la parada.
	c.viajeMs = 2000;
	n = x.ir(3, 5000);
	COMPROBAR(llega([&] { return c.viajando(); }));
	desde = ahoraCamara();
	x.detener();
	COMPROBAR(resultado(x, n) == ResultadoPtz::Cancelado);
	COMPROBAR(llega([&] { return !c.viajando() && c.llego(PARAR, desde) >= 0; }, prontoMs));

	// Manejar a mano también.
	n = x.ir(3, 5000);
	x.mover({1});
	COMPROBAR(resultado(x, n) == ResultadoPtz::Cancelado);
	x.soltar();
}

void probarConexionEstados()
{
	// Acepta órdenes y no contesta.
	{
		CamaraFalsa c;
		c.muda = true;
		ConexionPtz x;
		x.configurar(destino(c));
		COMPROBAR(x.estado() == ConexionEstado::Conectando);
		COMPROBAR(llega([&] { return x.estado() == ConexionEstado::SinContestar; }, 4000));
		// Las órdenes salen igual.
		x.mover({1});
		sostener(x, 200);
		COMPROBAR(c.moviendoAMano());
		x.soltar();
		c.muda = false;
		COMPROBAR(llega([&] { return x.estado() == ConexionEstado::Conectada; }));
		c.muda = true;
		COMPROBAR(llega([&] { return x.estado() == ConexionEstado::NoResponde; }, 6000));
	}
	// Tarda en contestar: nada se detiene a esperarla.
	{
		CamaraFalsa c;
		c.retrasoMs = 600;
		ConexionPtz x;
		QElapsedTimer t;
		t.start();
		x.configurar(destino(c));
		x.mover({1});
		x.soltar();
		x.ir(0, 2000);
		x.detener();
		(void)x.estado();
		COMPROBAR(t.elapsed() < 50);
		COMPROBAR(llega([&] { return x.estado() == ConexionEstado::Conectada; }, 5000));
	}
	// VISCA sobre IP, con su cabecera.
	{
		CamaraFalsa c(Modo::ViscaIp);
		ConexionPtz x;
		x.configurar(destino(c, EnlacePtz::ViscaIp));
		COMPROBAR(llega([&] { return x.estado() == ConexionEstado::Conectada; }));
		COMPROBAR(resultado(x, x.ir(4, 3000)) == ResultadoPtz::PorRespuesta);
		x.mover({1});
		sostener(x, 200);
		const qint64 desde = ahoraCamara();
		x.soltar();
		COMPROBAR(paraPronto(c, desde));
	}
	// TCP.
	{
		auto c = std::make_unique<CamaraFalsa>(Modo::Tcp);
		auto x = std::make_unique<ConexionPtz>();
		x->configurar(destino(*c, EnlacePtz::Tcp));
		COMPROBAR(llega([&] { return x->estado() == ConexionEstado::Conectada; }));
		COMPROBAR(resultado(*x, x->ir(4, 3000)) == ResultadoPtz::PorRespuesta);
		x->mover({1});
		sostener(*x, 200);
		COMPROBAR(c->moviendoAMano());
		qint64 desde = ahoraCamara();
		x->soltar();
		COMPROBAR(paraPronto(*c, desde));
		x->mover({1});
		sostener(*x, 200);
		desde = ahoraCamara();
		x.reset();
		COMPROBAR(paraPronto(*c, desde));
		// Sin nadie escuchando.
		const quint16 puerto = c->puerto();
		c.reset();
		ConexionPtz sola;
		sola.configurar({LOCAL, puerto, EnlacePtz::Tcp});
		COMPROBAR(llega([&] { return sola.estado() == ConexionEstado::NoResponde; }, 5000));
		COMPROBAR(resultado(sola, sola.ir(0, 3000)) == ResultadoPtz::Error);
	}
	// La cámara se apaga y vuelve en el mismo sitio: se la sigue oyendo.
	{
		auto c = std::make_unique<CamaraFalsa>();
		const quint16 puerto = c->puerto();
		ConexionPtz x;
		x.configurar({LOCAL, puerto});
		COMPROBAR(llega([&] { return x.estado() == ConexionEstado::Conectada; }));
		c.reset();
		COMPROBAR(llega([&] { return x.estado() == ConexionEstado::NoResponde; }, 6000));
		CamaraFalsa vuelta(Modo::Udp, puerto);
		COMPROBAR(llega([&] { return x.estado() == ConexionEstado::Conectada; }, 3000));
	}
	// Direcciones que no valen.
	for (const char *mala : {"", "camara", "192.168.1", "224.0.0.1", "255.255.255.255", "0.0.0.0", "::1"})
		COMPROBAR(!DestinoPtz{QString::fromLatin1(mala)}.valido());
	COMPROBAR(DestinoPtz{LOCAL}.valido() && !DestinoPtz{LOCAL, 0}.valido());
}

// Posición y zoom: lo que usarán el seguimiento y los demás que manejen la cámara.
void probarConexionLectura()
{
	CamaraFalsa c;
	ConexionPtz x;
	COMPROBAR(!x.posicion() && !x.zoom());
	x.configurar(destino(c));
	COMPROBAR(llega([&] { return x.posicion() == QPoint(0, 0) && x.zoom() == 0; }, 4000));
	x.mover({-1});
	sostener(x, 300);
	x.soltar();
	COMPROBAR(llega([&] { return x.posicion() && x.posicion()->x() < -50; }, 3000));

	// El zoom a un valor; después de parar lo que se estuviera moviendo, para no cortarlo.
	x.mover({0, 0, 1});
	sostener(x, 200);
	qint64 desde = ahoraCamara();
	x.fijarZoom(0x1234);
	COMPROBAR(llega([&] { return x.zoom() == 0x1234; }, 3000));
	const qint64 enviado = c.llego(Visca::fijarZoom(0x1234), desde);
	COMPROBAR(c.cuantos(Visca::fijarZoom(0x1234), desde) == 1);
	COMPROBAR(c.cuantos(PARAR_ZOOM, desde) == Visca::Ordenes::paradas && c.cuantos(PARAR_ZOOM, enviado + 1) == 0);
	// Deja sin efecto el viaje.
	c.viajeMs = 2000;
	const int n = x.ir(3, 5000);
	COMPROBAR(llega([&] { return c.viajando(); }));
	x.fijarZoom(10);
	COMPROBAR(resultado(x, n) == ResultadoPtz::Cancelado);
	// Y detener deja sin enviar el que no haya salido.
	esperar(400);
	desde = ahoraCamara();
	x.mover({1});
	sostener(x, 100);
	x.fijarZoom(0x2000);
	x.detener();
	esperar(500);
	COMPROBAR(c.cuantos(Visca::fijarZoom(0x2000), desde) == 0);

	// Sin respuesta no se da por buena la última lectura.
	c.muda = true;
	COMPROBAR(llega([&] { return !x.posicion() && !x.zoom(); }, 6000));
	x.configurar({});
	COMPROBAR(!x.posicion() && !x.zoom());
}

// ---- El guardián ------------------------------------------------------------------------

// El proceso que hace de programa y muere de golpe: «--hijo <puerto> <enlace> <qué>».
int hijo(int argc, char *argv[])
{
	QCoreApplication aplicacion(argc, argv);
	const QString que = QString::fromLatin1(argv[4]);
	ConexionPtz x;
	x.configurar({LOCAL, quint16(std::atoi(argv[2])), enlaceDe(QString::fromLatin1(argv[3]))});
	if (!llega([&] { return x.estado() == ConexionEstado::Conectada && x.guardianPid(); }, 5000))
		return 1;
	if (que == u"mueve"_s)
		x.mover({1, 0, 1});
	else if (que == u"viaja"_s)
		x.ir(3, 30000);
	std::printf("guardian %lld\n", (long long)x.guardianPid());
	std::fflush(stdout);
	sostener(x, 700);
	std::printf("muere %lld\n", (long long)ahoraCamara());
	std::fflush(stdout);
	TerminateProcess(GetCurrentProcess(), 7);
	return 0;
}

HANDLE proceso(qint64 pid)
{
	return pid ? OpenProcess(SYNCHRONIZE, FALSE, DWORD(pid)) : nullptr;
}

bool terminado(HANDLE h, int ms)
{
	const bool si = h && WaitForSingleObject(h, DWORD(ms)) == WAIT_OBJECT_0;
	if (h)
		CloseHandle(h);
	return si;
}

void matarMientras(Modo modo, EnlacePtz tipo, const QString &que)
{
	CamaraFalsa c(modo);
	c.viajeMs = 30000;
	QProcess p;
	p.start(QCoreApplication::applicationFilePath(),
			{u"--hijo"_s, QString::number(c.puerto()), nombreDeEnlace(tipo), que});
	QByteArray salida;
	const auto dato = [&salida](const char *clave) {
		for (const QByteArray &linea : salida.split('\n'))
			if (linea.startsWith(clave) && salida.contains(linea + '\n'))
				return linea.mid(qstrlen(clave) + 1).trimmed().toLongLong();
		return 0LL;
	};
	llega([&] { salida += p.readAllStandardOutput(); return dato("guardian") != 0; }, 8000);
	const HANDLE guardian = proceso(dato("guardian"));
	COMPROBAR(guardian);
	if (que == u"mueve"_s)
		COMPROBAR(llega([&] { return c.moviendoAMano(); }, 600));
	else if (que == u"viaja"_s)
		COMPROBAR(llega([&] { return c.viajando(); }, 600));
	const int reinicios = c.reinicios;
	COMPROBAR(p.waitForFinished(8000) && p.exitCode() == 7);
	salida += p.readAllStandardOutput();
	const qint64 muerte = dato("muere");
	COMPROBAR(muerte > 0);
	if (que == u"quieto"_s) {
		// No había nada que parar: el guardián se va sin mandar nada.
		COMPROBAR(terminado(guardian, 2000));
		esperar(300);
		COMPROBAR(c.cuantos(PARAR) == 0 && c.cuantos(PARAR_ZOOM) == 0);
		return;
	}
	COMPROBAR(llega([&] { return c.llego(PARAR, muerte) >= 0 && !c.moviendoAMano() && !c.viajando(); }, 2000));
	const qint64 tardo = c.llego(PARAR, muerte) - muerte;
	std::printf("muerto el programa (%s, %s), la cámara paró a los %lld ms\n",
				qPrintable(nombreDeEnlace(tipo)), qPrintable(que), (long long)tardo);
	COMPROBAR(tardo >= 0 && tardo < 1000);
	COMPROBAR(terminado(guardian, 5000));
	COMPROBAR(c.cuantos(PARAR, muerte) >= 2 && c.cuantos(PARAR_ZOOM, muerte) >= 2);
	if (tipo == EnlacePtz::ViscaIp)
		COMPROBAR(c.reinicios > reinicios);
}

void probarGuardian()
{
	matarMientras(Modo::Udp, EnlacePtz::Udp, u"mueve"_s);
	matarMientras(Modo::ViscaIp, EnlacePtz::ViscaIp, u"mueve"_s);
	matarMientras(Modo::Tcp, EnlacePtz::Tcp, u"mueve"_s);
	matarMientras(Modo::Udp, EnlacePtz::Udp, u"viaja"_s);
	matarMientras(Modo::Udp, EnlacePtz::Udp, u"quieto"_s);

	// Cerrando bien: uno solo, ninguno vivo al final y ni una parada de más.
	{
		CamaraFalsa c, otra;
		auto x = std::make_unique<ConexionPtz>();
		x->configurar(destino(c));
		COMPROBAR(llega([&] { return x->guardianPid() != 0; }));
		const qint64 pid = x->guardianPid();
		x->configurar(destino(otra));
		esperar(300);
		COMPROBAR(x->guardianPid() == pid);
		x->mover({1});
		sostener(*x, 300);
		const HANDLE guardian = proceso(pid);
		const qint64 desde = ahoraCamara();
		x.reset();
		COMPROBAR(terminado(guardian, 0));
		esperar(500);
		COMPROBAR(otra.cuantos(PARAR, desde) == Visca::Ordenes::paradas);
	}
	// Si no arranca, la cámara funciona igual y queda dicho.
	{
		CamaraFalsa c;
		QMutex mutex;
		QStringList avisos;
		ConexionPtz x([&](const QString &t) { QMutexLocker b(&mutex); avisos.append(t); },
					  u"C:/no/existe/guardian_ptz.exe"_s);
		x.configurar(destino(c));
		COMPROBAR(llega([&] { return x.estado() == ConexionEstado::Conectada; }));
		x.mover({1});
		sostener(x, 200);
		COMPROBAR(c.moviendoAMano() && x.guardianPid() == 0);
		x.soltar();
		QMutexLocker b(&mutex);
		COMPROBAR(avisos.size() == 1 && avisos.first().contains(u"guardián"_s));
	}
}

void probarBusqueda()
{
	CamaraFalsa udp, ip(Modo::ViscaIp), muda;
	muda.muda = true;
	const DestinoPtz a = destino(udp), b = destino(ip, EnlacePtz::ViscaIp);
	BuscadorPtz buscador({a, destino(muda), b});
	COMPROBAR(llega([&] { return buscador.terminado(); }, 5000));
	const QList<DestinoPtz> hay = buscador.encontradas();
	COMPROBAR(hay.size() == 2 && hay.contains(a) && hay.contains(b));
	// Buscar no mueve nada.
	COMPROBAR(udp.movimientos() == 0 && udp.cuantos(Visca::leerPosicion()) == 1 && muda.movimientos() == 0);
}

// ---- Con la ventana ----------------------------------------------------------------------

void boton(QWidget *w, QEvent::Type tipo)
{
	const QPointF punto(w->width() / 2.0, w->height() / 2.0);
	QMouseEvent e(tipo, punto, w->mapToGlobal(punto), Qt::LeftButton,
				  tipo == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
	QApplication::sendEvent(w, &e);
}

template<class T> T *en(QWidget *w, const QString &nombre)
{
	T *t = w->findChild<T *>(nombre);
	if (!t) {
		std::printf("No hay «%s»\n", qPrintable(nombre));
		std::fflush(stdout);
		std::_Exit(1);
	}
	return t;
}

struct Escenario {
	Programa &p;
	QUuid ptz, general, otra;

	QWidget *w() const { return p.ventana.get(); }
	QPushButton *b(const char *nombre) const { return en<QPushButton>(w(), QString::fromLatin1(nombre)); }
	PaginaCamara *pagina() const
	{
		auto *x = dynamic_cast<PaginaCamara *>(w()->findChild<QWidget *>(u"paginaCamara"_s));
		COMPROBAR(x != nullptr);
		return x;
	}
	void abrirPagina()
	{
		en<QPushButton>(w(), u"abrirCamara"_s)->click();
		esperar(250);
	}
	void flecha(Qt::Key k, bool abajo, bool repetida = false)
	{
		QKeyEvent e(abajo ? QEvent::KeyPress : QEvent::KeyRelease, k, Qt::NoModifier, {}, repetida);
		QApplication::sendEvent(pagina(), &e);
	}
	void configurar(const std::function<void(Configuracion &)> &f)
	{
		Configuracion c = p.ventana->configuracion();
		f(c);
		COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
		esperar(30);
	}
	void conectar(const CamaraFalsa &c)
	{
		configurar([&](Configuracion &x) {
			x.ptzIp = LOCAL;
			x.ptzPuerto = c.puerto();
			x.ptzTipo = u"udp"_s;
		});
		COMPROBAR(llega([&] { return p.ventana->camara().estado() == ConexionEstado::Conectada; }));
	}
	// Mantiene pulsado un botón de la página y espera a que la cámara se mueva.
	void pulsar(const char *nombre, const CamaraFalsa &c)
	{
		boton(b(nombre), QEvent::MouseButtonPress);
		COMPROBAR(llega([&] { return c.moviendoAMano(); }, 1000));
	}
};

void probarPagina(Escenario &e, CamaraFalsa &c)
{
	Programa &p = e.p;
	e.abrirPagina();
	auto *estado = en<QLabel>(e.w(), u"ptzEstado"_s);
	COMPROBAR(estado->text() == u"Sin configurar"_s && !e.b("ptzIzquierda")->isEnabled() &&
			  !e.b("ptzGuardar")->isEnabled() && e.b("ptzDetener")->isEnabled());

	// Los ajustes: una dirección mala no entra.
	p.alDialogo([&](QDialog *d) {
		auto *ip = campo<QLineEdit>(d, "ajustePtzIp");
		auto *tipo = campo<QComboBox>(d, "ajustePtzTipo");
		auto *puerto = campo<QSpinBox>(d, "ajustePtzPuerto");
		COMPROBAR(puerto->value() == 5678);
		tipo->setCurrentIndex(tipo->findData(u"visca-ip"_s));
		COMPROBAR(puerto->value() == 52381);
		tipo->setCurrentIndex(tipo->findData(u"udp"_s));
		COMPROBAR(puerto->value() == 5678);
		ip->setText(u"no es una ip"_s);
		p.boton(d, u"Aceptar"_s)->click();
		COMPROBAR(d->isVisible() && !campo<QLabel>(d, "ajustePtzError")->text().isEmpty());
		ip->setText(LOCAL);
		puerto->setValue(c.puerto());
		auto *ptz = campo<QComboBox>(d, "ajustePtzEntrada");
		auto *general = campo<QComboBox>(d, "ajustePtzGeneral");
		ptz->setCurrentIndex(ptz->findData(e.ptz));
		general->setCurrentIndex(general->findData(e.general));
		p.boton(d, u"Aceptar"_s)->click();
	});
	e.b("ptzAjustes")->click();
	esperar(100);
	COMPROBAR(p.proyecto().camaraPtz() == e.ptz && p.proyecto().camaraGeneral() == e.general);
	COMPROBAR(p.ventana->configuracion().ptzIp == LOCAL && p.ventana->configuracion().ptzPuerto == c.puerto());
	COMPROBAR(llega([&] { return estado->text() == u"Conectada en 127.0.0.1"_s; }));
	COMPROBAR(e.b("ptzIzquierda")->isEnabled());

	// La velocidad se recuerda y se usa.
	en<QSlider>(e.w(), u"ptzVelocidad"_s)->setValue(24);
	COMPROBAR(p.ventana->configuracion().ptzVelocidad == 24);

	// Parada 1: soltar el botón.
	qint64 desde = ahoraCamara();
	e.pulsar("ptzIzquierda", c);
	esperar(900);
	COMPROBAR(c.moviendoAMano() && c.cuantos(Visca::mover(-1, 0, 24, 20), desde) >= 3);
	desde = ahoraCamara();
	boton(e.b("ptzIzquierda"), QEvent::MouseButtonRelease);
	COMPROBAR(paraPronto(c, desde));
	COMPROBAR(quieta(c));
	// Con el teclado, también al soltar; la repetición del sistema no hace nada.
	e.flecha(Qt::Key_Up, true);
	COMPROBAR(llega([&] { return c.moviendoAMano(); }));
	e.flecha(Qt::Key_Up, false, true);
	e.flecha(Qt::Key_Up, true, true);
	esperar(400);
	COMPROBAR(c.moviendoAMano());
	desde = ahoraCamara();
	e.flecha(Qt::Key_Up, false);
	COMPROBAR(paraPronto(c, desde));

	// Parada 2: la ventana pierde el foco.
	e.pulsar("ptzDerecha", c);
	esperar(300);
	desde = ahoraCamara();
	QEvent sinFoco(QEvent::WindowDeactivate);
	QApplication::sendEvent(e.w(), &sinFoco);
	COMPROBAR(paraPronto(c, desde));
	COMPROBAR(quieta(c) && !e.b("ptzDerecha")->isDown());
	boton(e.b("ptzDerecha"), QEvent::MouseButtonRelease);

	// Parada 3: cerrar la página.
	e.flecha(Qt::Key_Left, true);
	COMPROBAR(llega([&] { return c.moviendoAMano(); }));
	esperar(300);
	desde = ahoraCamara();
	e.b("ptzVolver")->click();
	COMPROBAR(paraPronto(c, desde));
	COMPROBAR(quieta(c));
	e.abrirPagina();
	// También con el botón del ratón hundido, que no depende del foco: la página se
	// cierra, por ejemplo, con un atajo.
	e.pulsar("ptzIzquierda", c);
	esperar(300);
	desde = ahoraCamara();
	p.ventana->cerrarCamara();
	COMPROBAR(paraPronto(c, desde));
	COMPROBAR(quieta(c));
	e.abrirPagina();
	boton(e.b("ptzIzquierda"), QEvent::MouseButtonRelease);

	// El hilo de la ventana se cuelga con el botón pulsado.
	e.pulsar("ptzArriba", c);
	esperar(300);
	desde = ahoraCamara();
	QThread::msleep(1100);
	const qint64 parada = c.llego(PARAR, desde);
	std::printf("con la ventana colgada se paró a los %lld ms\n", (long long)(parada - desde));
	COMPROBAR(parada >= 0 && parada - desde <= 800 && !c.moviendoAMano());
	// Al volver no sigue sola, aunque el botón siga hundido.
	COMPROBAR(quieta(c));
	boton(e.b("ptzArriba"), QEvent::MouseButtonRelease);

	// «Detener cámara».
	e.flecha(Qt::Key_Right, true);
	COMPROBAR(llega([&] { return c.moviendoAMano(); }));
	desde = ahoraCamara();
	e.b("ptzDetener")->pressed();
	COMPROBAR(paraPronto(c, desde));
	COMPROBAR(c.llego(PARAR_ZOOM, desde) >= 0 && quieta(c));
	e.flecha(Qt::Key_Right, false);

	// La rueda sobre la imagen acerca un momento.
	auto *imagen = en<QWidget>(e.w(), u"ptzImagen"_s);
	const double zoom = c.zoom();
	desde = ahoraCamara();
	QWheelEvent rueda(QPointF(10, 10), imagen->mapToGlobal(QPointF(10, 10)), {}, QPoint(0, 120), Qt::NoButton,
					  Qt::NoModifier, Qt::NoScrollPhase, false);
	QApplication::sendEvent(imagen, &rueda);
	COMPROBAR(llega([&] { return c.llego(PARAR_ZOOM, desde) >= 0; }, 1000));
	COMPROBAR(c.llego(Visca::zoom(1), desde) >= 0 && c.zoom() > zoom && !c.moviendoAMano());

	// Parada 4: cambiar de dirección, o de cámara.
	CamaraFalsa otra;
	e.pulsar("ptzIzquierda", c);
	esperar(300);
	desde = ahoraCamara();
	e.configurar([&](Configuracion &x) { x.ptzPuerto = otra.puerto(); });
	COMPROBAR(paraPronto(c, desde));
	esperar(700);
	COMPROBAR(otra.movimientos() == 0 && c.movimientos(desde + 100) == 0);
	boton(e.b("ptzIzquierda"), QEvent::MouseButtonRelease);
	e.conectar(c);
	e.pulsar("ptzIzquierda", c);
	esperar(300);
	desde = ahoraCamara();
	p.ventana->ponerCamaras(e.otra, e.general);
	COMPROBAR(paraPronto(c, desde));
	COMPROBAR(quieta(c));
	boton(e.b("ptzIzquierda"), QEvent::MouseButtonRelease);
	p.ventana->ponerCamaras(e.ptz, e.general);
	esperar(400);

	// Parada 5: cerrar el programa moviendo.
	e.pulsar("ptzAbajo", c);
	esperar(300);
	desde = ahoraCamara();
	const Proyecto proyecto = p.proyecto();
	p.ventana.reset();
	COMPROBAR(paraPronto(c, desde));
	COMPROBAR(quieta(c));
	p.abrir();
	p.ventana->usarSinGuardar(proyecto, u"Cámara"_s);
	e.abrirPagina();
	COMPROBAR(p.ventana->configuracion().ptzPuerto == c.puerto());
}

void probarPosiciones(Escenario &e, CamaraFalsa &c)
{
	Programa &p = e.p;
	const auto nombres = [&] { return p.ventana->configuracion().ptzPosiciones; };
	p.r.texto = u"Púlpito"_s;
	qint64 desde = ahoraCamara();
	e.b("ptzGuardar")->click();
	COMPROBAR(llega([&] { return nombres().value(u"0"_s) == u"Púlpito"_s; }));
	COMPROBAR(c.llego(Visca::guardarMemoria(0), desde) >= 0);
	p.r.texto = u"Músicos"_s;
	e.b("ptzGuardar")->click();
	COMPROBAR(llega([&] { return nombres().value(u"1"_s) == u"Músicos"_s; }));
	esperar(300);
	desde = ahoraCamara();
	e.b("ptzPosicion_1")->click();
	COMPROBAR(llega([&] { return c.llego(Visca::recordarMemoria(1), desde) >= 0; }));
	COMPROBAR(llega([&] { return e.b("ptzPosicion_1")->property("clase").toString() == u"claro"_s; }));
	COMPROBAR(llega([&] { return !p.ventana->camara().viajando(); }));

	const auto menu = [&](const QString &accion) {
		e.b("ptzEditar_1")->click();
		esperar(50);
		auto *m = e.w()->findChild<QMenu *>(u"menuPosicion"_s);
		COMPROBAR(m && m->isVisible());
		p.accion(m, accion)->trigger();
		m->close();
		esperar(100);
	};
	p.r.texto = u"Coro & banda"_s;
	menu(u"Cambiar nombre…"_s);
	COMPROBAR(nombres().value(u"1"_s) == u"Coro & banda"_s);
	// Reemplazar pide confirmación.
	desde = ahoraCamara();
	p.r.botones = {u"Cancelar"_s};
	menu(u"Reemplazar con la vista actual"_s);
	esperar(300);
	COMPROBAR(c.llego(Visca::guardarMemoria(1), desde) < 0);
	p.r.botones = {u"Reemplazar"_s};
	menu(u"Reemplazar con la vista actual"_s);
	COMPROBAR(llega([&] { return c.llego(Visca::guardarMemoria(1), desde) >= 0; }));
	esperar(300);
	p.r.botones = {u"Cancelar"_s};
	menu(u"Borrar…"_s);
	COMPROBAR(nombres().size() == 2);
	p.r.botones = {u"Borrar"_s};
	menu(u"Borrar…"_s);
	COMPROBAR(nombres().size() == 1 && !e.w()->findChild<QPushButton *>(u"ptzPosicion_1"_s));
	// Si la cámara da un error al guardar, no se anota.
	c.error = true;
	p.r.texto = u"No"_s;
	e.b("ptzGuardar")->click();
	COMPROBAR(llega([&] { return en<QLabel>(e.w(), u"ptzAviso"_s)->text().contains(u"no pudo"_s); }));
	COMPROBAR(nombres().size() == 1);
	c.error = false;
	p.r.texto = u"Centro"_s;
	e.b("ptzGuardar")->click();
	COMPROBAR(llega([&] { return nombres().value(u"1"_s) == u"Centro"_s; }));
}

void probarCambioOculto(Escenario &e, CamaraFalsa &c)
{
	Programa &p = e.p;
	Sesion &s = p.ventana->sesion();
	ControlPtz &control = p.ventana->camara();
	const auto llamar = [&] { e.b("ptzPosicion_0")->click(); };
	const auto llegada = [&] { return llega([&] { return !control.viajando(); }, 6000) && (esperar(150), true); };
	const auto alAire = [&](const QUuid &yt, const QUuid &sala) {
		const bool bien = s.alAire(YT) == yt && s.alAire(SALA) == sala;
		if (!bien)
			std::printf("  al aire: %s y %s\n", qPrintable(p.proyecto().buscar(s.alAire(YT))->nombre),
						qPrintable(s.alAire(SALA).isNull() ? u"nada"_s : p.proyecto().buscar(s.alAire(SALA))->nombre));
		return bien;
	};
	const auto reponer = [&] {
		s.seguirYouTube(SALA, true);
		s.lanzar(e.ptz, {YT});
		esperar(100);
	};
	c.viajeMs = 1200;
	s.ponerEnPrevio(e.otra);

	// Con la PTZ al aire: la general hasta que llega, y vuelta.
	reponer();
	qint64 desde = ahoraCamara();
	llamar();
	COMPROBAR(alAire(e.general, e.general));
	COMPROBAR(sale(p.motor, verde));
	esperar(700);
	COMPROBAR(c.viajando() && alAire(e.general, e.general));
	// Primero el cambio y después la orden.
	COMPROBAR(c.llego(Visca::recordarMemoria(0), desde) - desde >= ControlPtz::cambioMs - 5);
	COMPROBAR(llegada());
	COMPROBAR(alAire(e.ptz, e.ptz) && s.sigueYouTube(SALA) && s.previo() == e.otra);

	// El operador pone otra cosa mientras tanto: no se le quita.
	llamar();
	esperar(300);
	s.lanzar(e.otra, {YT});
	COMPROBAR(llegada());
	COMPROBAR(alAire(e.otra, e.otra));

	// Aunque ponga lo mismo que había puesto el programa.
	reponer();
	llamar();
	esperar(300);
	s.lanzar(e.general, {SALA});
	COMPROBAR(llegada());
	COMPROBAR(alAire(e.ptz, e.general));

	// Solo donde estaba la PTZ.
	reponer();
	s.lanzar(e.otra, {SALA});
	llamar();
	COMPROBAR(alAire(e.general, e.otra));
	COMPROBAR(llegada());
	COMPROBAR(alAire(e.ptz, e.otra));
	// Sin la PTZ al aire, nada cambia.
	s.seguirYouTube(SALA, true);
	s.lanzar(e.otra, {YT});
	llamar();
	COMPROBAR(alAire(e.otra, e.otra));
	COMPROBAR(llegada());
	COMPROBAR(alAire(e.otra, e.otra));

	// En pleno viaje no se guarda la posición.
	reponer();
	llamar();
	p.r.texto = u"A medias"_s;
	qint64 antes = ahoraCamara();
	e.b("ptzGuardar")->click();
	COMPROBAR(llegada());
	COMPROBAR(c.llego(Visca::guardarMemoria(2), antes) < 0 && p.ventana->configuracion().ptzPosiciones.size() == 2);

	// Dos posiciones seguidas: vuelve al final de la segunda.
	reponer();
	llamar();
	esperar(600);
	e.b("ptzPosicion_1")->click();
	esperar(900);
	COMPROBAR(alAire(e.general, e.general) && control.viajando());
	COMPROBAR(llegada());
	COMPROBAR(alAire(e.ptz, e.ptz));

	// Sin respuesta: por tiempo.
	e.configurar([](Configuracion &x) { x.ptzEsperaS = 1; });
	c.muda = true;
	reponer();
	desde = ahoraCamara();
	llamar();
	esperar(600);
	COMPROBAR(alAire(e.general, e.general));
	COMPROBAR(llegada());
	COMPROBAR(alAire(e.ptz, e.ptz) && ahoraCamara() - desde >= 1000 && ahoraCamara() - desde < 2600);
	c.muda = false;
	e.configurar([](Configuracion &x) { x.ptzEsperaS = 5; });
	esperar(1200);

	// Con error vuelve enseguida.
	c.error = true;
	reponer();
	llamar();
	COMPROBAR(llegada());
	COMPROBAR(alAire(e.ptz, e.ptz));
	c.error = false;

	// Detener en pleno viaje.
	reponer();
	llamar();
	COMPROBAR(llega([&] { return c.viajando(); }));
	desde = ahoraCamara();
	e.b("ptzDetener")->pressed();
	COMPROBAR(llegada());
	COMPROBAR(alAire(e.ptz, e.ptz) && c.llego(PARAR, desde) >= 0 && !c.viajando());

	// A mano en pleno viaje: la general sigue hasta que se suelta.
	reponer();
	llamar();
	COMPROBAR(llega([&] { return c.viajando(); }));
	e.pulsar("ptzIzquierda", c);
	esperar(300);
	COMPROBAR(alAire(e.general, e.general));
	boton(e.b("ptzIzquierda"), QEvent::MouseButtonRelease);
	esperar(200);
	COMPROBAR(alAire(e.ptz, e.ptz));

	// Cerrar la página no corta el viaje ni deja la general puesta.
	reponer();
	llamar();
	esperar(300);
	e.b("ptzVolver")->click();
	COMPROBAR(c.viajando());
	COMPROBAR(llegada());
	COMPROBAR(alAire(e.ptz, e.ptz));
	e.abrirPagina();

	// Apagado en los ajustes.
	e.configurar([](Configuracion &x) { x.ptzWebcam = false; });
	reponer();
	llamar();
	COMPROBAR(alAire(e.ptz, e.ptz));
	COMPROBAR(llegada());
	e.configurar([](Configuracion &x) { x.ptzWebcam = true; });
	c.viajeMs = 300;
}

void probarAtajosYVarios(Escenario &e, CamaraFalsa &c, const QString &base)
{
	Programa &p = e.p;
	e.b("ptzVolver")->click();
	e.configurar([](Configuracion &x) {
		x.atajos = {};
		Atajos::poner(x.atajos, u"ptz:1"_s, {{u"Ctrl+1"_s, true}});
		Atajos::poner(x.atajos, u"ptz:detener"_s, {{u"Ctrl+0"_s, true}});
		Atajos::poner(x.atajos, u"camara"_s, {{u"Ctrl+K"_s}});
	});
	const auto global = [&](const char *teclas) {
		const int id = p.r.globales.key(QString::fromLatin1(teclas), -1);
		COMPROBAR(id >= 0);
		p.ventana->teclado().pulsadoGlobal(id);
		esperar(30);
	};
	// Desde la pantalla principal.
	qint64 desde = ahoraCamara();
	global("Ctrl+1");
	COMPROBAR(llega([&] { return c.llego(Visca::recordarMemoria(0), desde) >= 0; }));
	desde = ahoraCamara();
	global("Ctrl+0");
	COMPROBAR(llega([&] { return c.llego(PARAR, desde) >= 0; }, prontoMs));
	// Detener vale también en Configuración.
	p.ventana->abrirConfiguracion();
	desde = ahoraCamara();
	global("Ctrl+0");
	COMPROBAR(llega([&] { return c.llego(PARAR, desde) >= 0; }, prontoMs));
	p.ventana->cerrarConfiguracion();
	QKeyEvent k(QEvent::KeyPress, Qt::Key_K, Qt::ControlModifier);
	QApplication::sendEvent(e.w(), &k);
	esperar(100);
	COMPROBAR(e.pagina()->isVisible());
	// En la página siguen los atajos de siempre.
	QKeyEvent f1(QEvent::KeyPress, Qt::Key_F1, Qt::NoModifier);
	p.ventana->sesion().ponerEnPrevio(e.otra);
	QApplication::sendEvent(e.pagina(), &f1);
	COMPROBAR(p.ventana->sesion().previo() == e.ptz);

	// El informe no lleva la dirección ni los nombres de las posiciones.
	const QString zip = base + u"/informe.zip"_s, fuera = base + u"/informe"_s;
	p.r.guardar = zip;
	p.r.botones = {u"Guardar…"_s};
	p.ventana->guardarInforme();
	QDir().mkpath(fuera);
	COMPROBAR(hecho(qEnvironmentVariable("SystemRoot") + u"/System32/tar.exe"_s, {u"-xf"_s, zip, u"-C"_s, fuera}));
	const QByteArray configuracion = leer(fuera + u"/configuracion.json"_s);
	COMPROBAR(configuracion.contains("ptzIp") && !configuracion.contains("127.0.0.1") &&
			  !configuracion.contains("Púlpito") && !configuracion.contains("Centro"));

	// Buscar cámara: pregunta solo a lo que se le da.
	CamaraFalsa hallada(Modo::ViscaIp);
	p.ventana->dialogos.direccionesCamara = [&] {
		return QList<DestinoPtz>{destino(hallada, EnlacePtz::ViscaIp)};
	};
	COMPROBAR(hallada.recibidos().isEmpty());
	p.alDialogo([&](QDialog *d) {
		auto *lista = campo<QListWidget>(d, "ptzEncontradas");
		COMPROBAR(llega([&] { return lista->count() == 1 && campo<QLabel>(d, "ptzBusqueda")->text().endsWith(u':'); },
						5000));
		campo<QPushButton>(d, "ptzUsar")->click();
	});
	e.b("ptzBuscar")->click();
	esperar(100);
	COMPROBAR(p.ventana->configuracion().ptzPuerto == hallada.puerto() &&
			  p.ventana->configuracion().ptzTipo == u"visca-ip"_s);
	COMPROBAR(llega([&] { return en<QLabel>(e.w(), u"ptzEstado"_s)->text().startsWith(u"Conectada"_s); }));
	p.ventana->dialogos.direccionesCamara = [] { return QList<DestinoPtz>(); };

	// El proyecto recuerda cuál es cada cámara.
	const QString ruta = base + u"/con camaras.json"_s;
	COMPROBAR(Almacen::guardar(p.proyecto(), ruta).correcto);
	const ResultadoCarga carga = Almacen::cargar(ruta);
	COMPROBAR(carga.correcto && carga.proyecto.camaraPtz() == e.ptz && carga.proyecto.camaraGeneral() == e.general);
}

// La PTZ dentro de una composición también se tapa.
void probarEnComposicion(Escenario &e, CamaraFalsa &c)
{
	Programa &p = e.p;
	Proyecto proyecto;
	const QUuid ptz = proyecto.agregar(entrada(u"PTZ"_s, TipoContenido::Camara, u"prueba-a"_s));
	const QUuid general = proyecto.agregar(p.proyecto().buscar(e.general)[0]);
	Entrada comp = entrada(u"Con letra"_s, TipoContenido::Composicion);
	comp.piezas = {{{}, u"Cámara"_s, {TipoContenido::Camara, u"prueba-a"_s}}};
	const QUuid con = proyecto.agregar(comp);
	proyecto.ponerCamaraPtz(ptz);
	proyecto.ponerCamaraGeneral(general);
	p.ventana->usarSinGuardar(proyecto, u"Composición"_s);
	e.conectar(c);
	e.abrirPagina();
	c.viajeMs = 600;
	p.ventana->sesion().lanzar(con);
	p.ventana->camara().ir(0);
	COMPROBAR(p.ventana->sesion().alAire(YT) == general);
	COMPROBAR(llega([&] { return p.ventana->sesion().alAire(YT) == con; }, 4000));
}

void retratar(Escenario &e, CamaraFalsa &c, const QString &base)
{
	if (qEnvironmentVariable("CAPTURAS").isEmpty())
		return;
	Programa &p = e.p;
	Proyecto ejemplo = crearEjemplo(base + u"/ejemplo"_s);
	QUuid ptz, general;
	for (const Entrada &x : ejemplo.entradas()) {
		if (x.nombre.contains(u"PTZ"_s) && x.contenido.tipo != TipoContenido::Composicion)
			ptz = x.id;
		if (x.nombre.contains(u"general"_s, Qt::CaseInsensitive) && x.contenido.tipo != TipoContenido::Composicion)
			general = x.id;
	}
	COMPROBAR(!ptz.isNull() && !general.isNull());
	ejemplo.ponerCamaraPtz(ptz);
	ejemplo.ponerCamaraGeneral(general);
	p.ventana->usarSinGuardar(ejemplo, u"Culto del sábado"_s);
	e.conectar(c);
	e.configurar([](Configuracion &x) {
		x.ptzPosiciones = {{u"0"_s, u"Púlpito"_s}, {u"1"_s, u"Músicos"_s}, {u"2"_s, u"Centro"_s}};
		x.ptzVelocidad = 12;
	});
	for (const QSize &tamano : {QSize(1366, 768), QSize(1440, 900)}) {
		const QByteArray medida = u"%1x%2"_s.arg(tamano.width()).arg(tamano.height()).toLatin1();
		p.ventana->resize(tamano);
		e.abrirPagina();
		e.b("ptzPosicion_0")->click();
		esperar(1200);
		foto(p.ventana.get(), ("camara-" + medida).constData());
		p.alDialogo([&](QDialog *d) { foto(d, ("camara-ajustes-" + medida).constData()); });
		e.b("ptzAjustes")->click();
		e.b("ptzVolver")->click();
		foto(p.ventana.get(), ("principal-" + medida).constData());
		COMPROBAR(p.ventana->width() == tamano.width());
	}
}

} // namespace

int main(int argc, char *argv[])
{
	if (argc == 5 && !qstrcmp(argv[1], "--hijo"))
		return hijo(argc, argv);
	if (enEscritorioVisible()) {
		std::fputs("Abre ventanas: ejecútala con lanzador.exe.\n", stderr);
		return 3;
	}
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	QApplication aplicacion(argc, argv);
	aplicacion.setQuitOnLastWindowClosed(false);
	SinFoco sinFoco;
	aplicacion.installEventFilter(&sinFoco);
	aplicacion.setStyle(u"Fusion"_s);
	aplicacion.setPalette(Estilo::paleta());
	aplicacion.setStyleSheet(Estilo::hoja());
	if (argc > 1)
		qputenv("CAPTURAS", QString::fromLocal8Bit(argv[1]).toUtf8());

	std::thread([] {
		std::this_thread::sleep_for(std::chrono::seconds(150));
		std::printf("La prueba no termina; la última comprobación fue la de la línea %d\n", ultimaLinea.load());
		std::_Exit(4);
	}).detach();

	probarConexionMovimiento();
	probarConexionParadas();
	probarConexionPosiciones();
	probarConexionEstados();
	probarConexionLectura();
	probarGuardian();
	probarBusqueda();

	QTemporaryDir temporal;
	const QString base = temporal.path();
	const QString imagenRoja = pintar(base + u"/roja.png"_s, rojo);
	const QString imagenVerde = pintar(base + u"/verde.png"_s, verde);
	const QString imagenAzul = pintar(base + u"/azul.png"_s, azul);
	QString motivo;
	std::unique_ptr<Motor> motor = Motor::iniciar({base + u"/motor"_s, false}, &motivo);
	if (!motor) {
		std::printf("No arranca el motor: %s\n", qPrintable(motivo));
		return 1;
	}
	{
		CamaraFalsa camara;
		Programa p(*motor, base + u"/configuracion"_s);
		motor->ponerTransicion(YT, Transicion::Corte);
		motor->ponerTransicion(SALA, Transicion::Corte);
		Proyecto proyecto;
		Escenario e{p,
					proyecto.agregar(entrada(u"PTZ"_s, TipoContenido::Imagen, imagenRoja)),
					proyecto.agregar(entrada(u"General"_s, TipoContenido::Imagen, imagenVerde)),
					proyecto.agregar(entrada(u"Otra"_s, TipoContenido::Imagen, imagenAzul))};
		p.ventana->usarSinGuardar(proyecto, u"Cámara"_s);
		p.ventana->resize(1440, 900);
		esperar(300);
		probarPagina(e, camara);
		probarPosiciones(e, camara);
		probarCambioOculto(e, camara);
		probarAtajosYVarios(e, camara, base);
		probarEnComposicion(e, camara);
		retratar(e, camara, base);
	}
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
