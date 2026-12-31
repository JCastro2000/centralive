// La salida de retorno y la sala en una ventana para ClickShare, con la ventana de verdad.
// El «segundo monitor» es la pantalla del escritorio oculto presentada como si no fuera la
// principal (SalidaSala::simuladas).

#include "comun.h"
#include "programa.h"
#include "tipos_comun.h"

#include "asistente.h"
#include "atajos.h"
#include "captura.h"
#include "escritorio.h"
#include "patente.h"
#include "preparacion.h"
#include "sala.h"
#include "telefonos.h"

#include <QKeyEvent>
#include <QRadioButton>

#include <windows.h>
#include <pdh.h>

#include <chrono>
#include <thread>

namespace {

const QUuid RE = Salidas::retorno;

template<class T> T *en(QWidget *w, const char *nombre)
{
	T *t = w->findChild<T *>(QString::fromLatin1(nombre));
	if (!t) {
		std::printf("No hay «%s»\n", nombre);
		std::fflush(stdout);
		std::_Exit(1);
	}
	return t;
}

void tecla(QWidget *donde, Qt::Key k)
{
	QKeyEvent e(QEvent::KeyPress, k, Qt::NoModifier);
	QApplication::sendEvent(donde, &e);
	esperar(40);
}

// Espera a que la salida enseñe ese color.
bool ve(Motor &motor, const QUuid &salida, const QColor &quiero, int ms = 4000)
{
	return llega([&] { return color(motor.capturar(salida), quiero); }, ms);
}

bool iguales(Motor &motor)
{
	return llega([&] {
		const QImage a = motor.capturar(SALA), b = motor.capturar(RE);
		return !a.isNull() && a == b;
	});
}

HWND asa(QWidget *w)
{
	return reinterpret_cast<HWND>(w->winId());
}

// Verdadero si «arriba» está por encima de «abajo».
bool encima(HWND arriba, HWND abajo)
{
	for (HWND h = GetWindow(abajo, GW_HWNDPREV); h; h = GetWindow(h, GW_HWNDPREV))
		if (h == arriba)
			return true;
	return false;
}

// Lo que capturaría otro programa de esa ventana.
bool captura(QWidget *w, const QColor &quiero, int ms = 4000)
{
	return llega([&] { return color(imagenDeVentana(w), quiero); }, ms);
}

QFrame *fila(Programa &p, const char *clave)
{
	for (QFrame *f : p.ventana->findChildren<QFrame *>(u"paso"_s))
		if (f->property("clave").toString() == QLatin1StringView(clave))
			return f;
	return nullptr;
}

struct Medios {
	QString rojo, verde, azul, video;
};

void probarSalidaRetorno(Motor &motor, const Medios &m, const QString &base)
{
	const QString principal = SalidaSala::identificador(QGuiApplication::primaryScreen());
	static bool conectado = true;
	SalidaSala::simuladas = [principal] {
		QList<PantallaDisponible> lista;
		if (conectado)
			lista.append({principal, false});
		return lista;
	};
	Programa p(motor, base + u"/retorno"_s);
	motor.ponerTransicion(YT, Transicion::Corte);
	motor.ponerTransicion(SALA, Transicion::Corte);
	p.ventana->dialogos.monitores = [principal] {
		return QList<MonitorDelPc>{{u"monitor-operador"_s, u"Operador"_s, true}, {principal, u"Escenario"_s, false}};
	};
	p.soltar({QUrl::fromLocalFile(m.rojo), QUrl::fromLocalFile(m.verde), QUrl::fromLocalFile(m.azul),
			  QUrl::fromLocalFile(m.video)});
	Sesion &s = p.ventana->sesion();
	const QUuid r = p.id(u"rojo"_s), v = p.id(u"verde"_s), a = p.id(u"azul"_s), video = p.id(u"video"_s);

	// Apagado, la pantalla queda como siempre.
	QFrame *franja = en<QFrame>(p.ventana.get(), "franjaRetorno");
	COMPROBAR(!p.ventana->retornoActivo() && !franja->isVisible());
	COMPROBAR(s.lanzar(r, AMBAS) && ve(motor, SALA, rojo));
	COMPROBAR(motor.retornoEnEspejo() && !p.ventana->retorno().visible());

	p.ventana->ponerRetorno(true);
	esperar(200);
	SalidaSala &retorno = p.ventana->retorno();
	COMPROBAR(p.ventana->retornoActivo() && retorno.visible() && franja->isVisible());
	// De fábrica es la Sala: el mismo lienzo, sin dibujarlo dos veces.
	COMPROBAR(!motor.retornoDistinto() && motor.retornoEnEspejo() && iguales(motor));
	COMPROBAR(captura(retorno.ventana(), rojo));
	auto *enviar = en<QPushButton>(franja, "retornoEnviar"), *igual = en<QPushButton>(franja, "retornoIgual"),
		 *negroR = en<QPushButton>(franja, "retornoNegro");
	auto *estado = en<QLabel>(franja, "estadoRetorno");
	COMPROBAR(estado->text() == u"Igual a la Sala"_s && enviar->isVisible() && !igual->isVisible());

	// Enviar el Previo: solo cambia el retorno.
	p.clic(u"verde"_s);
	COMPROBAR(llega([&] { return s.previo() == v; }));
	COMPROBAR(s.previo() == v);
	enviar->click();
	COMPROBAR(ve(motor, RE, verde) && ve(motor, SALA, rojo) && ve(motor, YT, rojo));
	COMPROBAR(s.previo() == v && s.alAire(SALA) == r && s.alAire(YT) == r && !motor.retornoEnEspejo());
	COMPROBAR(estado->text() == u"Distinto: verde"_s && igual->isVisible() && !enviar->isVisible());
	COMPROBAR(captura(retorno.ventana(), verde));
	// Lo que se lance a la Sala no lo toca.
	COMPROBAR(s.lanzar(a, AMBAS) && ve(motor, SALA, azul) && ve(motor, RE, verde));
	// Ni la letra.
	const QImage antes = motor.capturar(RE);
	motor.ponerLetra({u"Línea inventada de prueba"_s, u"Canción inventada"_s, 0}, {YT, SALA});
	COMPROBAR(llega([&] { return claros(motor.capturar(SALA)) > 100; }));
	esperar(400);
	COMPROBAR(!motor.letraVisible(RE) && motor.capturar(RE) == antes);
	// Ni el logo ni el negro de la Sala.
	s.ponerNegro(SALA, true);
	COMPROBAR(ve(motor, SALA, negro) && ve(motor, RE, verde));
	s.ponerNegro(SALA, false);

	// Volver a igual, con la transición de la Sala: la letra también vuelve.
	Configuracion c = p.ventana->configuracion();
	motor.ponerTransicion(SALA, Transicion::Fundido);
	igual->click();
	COMPROBAR(!motor.retornoDistinto());
	COMPROBAR(llega([&] { return motor.retornoEnEspejo(); }));
	COMPROBAR(iguales(motor));
	COMPROBAR(claros(motor.capturar(RE)) > 100);
	COMPROBAR(motor.letraVisible(RE));
	COMPROBAR(estado->text() == u"Igual a la Sala"_s);
	motor.ponerTransicion(SALA, Transicion::Corte);
	motor.quitarLetra();
	COMPROBAR(ve(motor, RE, azul));

	// La Sala en cadena: sigue a YouTube y el retorno a ella.
	COMPROBAR(s.seguirYouTube(SALA, true) && s.lanzar(r, {YT}) && ve(motor, RE, rojo) && iguales(motor));
	// Negro y logo de la Sala, siguiendo.
	s.ponerNegro(SALA, true);
	COMPROBAR(ve(motor, RE, negro) && iguales(motor));
	s.ponerNegro(SALA, false);
	c = p.ventana->configuracion();
	c.logos[QUuid(SALA).toString(QUuid::WithoutBraces)] = m.verde;
	COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
	motor.ponerTransicion(SALA, Transicion::Corte);
	motor.ponerTransicion(YT, Transicion::Corte);
	motor.ponerTapa(SALA, Tapa::Logo);
	COMPROBAR(ve(motor, SALA, verde) && ve(motor, RE, verde) && iguales(motor));
	motor.ponerTapa(SALA, Tapa::Ninguna);
	COMPROBAR(ve(motor, RE, rojo));

	// Retorno a negro siguiendo a la Sala, y lo que se lance no lo quita.
	negroR->click();
	COMPROBAR(ve(motor, RE, negro) && ve(motor, SALA, rojo) && estado->text() == u"Distinto: Negro"_s);
	COMPROBAR(s.lanzar(a, {SALA}) && ve(motor, SALA, azul) && ve(motor, RE, negro));
	negroR->click();
	COMPROBAR(ve(motor, RE, azul) && llega([&] { return motor.retornoEnEspejo(); }));

	// El fundido al volver: a mitad de camino no es ni una cosa ni la otra.
	c = p.ventana->configuracion();
	c.transiciones[QUuid(SALA).toString(QUuid::WithoutBraces)] =
		QJsonObject{{u"tipo"_s, u"fade_transition"_s}, {u"ms"_s, 2000}};
	COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
	p.ventana->soloAlRetorno(r);
	COMPROBAR(ve(motor, RE, rojo, 6000));
	p.ventana->retornoIgual();
	esperar(900);
	const QColor medio = motor.capturar(RE).pixelColor(960, 540);
	COMPROBAR(medio.red() > 50 && medio.red() < 200 && medio.blue() > 50 && medio.blue() < 200);
	COMPROBAR(ve(motor, RE, azul) && llega([&] { return motor.retornoEnEspejo(); }));
	c.transiciones = {};
	COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
	motor.ponerTransicion(SALA, Transicion::Corte);
	motor.ponerTransicion(YT, Transicion::Corte);

	// El aviso de patente no sale en el retorno, salvo que se pida.
	p.ventana->lateral().mostrarRemota(u"ZZZZ00"_s);
	COMPROBAR(llega([&] { return claros(motor.capturarPantalla(SALA)) > 100; }));
	esperar(500);
	COMPROBAR(claros(motor.capturarPantalla(RE)) == 0);
	p.ventana->ponerPatenteEnRetorno(true);
	COMPROBAR(llega([&] { return claros(motor.capturarPantalla(RE)) > 100; }));
	// Distinto, tampoco: el aviso es de lo que ve la sala.
	p.ventana->soloAlRetorno(v);
	COMPROBAR(ve(motor, RE, verde) && claros(motor.capturarPantalla(RE)) == 0);
	p.ventana->ponerPatenteEnRetorno(false);
	p.ventana->lateral().quitar();
	p.ventana->retornoIgual();
	COMPROBAR(llega([&] { return motor.retornoEnEspejo(); }));

	// Desde el menú de la entrada y arrastrándola a la miniatura.
	p.menu(u"rojo"_s, u"Solo al retorno"_s);
	COMPROBAR(ve(motor, RE, rojo) && s.alAire(SALA) == a);
	QMimeData datos;
	datos.setData(u"application/x-transmision-entrada"_s, v.toByteArray());
	QDragEnterEvent entra(QPoint(20, 20), Qt::MoveAction, &datos, Qt::LeftButton, Qt::NoModifier);
	QApplication::sendEvent(franja, &entra);
	QDropEvent suelta(QPointF(20, 20), Qt::MoveAction, &datos, Qt::LeftButton, Qt::NoModifier);
	QApplication::sendEvent(franja, &suelta);
	COMPROBAR(entra.isAccepted() && ve(motor, RE, verde) && s.alAire(SALA) == a);

	// Quitar de la bóveda lo que solo está en el retorno: no se puede.
	const qsizetype cuantas = p.proyecto().entradas().size();
	p.r.textos.clear();
	p.r.botones = {u"Quitar"_s};
	p.menu(u"verde"_s, u"Quitar"_s);
	COMPROBAR(p.proyecto().entradas().size() == cuantas && s.alAire(RE) == v);
	p.r.botones.clear();
	// Deshacer un cambio del proyecto no toca lo que está en el retorno.
	p.deshacer();
	COMPROBAR(s.alAire(RE) == v && p.entrada(u"verde"_s) && ve(motor, RE, verde));

	// Un video solo en el retorno sale mudo y se dice.
	p.ventana->soloAlRetorno(video);
	COMPROBAR(llega([&] { return motor.medio(video).hay; }));
	// El video trae un tono: en la mezcla que se transmite no entra nada.
	esperar(600);
	motor.nivelGeneral();
	esperar(600);
	COMPROBAR(motor.nivelGeneral().db < -60);
	COMPROBAR(!s.suena(video) && s.alAire(SALA) == a);
	COMPROBAR(llega([&] { return estado->text() == u"Distinto: video (sin sonido)"_s; }));
	p.ventana->retornoIgual();
	COMPROBAR(llega([&] { return motor.retornoEnEspejo(); }));
	// El mismo video en YouTube sí se oye: la comprobación de arriba vale.
	COMPROBAR(s.lanzar(video, {YT}));
	COMPROBAR(llega([&] { return motor.nivelGeneral().db > -40; }, 6000));
	COMPROBAR(s.lanzar(a, AMBAS) && ve(motor, SALA, azul));

	// Atajos del catálogo.
	c = p.ventana->configuracion();
	c.atajos = {};
	Atajos::poner(c.atajos, u"retorno:previo"_s, {{u"F6"_s, true}});
	Atajos::poner(c.atajos, u"retorno:igual"_s, {{u"F7"_s, true}});
	Atajos::poner(c.atajos, u"retorno:negro"_s, {{u"F8"_s, true}});
	COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
	motor.ponerTransicion(SALA, Transicion::Corte);
	p.clic(u"rojo"_s);
	COMPROBAR(llega([&] { return s.previo() == r; }));
	tecla(p.ventana.get(), Qt::Key_F6);
	COMPROBAR(s.alAire(RE) == r && s.retornoDistinto());
	tecla(p.ventana.get(), Qt::Key_F7);
	COMPROBAR(!s.retornoDistinto());
	tecla(p.ventana.get(), Qt::Key_F8);
	COMPROBAR(s.negroPropio(RE));
	tecla(p.ventana.get(), Qt::Key_F8);
	COMPROBAR(!s.negroPropio(RE));

	// El teléfono del Operador.
	Telefonos &t = p.ventana->telefonos();
	QJsonObject visto = t.estado(Acceso::Operador)[u"retorno"_s].toObject();
	COMPROBAR(!visto.isEmpty() && !visto[u"distinto"_s].toBool());
	COMPROBAR(!t.estado(Acceso::Ayudante).contains(u"retorno"_s));
	COMPROBAR(t.ordenar(u"retorno.previo"_s, {}, u"Ana"_s).bien && s.alAire(RE) == r);
	COMPROBAR(t.ordenar(u"retorno.negro"_s, {{u"poner"_s, true}}, u"Ana"_s).bien && s.negroPropio(RE));
	COMPROBAR(t.estado(Acceso::Operador)[u"retorno"_s].toObject()[u"negro"_s].toBool());
	COMPROBAR(t.ordenar(u"retorno.igual"_s, {}, u"Ana"_s).bien && !s.retornoDistinto());

	// El monitor desaparece: se cierra sin saltar a otro, y vuelve solo.
	conectado = false;
	emit qGuiApp->screenRemoved(QGuiApplication::primaryScreen());
	COMPROBAR(llega([&] { return !retorno.visible(); }));
	COMPROBAR(llega([&] { return estado->text().startsWith(u"Sin pantalla."_s); }));
	p.ventana->preparacion().mostrar();
	COMPROBAR(llega([&] { return fila(p, "retorno") && !fila(p, "retorno")->property("bien").toBool(); }));
	conectado = true;
	emit qGuiApp->screenAdded(QGuiApplication::primaryScreen());
	COMPROBAR(llega([&] { return retorno.visible(); }));
	COMPROBAR(llega([&] { return fila(p, "retorno") && fila(p, "retorno")->property("bien").toBool(); }, 6000));
	p.ventana->preparacion().ocultar();
	esperar(100);

	// Todo cabe a 1366x768 y 1440x900, con nombres largos; y agrandar.
	p.r.texto = u"Un nombre larguísimo para una entrada que no cabe de ninguna manera en la franja"_s;
	p.menu(u"verde"_s, u"Renombrar…"_s);
	p.ventana->soloAlRetorno(v);
	s.lanzar(r, {SALA});
	for (const QSize tamano : {QSize(1366, 768), QSize(1440, 900)}) {
		p.ventana->resize(tamano);
		esperar(300);
		COMPROBAR(p.ventana->size() == tamano);
		for (QWidget *w : {static_cast<QWidget *>(igual), static_cast<QWidget *>(negroR),
						   static_cast<QWidget *>(estado)}) {
			const QRect donde(w->mapTo(franja, QPoint()), w->size());
			COMPROBAR(w->isVisible() && franja->rect().contains(donde));
		}
		COMPROBAR(igual->width() >= igual->sizeHint().width() && negroR->width() >= negroR->sizeHint().width());
		const QRect enVentana(franja->mapTo(p.ventana.get(), QPoint()), franja->size());
		COMPROBAR(p.ventana->rect().contains(enVentana));
		foto(p.ventana.get(), tamano.width() == 1366 ? "retorno-distinto-1366x768" : "retorno-distinto-1440x900");
	}
	p.ventana->retornoIgual();
	p.ventana->resize(1366, 768);
	esperar(300);
	// Los tres encabezados siguen a la misma altura aunque la Sala lleve la franja.
	QSet<int> alturas;
	for (const QFrame *cabecera : p.ventana->findChildren<QFrame *>(u"cabecera"_s))
		if (cabecera->isVisible())
			alturas.insert(cabecera->mapTo(p.ventana.get(), QPoint()).y());
	COMPROBAR(alturas.size() == 1);
	foto(p.ventana.get(), "retorno-igual-1366x768");
	Programa::raton(en<QWidget>(franja, "miniaturaRetorno"), QEvent::MouseButtonRelease);
	esperar(200);
	auto *grande = p.ventana->findChild<QDialog *>(u"retornoAmpliado"_s);
	COMPROBAR(grande && grande->isVisible());
	if (grande)
		grande->close();

	// Se recuerda: al reabrir el programa vuelve solo. Apagado, todo queda como antes.
	p.reabrir();
	p.ventana->dialogos.monitores = [principal] {
		return QList<MonitorDelPc>{{u"monitor-operador"_s, u"Operador"_s, true}, {principal, u"Escenario"_s, false}};
	};
	p.ventana->iniciarSalidas();
	esperar(200);
	COMPROBAR(p.ventana->retornoActivo() && p.ventana->retorno().visible());
	p.ventana->ponerRetorno(false);
	esperar(100);
	COMPROBAR(!p.ventana->retorno().visible() &&
			  !en<QFrame>(p.ventana.get(), "franjaRetorno")->isVisible());
	SalidaSala::simuladas = {};
}

void probarSalaEnVentana(Motor &motor, const Medios &m, const QString &base)
{
	Programa p(motor, base + u"/ventana"_s);
	motor.ponerTransicion(YT, Transicion::Corte);
	motor.ponerTransicion(SALA, Transicion::Corte);
	p.soltar({QUrl::fromLocalFile(m.rojo), QUrl::fromLocalFile(m.verde)});
	Sesion &s = p.ventana->sesion();
	SalidaSala &sala = p.ventana->sala();
	p.ventana->resize(1440, 900);

	const HWND delante = GetForegroundWindow();
	sala.abrirEn(SalidaSala::enVentana, false);
	esperar(200);
	COMPROBAR(sala.visible() && sala.enModoVentana() && sala.monitorRecordado() == SalidaSala::enVentana);
	QWidget *w = sala.ventana();
	const HWND hwnd = asa(w), programa = asa(p.ventana.get());
	// Una ventana que otro programa puede listar.
	wchar_t titulo[100] = {};
	GetWindowTextW(hwnd, titulo, 100);
	COMPROBAR(QString::fromWCharArray(titulo) == u"Sala para ClickShare"_s);
	const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
	COMPROBAR(IsWindowVisible(hwnd) && (ex & WS_EX_APPWINDOW) && !(ex & WS_EX_TOOLWINDOW) &&
			  !GetWindow(hwnd, GW_OWNER));
	// Sin marco: el área entera es la imagen, en 16:9 y lo mayor que quepa.
	RECT cliente{}, ventana{};
	GetClientRect(hwnd, &cliente);
	GetWindowRect(hwnd, &ventana);
	const int ancho = cliente.right, alto = cliente.bottom;
	std::printf("ventana de la sala: %d x %d\n", ancho, alto);
	COMPROBAR(ventana.right - ventana.left == ancho && ventana.bottom - ventana.top == alto);
	COMPROBAR(ancho > 0 && std::abs(ancho * 9 - alto * 16) <= 16);
	const QSize monitor = QGuiApplication::primaryScreen()->size() * QGuiApplication::primaryScreen()->devicePixelRatio();
	const bool cabe = monitor.width() >= 1920 && monitor.height() >= 1080;
	COMPROBAR(cabe ? ancho == 1920 : (ancho >= monitor.width() - 2 || alto >= monitor.height() - 2));
	// Detrás y sin el teclado.
	COMPROBAR(encima(programa, hwnd) && GetForegroundWindow() == delante);

	// Tapada sigue dibujando y cambiando.
	COMPROBAR(s.lanzar(p.id(u"rojo"_s), {SALA}) && captura(w, rojo));
	foto(w, "sala-ventana-tapada");
	COMPROBAR(s.lanzar(p.id(u"verde"_s), {SALA}) && captura(w, verde));
	COMPROBAR(encima(programa, asa(w)));

	// No se minimiza: ni con su orden ni, como con Win+D, a la fuerza.
	SendMessageW(hwnd, WM_SYSCOMMAND, SC_MINIMIZE, 0);
	COMPROBAR(!IsIconic(hwnd));
	const HWND antes = GetForegroundWindow();
	ShowWindow(hwnd, SW_SHOWMINNOACTIVE);
	COMPROBAR(IsIconic(hwnd));
	COMPROBAR(llega([&] { return !IsIconic(hwnd); }));
	COMPROBAR(encima(programa, hwnd) && GetForegroundWindow() == antes && captura(w, verde));

	// Al frente para elegirla, y de vuelta atrás sola.
	sala.traerAlFrente(600);
	COMPROBAR(sala.delante() && encima(hwnd, programa));
	COMPROBAR(!(GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST));
	COMPROBAR(llega([&] { return !sala.delante(); }) && encima(programa, hwnd));
	sala.traerAlFrente(60000);
	QEvent activada(QEvent::WindowActivate);
	QApplication::sendEvent(p.ventana.get(), &activada);
	COMPROBAR(llega([&] { return !sala.delante(); }) && encima(programa, hwnd));

	// La preparación la da por buena.
	p.ventana->preparacion().mostrar();
	COMPROBAR(llega([&] { return fila(p, "sala") && fila(p, "sala")->property("bien").toBool(); }, 6000));
	p.ventana->preparacion().ocultar();
	esperar(100);

	// Con algo al aire, Alt+F4 pregunta.
	p.r.titulos.clear();
	p.r.botones = {u"Cancelar"_s};
	PostMessageW(hwnd, WM_CLOSE, 0, 0);
	COMPROBAR(llega([&] { return !p.r.titulos.isEmpty(); }));
	esperar(100);
	COMPROBAR(sala.visible() && p.r.titulos.value(0) == u"Cerrar la ventana de la Sala"_s);
	p.r.botones = {u"Cerrar"_s};
	PostMessageW(hwnd, WM_CLOSE, 0, 0);
	COMPROBAR(llega([&] { return !sala.visible(); }));
	// Sin nada al aire se cierra sin preguntar.
	s.vaciar(SALA);
	s.ponerNegro(SALA, false);
	sala.abrirEn(SalidaSala::enVentana, false);
	esperar(200);
	p.r.titulos.clear();
	PostMessageW(asa(sala.ventana()), WM_CLOSE, 0, 0);
	COMPROBAR(llega([&] { return !sala.visible(); }) && p.r.titulos.isEmpty());

	// Se recuerda y se abre al iniciar.
	sala.abrirEn(SalidaSala::enVentana, false);
	sala.ponerAbrirAlIniciar(true);
	p.reabrir();
	COMPROBAR(!p.ventana->sala().visible());
	p.ventana->iniciarSalidas();
	esperar(200);
	COMPROBAR(p.ventana->sala().enModoVentana());
	// La ayuda avisa de lo que importa.
	p.r.textos.clear();
	p.ventana->sala().alAyuda();
	COMPROBAR(p.r.textos.value(0).contains(u"deja de compartirla"_s));
}

// ---- Cuánto cuesta -----------------------------------------------------------
// «pruebas_retorno medir»: uso de la gráfica por este proceso a 1080p60. No comprueba nada.

double graficaDe(int ms)
{
	PDH_HQUERY consulta{};
	PDH_HCOUNTER contador{};
	const std::wstring ruta = u"\\GPU Engine(pid_%1_*engtype_3D)\\Utilization Percentage"_s
								  .arg(GetCurrentProcessId())
								  .toStdWString();
	if (PdhOpenQueryW(nullptr, 0, &consulta) != ERROR_SUCCESS)
		return -1;
	double total = -1;
	if (PdhAddEnglishCounterW(consulta, ruta.c_str(), 0, &contador) == ERROR_SUCCESS) {
		PdhCollectQueryData(consulta);
		esperar(ms);
		PdhCollectQueryData(consulta);
		DWORD bytes = 0, cuantos = 0;
		PdhGetFormattedCounterArrayW(contador, PDH_FMT_DOUBLE, &bytes, &cuantos, nullptr);
		QByteArray datos(int(bytes), '\0');
		auto *lista = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W *>(datos.data());
		if (PdhGetFormattedCounterArrayW(contador, PDH_FMT_DOUBLE, &bytes, &cuantos, lista) == ERROR_SUCCESS) {
			total = 0;
			for (DWORD i = 0; i < cuantos; ++i)
				total += lista[i].FmtValue.doubleValue;
		}
	}
	PdhCloseQuery(consulta);
	return total;
}

void medirCoste(Motor &motor, const QString &base)
{
	const QString video = base + u"/movimiento.mp4"_s;
	COMPROBAR(hecho(QString::fromUtf8(FFMPEG), {u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s,
												u"testsrc2=s=1920x1080:r=60:d=10"_s, u"-pix_fmt"_s, u"yuv420p"_s,
												video}));
	const QString principal = SalidaSala::identificador(QGuiApplication::primaryScreen());
	SalidaSala::simuladas = [principal] { return QList<PantallaDisponible>{{principal, false}}; };
	Programa p(motor, base + u"/medir"_s);
	Configuracion c = p.ventana->configuracion();
	c.cuadros = 60;
	COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
	p.ventana->dialogos.monitores = [principal] {
		return QList<MonitorDelPc>{{u"monitor-operador"_s, u"Operador"_s, true}, {principal, u"Escenario"_s, false}};
	};
	QUuid uno, otro, compuesta, otraCompuesta, fondo;
	p.ventana->cambiarDesdeAsistente([&](Proyecto &q) {
		const auto film = [&](const QString &nombre) {
			Entrada e = entrada(nombre, TipoContenido::Video, video);
			e.contenido.repetir = true;
			return q.agregar(e);
		};
		const auto composicion = [&](const QString &nombre) {
			Entrada e = entrada(nombre, TipoContenido::Composicion);
			for (int i = 0; i < 4; ++i) {
				Pieza x;
				x.id = QUuid::createUuid();
				x.contenido = {TipoContenido::Video, video};
				x.rectangulo = QRect(i % 2 * 960, i / 2 * 540, 960, 540);
				e.piezas.append(x);
			}
			return q.agregar(e);
		};
		uno = film(u"uno"_s);
		otro = film(u"otro"_s);
		fondo = film(u"fondo"_s);
		compuesta = composicion(u"compuesta"_s);
		otraCompuesta = composicion(u"otra compuesta"_s);
	});
	Sesion &s = p.ventana->sesion();
	p.ventana->sala().abrirEn(principal, false);
	esperar(500);
	const auto medir = [&](const char *que) {
		esperar(1500);
		const uint32_t tarde = obs_get_lagged_frames();
		const double gpu = graficaDe(4000);
		std::printf("MEDIDA %-44s gráfica %5.1f %%  cuadro %5.2f ms  atrasados %u\n", que, gpu,
					double(obs_get_average_frame_time_ns()) / 1e6, obs_get_lagged_frames() - tarde);
	};
	const auto caso = [&](const char *nombre, const QUuid &aLaSala, const QUuid &distinta, bool himno) {
		p.ventana->ponerRetorno(false);
		s.lanzar(aLaSala, AMBAS);
		if (himno)
			motor.ponerLetra({u"Línea inventada de prueba\ny otra igual de inventada"_s, u"Canción inventada"_s, 0},
							 {YT, SALA});
		else
			motor.quitarLetra();
		medir(QByteArray(nombre).append(", sin retorno").constData());
		p.ventana->ponerRetorno(true);
		medir(QByteArray(nombre).append(", retorno igual").constData());
		p.ventana->soloAlRetorno(distinta);
		medir(QByteArray(nombre).append(", retorno distinto").constData());
		p.ventana->retornoIgual();
	};
	caso("himno sobre video", fondo, uno, true);
	caso("video", uno, otro, false);
	caso("composicion", compuesta, otraCompuesta, false);
	p.ventana->ponerRetorno(false);
	SalidaSala::simuladas = {};
}

// El asistente y Configuración, con una pantalla del operador y otra más.
void probarAjustes(Motor &motor, const QString &base)
{
	const QString principal = SalidaSala::identificador(QGuiApplication::primaryScreen());
	SalidaSala::simuladas = [principal] { return QList<PantallaDisponible>{{principal, false}}; };
	Programa p(motor, base + u"/ajustes"_s);
	p.ventana->dialogos.monitores = [principal] {
		return QList<MonitorDelPc>{{u"monitor-operador"_s, u"Operador"_s, true}, {principal, u"Segunda"_s, false}};
	};
	p.ventana->resize(1366, 768);
	Ventana &v = *p.ventana;

	// Con la sala en la segunda pantalla no queda otra: no se propone retorno. Con la
	// sala en una ventana, sí.
	v.abrirAsistente();
	Asistente *a = v.asistente();
	auto *siguiente = en<QPushButton>(&v, "siguientePaso");
	siguiente->click();
	esperar(100);
	auto *casilla = en<QCheckBox>(a, "asistenteRetorno");
	auto *enVentana = en<QRadioButton>(a, "salaEnVentana");
	COMPROBAR(!casilla->isChecked());
	enVentana->click();
	esperar(100);
	COMPROBAR(casilla->isChecked() && en<QComboBox>(a, "asistenteMonitorRetorno")->currentData().toString() == principal);
	foto(&v, "asistente-sala-retorno-1366x768");
	for (int i = 0; i < 4 && v.asistente(); ++i) {
		siguiente->click();
		esperar(200);
	}
	COMPROBAR(llega([&] { return !v.asistente(); }));
	COMPROBAR(v.sala().monitorRecordado() == SalidaSala::enVentana && v.sala().enModoVentana());
	COMPROBAR(v.retornoActivo() && v.retorno().visible());

	v.abrirConfiguracion(u"salidas"_s);
	esperar(300);
	auto *ventana = en<QCheckBox>(&v, "salaVentana");
	auto *activo = en<QCheckBox>(&v, "retornoActivo");
	COMPROBAR(ventana->isChecked() && activo->isChecked());
	foto(&v, "configuracion-salidas-1366x768");
	activo->click();
	esperar(100);
	COMPROBAR(!v.retornoActivo() && !v.retorno().visible());
	ventana->click();
	esperar(100);
	COMPROBAR(!v.sala().visible() && v.sala().monitorRecordado().isEmpty());
	ventana->click();
	esperar(200);
	COMPROBAR(v.sala().enModoVentana());
	SalidaSala::simuladas = {};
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
	const bool medir = argc > 1 && QByteArray(argv[1]) == "medir";
	if (argc > 1 && !medir)
		qputenv("CAPTURAS", QString::fromLocal8Bit(argv[1]).toUtf8());

	std::thread([] {
		std::this_thread::sleep_for(std::chrono::seconds(150));
		std::printf("La prueba no termina; la última comprobación fue la de la línea %d\n", ultimaLinea.load());
		std::_Exit(4);
	}).detach();

	QTemporaryDir temporal;
	const QString base = temporal.path();
	Medios m;
	m.rojo = pintar(base + u"/rojo.png"_s, rojo);
	m.verde = pintar(base + u"/verde.png"_s, verde);
	m.azul = pintar(base + u"/azul.png"_s, azul);
	m.video = base + u"/video.mp4"_s;
	COMPROBAR(hecho(QString::fromUtf8(FFMPEG),
					{u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s, u"color=c=0xc8c800:s=640x360:r=30:d=20"_s,
					 u"-f"_s, u"lavfi"_s, u"-i"_s, u"sine=frequency=440:duration=20"_s, u"-shortest"_s, m.video}));

	QString motivo;
	OpcionesMotor opciones{base + u"/motor"_s, false};
	std::unique_ptr<Motor> motor = Motor::iniciar(opciones, &motivo);
	if (!motor) {
		std::printf("No arranca el motor: %s\n", qPrintable(motivo));
		return 1;
	}
	if (medir) {
		medirCoste(*motor, base);
		return fallos ? 1 : 0;
	}
	probarSalidaRetorno(*motor, m, base);
	probarSalaEnVentana(*motor, m, base);
	probarAjustes(*motor, base);
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
