// El seguimiento unido al programa, de punta a punta: la ventana de verdad, la cámara
// inventada en 127.0.0.1 y un ayudante sin detector al que se le dibuja la persona según
// hacia dónde mira la cámara. Abre ventanas: con lanzador.exe. Con una carpeta, guarda
// capturas. Nada sale de este PC.

#include "tipos_comun.h"

#include "camara_control.h"
#include "camara_falsa.h"
#include "culto_panel.h"
#include "ejemplo.h"
#include "guion.h"
#include "telefonos.h"
#include "teclado.h"
#include "telefono.h"

#include <QMouseEvent>
#include <QProcess>
#include <QTcpServer>

#include <deque>
#include <thread>

#define NOMINMAX
#include <windows.h>

namespace {

const QByteArray PARAR = Visca::detener();
const QString LOCAL = u"127.0.0.1"_s;
// Lo que abarca la imagen, en las unidades de la cámara falsa.
constexpr double abarca = 500, abarcaAlto = abarca * 9 / 16;

// La persona, en el mundo. La imagen la muestra donde quedaba hace «retrasoMs».
struct Escena {
	const CamaraFalsa &camara;
	double x = 0;
	bool visible = true;
	Guion::Orden guion = Guion::Ver;
	// Con lo que tardan en pedirse y analizarse los cuadros, unos 400 ms en total.
	int retrasoMs = 300;
	std::deque<std::pair<qint64, QPointF>> miradas;
	uchar grano = 0;

	// Dónde cae su centro en la imagen, mirando a «pan».
	double centro(double pan) const { return 0.5 + (x - pan) / abarca; }
	double centro() const { return centro(camara.pan()); }

	QImage cuadro()
	{
		const qint64 ahora = ahoraCamara();
		miradas.emplace_back(ahora, QPointF(camara.pan(), camara.tilt()));
		while (miradas.size() > 1 && miradas[1].first <= ahora - retrasoMs)
			miradas.pop_front();
		const QPointF mira = miradas.front().second;
		Guion g;
		g.orden = guion;
		const QRectF caja = QRectF(centro(mira.x()) - 0.1, 0.25 + mira.y() / abarcaAlto, 0.2, 0.6) &
							QRectF(0, 0, 1, 1);
		if (visible && caja.width() > 0.02 && caja.height() > 0.1)
			g.personas.append({1, caja, 0.9f, ropa(1)});
		QImage imagen(416, 234, QImage::Format_RGB32);
		imagen.fill(Qt::black);
		escribirGuion(imagen.scanLine(0), g);
		// Como el grano de una cámara: un cuadro repetido sería una imagen congelada.
		imagen.scanLine(3)[0] = ++grano;
		return imagen;
	}
};

template<class T> T *en(const QWidget *w, const QString &nombre)
{
	T *t = w->findChild<T *>(nombre);
	if (!t) {
		std::printf("No hay «%s»\n", qPrintable(nombre));
		std::_Exit(1);
	}
	return t;
}

struct Montaje {
	Programa &p;
	CamaraFalsa &camara;
	Escena escena{camara};
	QUuid ptz, general;

	QWidget *w() const { return p.ventana.get(); }
	QPushButton *b(const char *nombre) const { return en<QPushButton>(w(), QString::fromLatin1(nombre)); }
	ControlPtz &control() const { return p.ventana->camara(); }
	void configurar(const std::function<void(Configuracion &)> &f)
	{
		Configuracion c = p.ventana->configuracion();
		f(c);
		COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
		esperar(30);
	}
	Seguimiento::Ajustes ajustes() const { return Seguimiento::Ajustes::deJson(p.ventana->configuracion().seguimiento); }

	void preparar(const Proyecto &proyecto)
	{
		ControlSeguimiento &s = control().seguidorDeLaPagina();
		s.seguidor().ayudante().ponerPrograma(QCoreApplication::applicationDirPath() + u"/seguimiento_falso.exe"_s);
		s.cuadroDePrueba = [this](QImage &imagen) {
			imagen = escena.cuadro();
			return true;
		};
		p.ventana->usarSinGuardar(proyecto, u"Culto"_s);
		configurar([&](Configuracion &c) {
			c.ptzIp = LOCAL;
			c.ptzPuerto = camara.puerto();
			c.ptzTipo = u"udp"_s;
			Seguimiento::Ajustes a;
			a.zoomAutomatico = false;
			c.seguimiento = a.aJson();
		});
		COMPROBAR(llega([&] { return control().estado() == ConexionEstado::Conectada && control().posicion(); }, 5000));
	}

