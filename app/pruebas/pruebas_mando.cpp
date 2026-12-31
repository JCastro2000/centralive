// El control de juego dentro del programa, de punta a punta: mandos virtuales de SDL
// (nunca los de este PC) y una cámara VISCA inventada en 127.0.0.1. Abre ventanas: con
// lanzador.exe. Con una carpeta, guarda capturas.

#include "tipos_comun.h"

#include "camara_control.h"
#include "camara_falsa.h"
#include "mando_control.h"
#include "mando_ensenar.h"
#include "transmitir.h"

#include <SDL3/SDL.h>

#include <thread>

#define NOMINMAX
#include <windows.h>

namespace {

const QByteArray PARAR = Visca::detener();
const QByteArray GIRO = QByteArray::fromHex("81010601");

FuenteSdl *fuente = nullptr;
CamaraFalsa *camara = nullptr;
Programa *p = nullptr;

ControlMando &mando()
{
	return *p->ventana->mando();
}

// Un control inventado: con «gamepad», SDL lo reconoce como un mando.
struct Mandito {
	SDL_JoystickID id = 0;
	SDL_Joystick *j = nullptr;
	bool gamepad;

	explicit Mandito(const char *nombre, Uint16 producto = 1, bool gamepad = true) : gamepad(gamepad)
	{
		SDL_VirtualJoystickDesc d;
		SDL_INIT_INTERFACE(&d);
		d.type = gamepad ? SDL_JOYSTICK_TYPE_GAMEPAD : SDL_JOYSTICK_TYPE_UNKNOWN;
		d.name = nombre;
		d.vendor_id = 0x1209;
		d.product_id = producto;
		d.naxes = 6;
		d.nbuttons = gamepad ? 15 : 8;
		if (gamepad) {
			d.button_mask = 0x7FFF;
			d.axis_mask = 0x3F;
		}
		id = SDL_AttachVirtualJoystick(&d);
		j = SDL_OpenJoystick(id);
		COMPROBAR(id && j);
		gatillo(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 0);
		gatillo(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0);
	}
	~Mandito() { desconectar(); }
	void desconectar()
	{
		if (!j)
			return;
		SDL_CloseJoystick(j);
		j = nullptr;
		SDL_DetachVirtualJoystick(id);
	}
	void eje(int e, double v) { SDL_SetJoystickVirtualAxis(j, e, Sint16(v * 32767)); }
	void gatillo(int e, double v) { SDL_SetJoystickVirtualAxis(j, e, Sint16(-32768 + v * 65535)); }
	void palanca(double x, double y = 0)
	{
		eje(0, x);
		eje(1, y);
	}
	void boton(int b, bool abajo) { SDL_SetJoystickVirtualButton(j, b, abajo); }
	// Pulsar y soltar, dejando pasar el antirrebote.
	void toque(int b, int despues = 220)
	{
		boton(b, true);
		esperar(50);
		boton(b, false);
		esperar(despues);
	}
};

// Visto por el programa y ya en el centro.
void asentar()
{
	esperar(Mando::Reparto::asientoMs + Mando::Reparto::centroMs + 60);
}

bool gira(qint64 desde)
{
	return llega([&] { return camara->movimientos(desde) > 0 && camara->moviendoAMano(); }, 800);
}

bool para(qint64 desde, int ms = 250)
{
	llega([&] { return camara->llego(PARAR, desde) >= 0 && !camara->moviendoAMano(); }, ms + 600);
	const qint64 t = camara->llego(PARAR, desde);
	if (t < 0 || t - desde > ms)
		std::printf("  la parada tardó %lld ms\n", t < 0 ? -1LL : (long long)(t - desde));
	return t >= 0 && t - desde <= ms && !camara->moviendoAMano();
}

bool nada(int ms = 250)
{
	const qint64 desde = ahoraCamara();
	esperar(ms);
	return camara->movimientos(desde) == 0 && !camara->moviendoAMano();
}

// La última orden de giro: velocidades y sentidos.
QByteArray ultimoGiro()
{
	QByteArray u;
	for (const CamaraFalsa::Recibido &r : camara->recibidos())
		if (r.visca.startsWith(GIRO))
			u = r.visca;
	return u;
}

void ponerMando(const std::function<void(Mando::Ajustes &)> &cambiar)
{
	Mando::Ajustes a = Mando::Ajustes::deJson(p->ventana->configuracion().mando);
	cambiar(a);
	COMPROBAR(p->ventana->guardarMando(a.aJson()).isEmpty());
	esperar(60);
}

void probarMovimiento(Mandito &a)
{
	COMPROBAR(mando().texto() == u"Control de prueba"_s && mando().problema().isEmpty());
	qint64 desde = ahoraCamara();
	a.palanca(1);
	COMPROBAR(gira(desde) && llega([] { return ultimoGiro() == Visca::mover(1, 0, 24, 1); }, 500));
	a.palanca(0.575);
	COMPROBAR(llega([] { return ultimoGiro() == Visca::mover(1, 0, 6, 1); }, 500));
	a.palanca(-0.71, -0.71);
	COMPROBAR(llega([] { return ultimoGiro().mid(6, 2) == QByteArray::fromHex("0101"); }, 500));
	desde = ahoraCamara();
	a.palanca(0);
	COMPROBAR(para(desde));

	// Gatillos: zoom proporcional.
	desde = ahoraCamara();
	a.gatillo(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 1);
	COMPROBAR(llega([&] { return camara->llego(Visca::zoom(1, 7), desde) >= 0; }, 600));
	a.gatillo(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0);
	a.gatillo(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 0.5);
	COMPROBAR(llega([&] { return camara->llego(Visca::zoom(-1, 3), desde) >= 0; }, 600));
	a.gatillo(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 0);
	COMPROBAR(llega([] { return !camara->moviendoAMano(); }, 500));

	// El ratón y el control: manda el último que empezó, y el otro no lo corta al soltar.
	a.palanca(1);
	esperar(120);
	p->ventana->camara().mover({-1});
	esperar(150);
	a.palanca(0);
	esperar(150);
	COMPROBAR(camara->moviendoAMano() && ultimoGiro() == Visca::mover(-1, 0, 12, 10));
	a.palanca(1);
	esperar(150);
	p->ventana->camara().mover({});
	esperar(150);
	COMPROBAR(camara->moviendoAMano() && ultimoGiro() == Visca::mover(1, 0, 24, 1));
	desde = ahoraCamara();
	a.palanca(0);
	COMPROBAR(para(desde));

	// La deriva dentro de la zona muerta no interviene: ni pausa nada ni mueve.
	int intervenciones = 0;
	const auto antes = p->ventana->camara().alIntervenir;
	p->ventana->camara().alIntervenir = [&](const QString &) { ++intervenciones; };
	a.palanca(0.09, -0.08);
	a.gatillo(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.05);
	COMPROBAR(nada() && intervenciones == 0);
	a.palanca(0.9);
	esperar(150);
	COMPROBAR(intervenciones > 0);
	a.palanca(0);
	a.gatillo(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0);
	esperar(150);
	p->ventana->camara().alIntervenir = antes;
}

void probarCortes(Mandito &a)
{
	const auto girando = [&] {
		a.palanca(0);
		// Tras un cuelgue se pide el centro durante «centroMs», más lo que tarda en leerse.
		esperar(Mando::Reparto::centroMs + 150);
		const qint64 desde = ahoraCamara();
		a.palanca(1);
		COMPROBAR(gira(desde));
	};
	// El hilo de lectura se cuelga.
	girando();
	qint64 desde = ahoraCamara();
	fuente->colgar(800);
	COMPROBAR(para(desde, ControlMando::sinDatosMs + 250));
	COMPROBAR(mando().problema().contains(u"dejó de responder"_s));
	esperar(700);
	COMPROBAR(nada()); // La palanca sigue inclinada: antes, el centro.

	// Un diálogo.
	girando();
	QDialog d(p->ventana.get());
	d.setAttribute(Qt::WA_ShowWithoutActivating);
	d.setModal(true);
	desde = ahoraCamara();
	d.show();
	COMPROBAR(para(desde));
	d.close();
	COMPROBAR(nada());

	// El PC se suspende.
	girando();
	desde = ahoraCamara();
	SendMessageW(HWND(p->ventana->winId()), WM_POWERBROADCAST, PBT_APMSUSPEND, 0);
	COMPROBAR(para(desde));
	a.palanca(0);
	asentar();

	// En Configuración no mueve.
	girando();
	desde = ahoraCamara();
	p->ventana->abrirConfiguracion(u"mando"_s);
	COMPROBAR(para(desde) && nada());
	a.palanca(0);
	p->ventana->cerrarConfiguracion();
	esperar(100);
}

void probarVarios(Mandito &a)
{
	// El mismo control dos veces (el de verdad y uno virtual): no se suma ni se pelea.
	Mandito b("Copia del control", 2);
	asentar();
	qint64 desde = ahoraCamara();
	a.palanca(1);
	b.palanca(1);
	COMPROBAR(gira(desde));
	esperar(200);
	COMPROBAR(ultimoGiro() == Visca::mover(1, 0, 24, 1) && camara->cuantos(ultimoGiro(), desde) <= 2);
	desde = ahoraCamara();
	a.palanca(0);
	b.palanca(0);
	COMPROBAR(para(desde));
	// El otro, solo: pasa a mandar.
	esperar(Mando::Reparto::relevoMs + 60);
	desde = ahoraCamara();
	b.palanca(-1);
	COMPROBAR(gira(desde) && mando().mandoActual()->nombre == u"Copia del control"_s);
	// Se desconecta girando.
	desde = ahoraCamara();
	b.desconectar();
	COMPROBAR(para(desde));
	// Elegido: los demás no mandan.
	Mandito c("Tercero", 3);
	asentar();
	const QString claveA = mando().foto().mandos.first().clave;
	ponerMando([&](Mando::Ajustes &x) { x.elegido = claveA; });
	asentar();
	c.palanca(1);
	COMPROBAR(nada());
	c.palanca(0);
	ponerMando([](Mando::Ajustes &x) { x.elegido.clear(); });
	asentar();
}

void probarBotones(Mandito &a)
{
	qint64 desde = ahoraCamara();
	a.toque(SDL_GAMEPAD_BUTTON_EAST);
	COMPROBAR(llega([&] { return camara->llego(Visca::recordarMemoria(1), desde) >= 0; }, 1000));
	// Una acción asignada por el operador, aprendida con el botón.
	int aprendido = -1;
	mando().aprender([&](int b) { aprendido = b; });
	a.toque(SDL_GAMEPAD_BUTTON_NORTH);
	COMPROBAR(aprendido == Mando::Norte);
	ponerMando([](Mando::Ajustes &x) { x.asignar(Mando::Norte, u"negro:youtube"_s); });
	asentar();
	a.toque(SDL_GAMEPAD_BUTTON_NORTH);
	COMPROBAR(p->ventana->sesion().enNegro(YT));
	a.toque(SDL_GAMEPAD_BUTTON_NORTH);
	COMPROBAR(!p->ventana->sesion().enNegro(YT));
}

struct Camaras {
	QUuid ptz, general, otra;
	// Una cámara que no está y una composición con ella de PTZ.
	QUuid muda, compuesta;
};

void probarAlternar(Mandito &a, const Camaras &e, Motor &motor)
{
	Sesion &s = p->ventana->sesion();
	const auto es = [&](const QUuid &yt, const QUuid &sala, const QUuid &previo, int linea) {
		const bool bien = s.alAire(YT) == yt && s.alAire(SALA) == sala && s.previo() == previo;
		comprobar(bien, "YouTube, sala y previo", __FILE__, linea);
	};
	const auto r1 = [&] { a.toque(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER); };
	const auto l1 = [&] { a.toque(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER); };

	// Con el Previo vacío, L1 no hace nada y lo dice.
	s.lanzar(e.ptz, {YT});
	COMPROBAR(s.previo().isNull());
	l1();
	COMPROBAR(s.alAire(YT) == e.ptz && s.previo().isNull());

	for (const bool sigue : {true, false}) {
		s.lanzar(e.otra, {SALA});
		s.seguirYouTube(SALA, sigue);
		s.lanzar(e.ptz, {YT});
		s.ponerEnPrevio(e.otra);
		const auto sala = [&](const QUuid &yt) { return sigue ? yt : e.otra; };
		es(e.ptz, sala(e.ptz), e.otra, __LINE__);
		// R1, L1, R1.
		r1();
		es(e.general, sala(e.general), e.otra, __LINE__);
		l1();
		es(e.otra, e.otra, e.general, __LINE__);
		r1(); // Al aire hay otra cosa: nada.
		es(e.otra, e.otra, e.general, __LINE__);
		// L1, R1, L1.
		l1();
		es(e.general, sala(e.general), e.otra, __LINE__);
		r1(); // La general, sin venir del botón: pone la PTZ.
		es(e.ptz, sala(e.ptz), e.otra, __LINE__);
		l1();
		es(e.otra, e.otra, e.ptz, __LINE__);
		l1();
		es(e.ptz, sala(e.ptz), e.otra, __LINE__);
	}
	// Dos toques muy juntos cuentan uno; mantener no repite.
	s.seguirYouTube(SALA, true);
	s.lanzar(e.ptz, {YT});
	a.toque(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, 40);
	a.toque(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
	COMPROBAR(s.alAire(YT) == e.general);
	a.toque(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 40);
	a.toque(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
	COMPROBAR(s.alAire(YT) == e.otra && s.previo() == e.general);
	a.boton(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true);
	esperar(450);
	a.boton(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, false);
	esperar(220);
	COMPROBAR(s.alAire(YT) == e.general && s.previo() == e.otra);
	// Mover nada más pulsar: la PTZ no empieza mientras está en pantalla.
	s.lanzar(e.ptz, {YT});
	COMPROBAR(sale(motor, rojo));
	esperar(100);
	const qint64 desde = ahoraCamara();
	a.boton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true);
	a.palanca(1);
	COMPROBAR(llega([&] { return s.alAire(YT) == e.general; }, 500));
	const qint64 cambio = ahoraCamara();
	COMPROBAR(gira(desde));
	const qint64 primero = camara->llego(Visca::mover(1, 0, 24, 1), desde);
	std::printf("la PTZ empezó a girar %lld ms después de poner la general\n", (long long)(primero - cambio));
	COMPROBAR(primero - cambio >= ControlPtz::cambioMs - 40);
	COMPROBAR(color(motor.capturar(YT), verde));
	a.boton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, false);
	a.palanca(0);
	esperar(300);
	// Y de vuelta, con fundido.
	r1();
	COMPROBAR(s.alAire(YT) == e.ptz && sale(motor, rojo));

	// Cuenta como mano del operador, y solo si de verdad cambia algo.
	int intervenciones = 0;
	const auto antes = p->ventana->camara().alIntervenir;
	p->ventana->camara().alIntervenir = [&](const QString &) { ++intervenciones; };
	r1();
	r1();
	COMPROBAR(intervenciones == 2 && s.alAire(YT) == e.ptz);
	s.lanzar(e.otra, {YT});
	r1();
	COMPROBAR(intervenciones == 2 && s.alAire(YT) == e.otra);
	p->ventana->camara().alIntervenir = antes;

	// Sin saber cuál es la general, o si no da imagen: nada.
	s.lanzar(e.ptz, {YT});
	for (const QUuid &general : {QUuid(), e.muda}) {
		p->ventana->ponerCamaras(e.ptz, general);
		r1();
		COMPROBAR(s.alAire(YT) == e.ptz);
	}
	// La PTZ dentro de una composición: pone la general; sin imagen de la PTZ, no vuelve.
	p->ventana->ponerCamaras(e.muda, e.general);
	s.lanzar(e.compuesta, {YT});
	r1();
	COMPROBAR(s.alAire(YT) == e.general);
	r1();
	COMPROBAR(s.alAire(YT) == e.general);
	p->ventana->ponerCamaras(e.ptz, e.general);
	s.lanzar(e.ptz, {YT});
}

void probarDesconocidoYReconectar(Motor &)
{
	auto raro = std::make_unique<Mandito>("Control raro", 9, false);
	esperar(200);
	const MandoConectado *m = nullptr;
	for (const MandoConectado &x : mando().foto().mandos)
		if (x.nombre == u"Control raro"_s)
			m = &x;
	COMPROBAR(m && !m->reconocido);
	if (!m)
		return;
	const QString guid = m->guid;
	const auto crudo = [&] {
		esperar(80);
		for (const MandoConectado &x : mando().foto().mandos)
			if (x.guid == guid)
				return x.crudo;
		return Mando::Crudo();
	};
	Mando::Ensenanza n;
	const Mando::Crudo reposo = crudo();
	n.empezar(reposo);
	for (int eje = 0; eje < 2; ++eje) {
		raro->eje(eje + 2, 1);
		n.mirar(crudo(), relojMandos());
		raro->eje(eje + 2, 0);
		n.mirar(crudo(), relojMandos());
	}
	COMPROBAR(n.ensenadas() == 2);
	const QString asignacion = n.asignacion(guid, u"Control raro"_s);
	ponerMando([&](Mando::Ajustes &x) { x.ensenados.insert(guid, asignacion); });
	asentar();
	qint64 desde = ahoraCamara();
	raro->eje(2, 1);
	COMPROBAR(gira(desde));
	desde = ahoraCamara();
	raro->eje(2, 0);
	COMPROBAR(para(desde));
	// Desconectar y volver: sigue con lo enseñado.
	raro.reset();
	esperar(200);
	raro = std::make_unique<Mandito>("Control raro", 9, false);
	asentar();
	desde = ahoraCamara();
	raro->eje(2, -1);
	COMPROBAR(gira(desde));
	raro->eje(2, 0);
	esperar(150);
}

void capturas(Mandito &a)
{
	if (qEnvironmentVariableIsEmpty("CAPTURAS"))
		return;
	a.palanca(0.7, -0.5);
	a.gatillo(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.6);
	a.boton(SDL_GAMEPAD_BUTTON_SOUTH, true);
	for (const QSize tamano : {QSize(1366, 768), QSize(1440, 900)}) {
		const QByteArray s = "_" + QByteArray::number(tamano.width());
		p->ventana->resize(tamano);
		p->ventana->abrirConfiguracion(u"mando"_s);
		foto(p->ventana.get(), "mando_ajustes" + s);
		for (QScrollArea *area : p->ventana->findChildren<QScrollArea *>())
			if (area->isVisible() && area->widget()->findChild<QWidget *>(u"dibujoMando"_s))
				area->verticalScrollBar()->setValue(area->verticalScrollBar()->maximum() / 3);
		foto(p->ventana.get(), "mando_ajustes_abajo" + s);
		p->ventana->cerrarConfiguracion();
		p->ventana->abrirCamara();
		foto(p->ventana.get(), "mando_camara" + s);
		p->ventana->cerrarCamara();
		foto(p->ventana.get(), "mando_principal" + s);
	}
	p->alDialogo([](QDialog *d) {
		d->findChild<QPushButton *>(u"ensenarEmpezar"_s)->click();
		foto(d, "mando_ensenar");
	});
	p->ventana->abrirConfiguracion(u"mando"_s);
	p->ventana->findChild<QPushButton *>(u"ensenarMando"_s)->click();
	p->ventana->cerrarConfiguracion();
	a.palanca(0);
	a.gatillo(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0);
	a.boton(SDL_GAMEPAD_BUTTON_SOUTH, false);
	asentar();
}

} // namespace

int main(int argc, char *argv[])
{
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
		std::this_thread::sleep_for(std::chrono::seconds(100));
		std::printf("La prueba no termina; la última comprobación fue la de la línea %d\n", ultimaLinea.load());
		std::_Exit(4);
	}).detach();

	QTemporaryDir temporal;
	const QString base = temporal.path();
	QString motivo;
	std::unique_ptr<Motor> motor = Motor::iniciar({base + u"/motor"_s, false}, &motivo);
	if (!motor) {
		std::printf("No arranca el motor: %s\n", qPrintable(motivo));
		return 1;
	}
	{
		CamaraFalsa falsa;
		camara = &falsa;
		Programa programa(*motor, base + u"/configuracion"_s);
		p = &programa;
		motor->ponerTransicion(YT, Transicion::Corte);
		motor->ponerTransicion(SALA, Transicion::Corte);
		Proyecto proyecto;
		Camaras e{proyecto.agregar(entrada(u"PTZ"_s, TipoContenido::Imagen, pintar(base + u"/r.png"_s, rojo))),
				  proyecto.agregar(entrada(u"General"_s, TipoContenido::Imagen, pintar(base + u"/v.png"_s, verde))),
				  proyecto.agregar(entrada(u"Otra"_s, TipoContenido::Imagen, pintar(base + u"/a.png"_s, azul)))};
		e.muda = proyecto.agregar(entrada(u"Muda"_s, TipoContenido::Camara, u"no-existe"_s));
		Entrada comp = entrada(u"Compuesta"_s, TipoContenido::Composicion);
		comp.piezas = {{{}, u"PTZ"_s, {TipoContenido::Camara, u"no-existe"_s}, {0, 0, 960, 540}}};
		e.compuesta = proyecto.agregar(comp);
		proyecto.ponerCamaraPtz(e.ptz);
		proyecto.ponerCamaraGeneral(e.general);
		p->ventana->usarSinGuardar(proyecto, u"Control"_s);
		Configuracion c = p->ventana->configuracion();
		c.ptzIp = u"127.0.0.1"_s;
		c.ptzPuerto = falsa.puerto();
		c.ptzTipo = u"udp"_s;
		c.ptzWebcam = false;
		c.ptzPosiciones = {{u"0"_s, u"Púlpito"_s}, {u"1"_s, u"Coro"_s}};
		COMPROBAR(p->ventana->aplicarConfiguracion(c, {}).isEmpty());
		p->ventana->resize(1440, 900);

		// Sin la biblioteca: se dice y nada más.
		{
			FuenteSdl::Opciones sin;
			sin.dll = base + u"/no-hay/SDL3.dll"_s;
			FuenteSdl rota(sin);
			COMPROBAR(llega([&] { return !rota.foto().error.isEmpty(); }));
			COMPROBAR(rota.foto().mandos.isEmpty());
		}
		FuenteSdl::Opciones solo;
		solo.soloVirtuales = true;
		auto nueva = std::make_unique<FuenteSdl>(solo);
		fuente = nueva.get();
		p->ventana->iniciarMando(std::move(nueva));
		COMPROBAR(llega([] { return mando().foto().listo; }, 5000));
		COMPROBAR(mando().foto().error.isEmpty() && mando().foto().mandos.isEmpty() && mando().texto().isEmpty());
		// Sin control, la lista de preparación no lo nombra.
		COMPROBAR(!p->ventana->controlDeJuego());

		// Se conecta después de abrir y con la palanca ya inclinada.
		auto a = std::make_unique<Mandito>("Control de prueba");
		a->palanca(1);
		COMPROBAR(nada(550));
		a->palanca(0);
		asentar();

		const auto paso = p->ventana->controlDeJuego();
		COMPROBAR(paso && paso->bien && paso->detalle == u"Conectado: Control de prueba"_s);

		probarMovimiento(*a);
		probarCortes(*a);
		probarVarios(*a);
		probarBotones(*a);
		probarAlternar(*a, e, *motor);
		probarDesconocidoYReconectar(*motor);
		capturas(*a);

		// Otro programa delante, sin permiso para seguir.
		if (!QApplication::activeWindow()) {
			ponerMando([](Mando::Ajustes &x) { x.segundoPlano = false; });
			asentar();
			a->palanca(1);
			COMPROBAR(nada());
			a->palanca(0);
			ponerMando([](Mando::Ajustes &x) { x.segundoPlano = true; });
			asentar();
		}
		// Se cierra el programa girando.
		qint64 desde = ahoraCamara();
		a->palanca(1);
		COMPROBAR(gira(desde));
		desde = ahoraCamara();
		p->ventana.reset();
		COMPROBAR(para(desde, 600));
		a.reset();
	}
	motor.reset();
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