	// Clic sobre la persona en la imagen de la página.
	void elegirConClic()
	{
		auto *imagen = en<QWidget>(w(), u"ptzImagen"_s);
		ControlSeguimiento &s = control().seguidorDeLaPagina();
		COMPROBAR(llega([&] { return !s.seguidor().vista().personas.isEmpty(); }, 5000));
		if (s.seguidor().vista().personas.isEmpty())
			return;
		const QPointF punto = s.seguidor().vista().personas.first().caja.center();
		const double escala = std::min(imagen->width() / 1920.0, imagen->height() / 1080.0);
		const QPointF donde((imagen->width() - 1920 * escala) / 2 + punto.x() * 1920 * escala,
						 (imagen->height() - 1080 * escala) / 2 + punto.y() * 1080 * escala);
		QMouseEvent clic(QEvent::MouseButtonPress, donde, imagen->mapToGlobal(donde), Qt::LeftButton, Qt::LeftButton,
						 Qt::NoModifier);
		QApplication::sendEvent(imagen, &clic);
		COMPROBAR(control().seguimiento());
	}
	bool encuadrada() const
	{
		return std::abs(escena.centro() - 0.5) <= ajustes().mediaZona() + 0.03 && !camara.moviendoAMano();
	}
	// Cuántas veces cambió de sentido el giro pedido desde «desde».
	int vaivenes(qint64 desde) const
	{
		int n = 0, antes = 0;
		for (const CamaraFalsa::Recibido &r : camara.recibidos())
			if (r.t >= desde && r.visca.size() == 9 && r.visca.startsWith(QByteArray::fromHex("81010601"))) {
				const int sentido = r.visca.at(6) == 1 ? -1 : r.visca.at(6) == 2 ? 1 : 0;
				n += antes && sentido && sentido != antes;
				antes = sentido ? sentido : antes;
			}
		return n;
	}
	// La pone lejos y espera a que la cámara arranque hacia ella.
	void aMoverse(double cuanto = 200)
	{
		escena.x = camara.pan() + (escena.x > 0 ? -cuanto : cuanto);
		COMPROBAR(llega([&] { return camara.moviendoAMano(); }, 4000));
	}
	void seguir()
	{
		escena.x = camara.pan();
		escena.visible = true;
		control().seguimiento(true);
		COMPROBAR(control().seguimiento());
		if (!llega([&] { return control().situacionSeguimiento() == Seguimiento::Situacion::Siguiendo; }, 5000)) {
			std::printf("  situación: %s\n",
						qPrintable(Seguimiento::textoDe(control().situacionSeguimiento())));
			COMPROBAR(false);
		}
	}
};

Proyecto proyectoDe(Montaje &m, const QString &imagenRoja, const QString &imagenVerde)
{
	Proyecto proyecto;
	m.ptz = proyecto.agregar(entrada(u"PTZ"_s, TipoContenido::Imagen, imagenRoja));
	m.general = proyecto.agregar(entrada(u"General"_s, TipoContenido::Imagen, imagenVerde));
	proyecto.ponerCamaraPtz(m.ptz);
	proyecto.ponerCamaraGeneral(m.general);
	return proyecto;
}

void probarSeguir(Montaje &m)
{
	CamaraFalsa &c = m.camara;
	auto *indicador = m.b("siguiendo");
	COMPROBAR(indicador->isHidden());
	m.b("abrirCamara")->click();
	esperar(200);
	// La cámara informa la posición al revés: el sentido se aprende, no se supone.
	c.alReves = true;
	m.escena.x = 175;
	m.elegirConClic();
	const qint64 desde = ahoraCamara();
	COMPROBAR(llega([&] { return !indicador->isHidden(); }, 500));
	COMPROBAR(llega([&] { return m.encuadrada(); }, 9000));
	if (!m.encuadrada()) {
		std::printf("  moviendo %d, pan %.0f, tilt %.0f, x %.0f\n", int(c.moviendoAMano()), c.pan(), c.tilt(), m.escena.x);
		const auto todo = c.recibidos();
		for (qsizetype i = std::max<qsizetype>(0, todo.size() - 30); i < todo.size(); ++i)
			std::printf("  %lld %s\n", (long long)(todo[i].t - desde), todo[i].visca.toHex().constData());
	}
	esperar(1500);
	std::printf("con unos 400 ms de retraso: centro %.3f, %d vaivenes\n", m.escena.centro(), m.vaivenes(desde));
	COMPROBAR(m.encuadrada() && m.vaivenes(desde) == 0);
	COMPROBAR(m.ajustes().signoPan == -1 && m.ajustes().signoIp == LOCAL);
	// Ni el recuadro ni las líneas salen al aire.
	m.p.ventana->sesion().lanzar(m.ptz, {YT});
	for (const int x : {int(1920 * (m.escena.centro() - 0.1)) + 2, int(1920 * (0.5 - m.ajustes().mediaZona()))})
		COMPROBAR(sale(m.p.motor, rojo, 3000, x, 540));

	// Con la página cerrada sigue igual.
	m.b("ptzVolver")->click();
	const double antes = c.pan();
	m.escena.x -= 150;
	COMPROBAR(llega([&] { return m.encuadrada() && std::abs(c.pan() - antes) > 60; }, 9000));
	COMPROBAR(m.control().seguimiento() && !indicador->isHidden());
}

// Cualquier orden que no sea suya lo pausa.
void probarPausas(Montaje &m)
{
	CamaraFalsa &c = m.camara;
	ControlPtz &control = m.control();
	auto *indicador = m.b("siguiendo");
	const auto pausa = [&](const std::function<void()> &que) {
		m.seguir();
		que();
		const bool bien = !control.seguimiento() && llega([&] { return indicador->isHidden(); }, 300);
		COMPROBAR(bien);
		esperar(100);
	};
	pausa([&] { indicador->click(); });
	pausa([&] {
		control.mover({1});
		control.mover({});
	});
	pausa([&] { control.detener(); });
	pausa([&] { control.ir(0); });
	COMPROBAR(llega([&] { return !control.viajando(); }, 4000));
	pausa([&] { control.guardar(1, {}); });
	pausa([&] { control.fijarZoom(100); });
	// Soltar sin nada pulsado no es una orden.
	m.seguir();
	control.mover({});
	COMPROBAR(control.seguimiento());

	// El atajo pausa y reanuda; «Detener cámara» pausa.
	m.configurar([](Configuracion &x) {
		x.atajos = {};
		Atajos::poner(x.atajos, u"ptz:seguir"_s, {{u"Ctrl+2"_s, true}});
		Atajos::poner(x.atajos, u"ptz:detener"_s, {{u"Ctrl+0"_s, true}});
	});
	const auto atajo = [&](const char *teclas) {
		const int id = m.p.r.globales.key(QString::fromLatin1(teclas), -1);
		COMPROBAR(id >= 0);
		m.p.ventana->teclado().pulsadoGlobal(id);
		esperar(60);
	};
	atajo("Ctrl+2");
	COMPROBAR(!control.seguimiento());
	atajo("Ctrl+2");
	COMPROBAR(control.seguimiento());
	atajo("Ctrl+0");
	COMPROBAR(!control.seguimiento());

	// Otra dirección de cámara.
	CamaraFalsa otra;
	m.seguir();
	m.configurar([&](Configuracion &x) { x.ptzPuerto = otra.puerto(); });
	COMPROBAR(!control.seguimiento());
	esperar(500);
	COMPROBAR(otra.movimientos() == 0);
	m.configurar([&](Configuracion &x) { x.ptzPuerto = c.puerto(); });
	COMPROBAR(llega([&] { return control.estado() == ConexionEstado::Conectada; }));
}

// El tope de 500 ms vale también para lo que mueve el seguimiento.
void probarParadas(Montaje &m)
{
	CamaraFalsa &c = m.camara;
	// La ventana se cuelga.
	m.seguir();
	m.aMoverse();
	qint64 desde = ahoraCamara();
	QThread::msleep(1100);
	qint64 parada = c.llego(PARAR, desde);
	std::printf("siguiendo, con la ventana colgada se paró a los %lld ms\n", (long long)(parada - desde));
	COMPROBAR(parada >= 0 && parada - desde <= 800 && !c.moviendoAMano());

	// El ayudante muere.
	m.control().seguimiento(false);
	m.seguir();
	m.aMoverse();
	m.escena.guion = Guion::Morir;
	desde = ahoraCamara();
	COMPROBAR(llega([&] { return !c.moviendoAMano(); }, 1500));
	std::printf("muerto el ayudante, se paró a los %lld ms\n", (long long)(ahoraCamara() - desde));
	m.escena.guion = Guion::Ver;
	m.control().seguimiento(false);
}

// Perdida la persona con la PTZ al aire: a la posición, con la general mientras va.
void probarPerdida(Montaje &m)
{
	CamaraFalsa &c = m.camara;
	Sesion &s = m.p.ventana->sesion();
	m.configurar([&](Configuracion &x) {
		x.ptzPosiciones = {{u"0"_s, u"Púlpito"_s}};
		x.ptzWebcam = true;
		Seguimiento::Ajustes a = Seguimiento::Ajustes::deJson(x.seguimiento);
		a.alPerder = Seguimiento::AlPerder::Volver;
		a.posicionAlPerder = 0;
		x.seguimiento = a.aJson();
	});
	c.viajeMs = 1500;
	s.lanzar(m.ptz, {YT});
	m.seguir();
	const qint64 desde = ahoraCamara();
	m.escena.visible = false;
	COMPROBAR(llega([&] { return c.llego(Visca::recordarMemoria(0), desde) >= 0; }, 8000));
	COMPROBAR(s.alAire(YT) == m.general && m.control().seguimiento());
	COMPROBAR(llega([&] { return !m.control().viajando(); }, 6000));
	COMPROBAR(llega([&] { return s.alAire(YT) == m.ptz; }, 1000));
	m.control().seguimiento(false);
}

// El operador manda más que una automatización, y esta más que el seguimiento.
void probarAutomatizaciones(Montaje &m)
{
	CamaraFalsa &c = m.camara;
	ControlPtz &control = m.control();
	PanelCulto &culto = m.p.ventana->culto();
	m.configurar([](Configuracion &x) {
		x.ptzPosiciones = {{u"0"_s, u"Púlpito"_s}};
		x.ptzWebcam = false;
		Seguimiento::Ajustes a = Seguimiento::Ajustes::deJson(x.seguimiento);
		a.alPerder = Seguimiento::AlPerder::Quieta;
		x.seguimiento = a.aJson();
	});
	c.viajeMs = 800;
	const auto paso = [](TipoPaso tipo, const QString &texto = {}, int ms = 0, bool activar = true) {
		Paso p;
		p.tipo = tipo;
		p.texto = texto;
		p.ms = ms;
		p.activar = activar;
		return p;
	};
	const auto ejecutar = [&](const QList<Paso> &pasos) {
		const Automatizacion a{QUuid::createUuid(), u"Prueba"_s, 0, pasos};
		culto.cambiarCulto(u"Automatización"_s, [&](Culto &x) { x.automatizaciones = {a}; });
		culto.ejecutar(a.id);
		esperar(60);
	};
	const auto termina = [&] { return llega([&] { return !culto.corriendo(); }, 8000); };

	// Posición y después seguimiento.
	m.seguir();
	qint64 desde = ahoraCamara();
	ejecutar({paso(TipoPaso::Ptz, u"Púlpito"_s), paso(TipoPaso::EsperarCamara), paso(TipoPaso::Seguimiento)});
	COMPROBAR(culto.corriendo() && !control.seguimiento());
	COMPROBAR(c.llego(Visca::recordarMemoria(0), desde) >= 0);
	COMPROBAR(termina() && control.seguimiento());

	// Mover a mano durante el seguimiento que puso la automatización: se detienen los dos.
	control.seguimiento(false);
	ejecutar({paso(TipoPaso::Seguimiento), paso(TipoPaso::Esperar, {}, 5000)});
	COMPROBAR(culto.corriendo() && control.seguimiento());
	control.mover({1});
	control.mover({});
	COMPROBAR(!culto.corriendo() && !control.seguimiento());
	COMPROBAR(culto.avisoVisible().contains(u"se movió la cámara a mano"_s));

	// Pedir el seguimiento a mano también es tomar la cámara.
	ejecutar({paso(TipoPaso::Ptz, u"Púlpito"_s), paso(TipoPaso::Esperar, {}, 5000)});
	COMPROBAR(culto.corriendo());
	control.seguimiento(true);
	COMPROBAR(!culto.corriendo() && control.seguimiento());
	COMPROBAR(culto.avisoVisible().contains(u"se activó el seguimiento"_s));
	// Cada manera de tomarla se dice con sus palabras.
	const std::pair<QString, std::function<void()>> maneras[] = {
		{u"se llamó una posición"_s, [&] { control.ir(0); }},
		{u"se detuvo la cámara"_s, [&] { control.detener(); }}};
	for (const auto &[motivo, hacer] : maneras) {
		ejecutar({paso(TipoPaso::Seguimiento), paso(TipoPaso::Esperar, {}, 5000)});
		COMPROBAR(culto.corriendo());
		hacer();
		COMPROBAR(!culto.corriendo() && culto.avisoVisible().contains(motivo));
	}
	COMPROBAR(llega([&] { return !control.viajando(); }, 4000));

	// Una que no usa la cámara no lo para, ni él a ella.
	m.seguir();
	ejecutar({paso(TipoPaso::Esperar, {}, 5000)});
	COMPROBAR(culto.corriendo() && control.seguimiento());
	m.aMoverse();
	COMPROBAR(culto.corriendo());
	COMPROBAR(termina() && control.seguimiento());

	// El paso de pausarlo.
	ejecutar({paso(TipoPaso::Seguimiento, {}, 0, false)});
	COMPROBAR(termina() && !control.seguimiento());

	// Sin cámara, el paso falla y no queda siguiendo.
	m.configurar([](Configuracion &x) { x.ptzIp.clear(); });
	ejecutar({paso(TipoPaso::Seguimiento), paso(TipoPaso::Esperar, {}, 5000)});
	COMPROBAR(!culto.corriendo() && !control.seguimiento());
	m.configurar([](Configuracion &x) { x.ptzIp = LOCAL; });
	COMPROBAR(llega([&] { return control.estado() == ConexionEstado::Conectada; }));
}

// El botón del seguimiento en el teléfono, de punta a punta.
void probarTelefono(Montaje &m, const QString &base)
{
	Ventana &v = *m.p.ventana;
	ControlPtz &control = m.control();
	Telefonos &t = v.telefonos();
	v.dialogos.redes = [] { return QList<Red>{{u"Red de ensayo"_s, QHostAddress(QHostAddress::LocalHost)}}; };
	QTcpServer libre;
	COMPROBAR(libre.listen(QHostAddress::LocalHost, 0));
	t.ponerPuerto(libre.serverPort());
	libre.close();
	COMPROBAR(t.ponerClaves(u"ayuda-ensayo-1"_s, u"opera-ensayo-2"_s).isEmpty());
	const QString encendido = t.encender();
	COMPROBAR(encendido.isEmpty());
	Telefono operador{t.servidor().puerto()};
	COMPROBAR(operador.entrar(u"opera-ensayo-2"_s, "Beto"));
	const auto pausado = [&] {
		return operador.pedir("GET", "/api/estado")[u"camara"_s].toObject()[u"seguimientoPausado"_s];
	};
	const auto pedir = [&](bool pausar) {
		return operador.orden("seguimiento.pausar", {{u"pausar"_s, pausar}});
	};
	// El motivo llega al teléfono y no queda siguiendo.
	const auto falla = [&](const QString &motivo) {
		const QJsonObject r = pedir(false);
		const QString mensaje = r[u"mensaje"_s].toString();
		if (!mensaje.contains(motivo))
			std::printf("  contestó: %s\n", qPrintable(mensaje));
		COMPROBAR(!r[u"bien"_s].toBool() && mensaje.contains(motivo) && !control.seguimiento());
	};

	control.seguimiento(false);
	COMPROBAR(pausado() == QJsonValue(true));
	m.escena.x = m.camara.pan();
	COMPROBAR(pedir(false)[u"bien"_s].toBool() && control.seguimiento());
	COMPROBAR(pausado() == QJsonValue(false));
	COMPROBAR(pedir(true)[u"bien"_s].toBool() && !control.seguimiento());

	// Con una automatización usando la cámara.
	PanelCulto &culto = v.culto();
	Paso mueve, espera;
	mueve.tipo = TipoPaso::Ptz;
	mueve.texto = u"Púlpito"_s;
	espera.ms = 8000;
	const Automatizacion a{QUuid::createUuid(), u"Ocupada"_s, 0, {mueve, espera}};
	culto.cambiarCulto(u"Automatización"_s, [&](Culto &x) { x.automatizaciones = {a}; });
	culto.ejecutar(a.id);
	esperar(100);
	COMPROBAR(culto.corriendo());
	falla(u"automatización"_s);
	COMPROBAR(culto.corriendo());
	culto.detener();

	// Sin el modelo, sin el ayudante, sin entrada PTZ y sin cámara.
	Seguimiento::Ayudante &ayudante = control.seguidorDeLaPagina().seguidor().ayudante();
	const QString falso = ayudante.programa();
	QDir().mkpath(base + u"/sin-modelo"_s);
	QFile vacio(base + u"/sin-modelo/seguimiento.exe"_s);
	COMPROBAR(vacio.open(QIODevice::WriteOnly));
	vacio.close();
	ayudante.ponerPrograma(vacio.fileName());
	falla(u"modelo"_s);
	ayudante.ponerPrograma(base + u"/no-existe.exe"_s);
	falla(u"instalado"_s);
	ayudante.ponerPrograma(falso);
	const QUuid ptz = m.p.proyecto().camaraPtz(), general = m.p.proyecto().camaraGeneral();
	v.ponerCamaras({}, general);
	falla(u"entrada"_s);
	v.ponerCamaras(ptz, general);
	m.configurar([](Configuracion &x) { x.ptzIp.clear(); });
	falla(u"configurada"_s);
	m.configurar([](Configuracion &x) { x.ptzIp = LOCAL; });
	t.apagar();
}

void retratar(Montaje &m, const QString &base)
{
	if (qEnvironmentVariable("CAPTURAS").isEmpty())
		return;
	Proyecto ejemplo = crearEjemplo(base + u"/ejemplo"_s);
	for (const Entrada &x : ejemplo.entradas()) {
		if (x.nombre.contains(u"PTZ"_s) && x.contenido.tipo != TipoContenido::Composicion)
			ejemplo.ponerCamaraPtz(x.id);
		if (x.nombre.contains(u"general"_s, Qt::CaseInsensitive) && x.contenido.tipo != TipoContenido::Composicion)
			ejemplo.ponerCamaraGeneral(x.id);
	}
	m.p.ventana->usarSinGuardar(ejemplo, u"Culto del sábado"_s);
	m.configurar([](Configuracion &x) {
		x.ptzPosiciones = {{u"0"_s, u"Púlpito"_s}, {u"1"_s, u"Músicos"_s}, {u"2"_s, u"Centro"_s},
						   {u"3"_s, u"Bautisterio"_s}};
		x.ptzVelocidad = 12;
	});
	for (const QSize &tamano : {QSize(1366, 768), QSize(1440, 900)}) {
		const QByteArray medida = u"%1x%2"_s.arg(tamano.width()).arg(tamano.height()).toLatin1();
		m.p.ventana->resize(tamano);
		m.seguir();
		foto(m.p.ventana.get(), ("principal-siguiendo-" + medida).constData());
		m.b("abrirCamara")->click();
		esperar(400);
		foto(m.p.ventana.get(), ("camara-" + medida).constData());
		m.b("ptzVolver")->click();
		m.control().seguimiento(false);
		COMPROBAR(m.p.ventana->width() == tamano.width());
	}
}

// El proceso que hace de programa, sigue y muere de golpe: «--hijo <puerto> <carpeta>».
int hijo(const QString &puerto, const QString &base)
{
	QString motivo;
	std::unique_ptr<Motor> motor = Motor::iniciar({base + u"/motor"_s, false}, &motivo);
	if (!motor)
		return 1;
	CamaraFalsa noSeUsa;
	Programa p(*motor, base + u"/configuracion"_s);
	Montaje m{p, noSeUsa};
	Proyecto proyecto = proyectoDe(m, pintar(base + u"/roja.png"_s, rojo), pintar(base + u"/verde.png"_s, verde));
	ControlSeguimiento &s = p.ventana->camara().seguidorDeLaPagina();
	s.seguidor().ayudante().ponerPrograma(QCoreApplication::applicationDirPath() + u"/seguimiento_falso.exe"_s);
	// La cámara es del padre, así que la persona se queda siempre a un lado.
	s.cuadroDePrueba = [grano = uchar(0)](QImage &imagen) mutable {
		Guion g;
		g.personas.append({1, QRectF(0.75, 0.25, 0.2, 0.6), 0.9f, ropa(1)});
		imagen = QImage(416, 234, QImage::Format_RGB32);
		imagen.fill(Qt::black);
		escribirGuion(imagen.scanLine(0), g);
		imagen.scanLine(3)[0] = ++grano;
		return true;
	};
	p.ventana->usarSinGuardar(proyecto, u"Culto"_s);
	m.configurar([&](Configuracion &c) {
		c.ptzIp = LOCAL;
		c.ptzPuerto = puerto.toInt();
		c.ptzTipo = u"udp"_s;
	});
	ControlPtz &control = p.ventana->camara();
	if (!llega([&] { return control.estado() == ConexionEstado::Conectada; }, 5000))
		return 1;
	control.seguimiento(true);
	std::printf("sigue\n");
	std::fflush(stdout);
	// El padre avisa cuando ve moverse la cámara.
	char linea[8];
	std::thread lector([&] {
		if (std::fgets(linea, sizeof(linea), stdin)) {
			std::printf("muere %lld\n", (long long)ahoraCamara());
			std::fflush(stdout);
			TerminateProcess(GetCurrentProcess(), 7);
		}
	});
	esperar(15000);
	TerminateProcess(GetCurrentProcess(), 1);
	lector.join();
	return 1;
}

void probarMuerte(const QString &base)
{
	CamaraFalsa c;
	QProcess p;
	p.start(QCoreApplication::applicationFilePath(), {u"--hijo"_s, QString::number(c.puerto()), base + u"/hijo"_s});
	COMPROBAR(llega([&] { return c.moviendoAMano(); }, 20000));
	p.write("ya\n");
	COMPROBAR(p.waitForFinished(8000) && p.exitCode() == 7);
	const QByteArray salida = p.readAllStandardOutput();
	const qsizetype i = salida.indexOf("muere ");
	const qint64 muerte = i < 0 ? 0 : salida.mid(i + 6).split('\n').first().trimmed().toLongLong();
	COMPROBAR(muerte > 0);
	COMPROBAR(llega([&] { return c.llego(PARAR, muerte) >= 0 && !c.moviendoAMano(); }, 2000));
	const qint64 tardo = c.llego(PARAR, muerte) - muerte;
	std::printf("muerto el programa mientras seguía, la cámara paró a los %lld ms\n", (long long)tardo);
	COMPROBAR(tardo >= 0 && tardo < 1000);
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
	const QStringList args = aplicacion.arguments();
	if (args.size() == 4 && args[1] == u"--hijo"_s)
		return hijo(args[2], args[3]);
	if (args.size() > 1)
		qputenv("CAPTURAS", args[1].toUtf8());

	std::thread([] {
		std::this_thread::sleep_for(std::chrono::seconds(100));
		std::printf("La prueba no termina; la última comprobación fue la de la línea %d\n", ultimaLinea.load());
		std::_Exit(4);
	}).detach();

	QTemporaryDir temporal;
	const QString base = temporal.path();
	QDir().mkpath(base + u"/hijo"_s);
	probarMuerte(base);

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
		p.ventana->resize(1440, 900);
		Montaje m{p, camara};
		m.preparar(proyectoDe(m, pintar(base + u"/roja.png"_s, rojo), pintar(base + u"/verde.png"_s, verde)));
		probarSeguir(m);
		probarPausas(m);
		probarParadas(m);
		probarPerdida(m);
		probarAutomatizaciones(m);
		probarTelefono(m, base);
		retratar(m, base);
	}
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
