// El orden del culto, las automatizaciones y la lectura de fotos con la ventana de
// verdad. Todos los textos son inventados. Abre ventanas: con lanzador.exe. Con una
// carpeta, guarda capturas.

#include "tipos_comun.h"

#include "biblia_panel.h"
#include "camara_control.h"
#include "camara_falsa.h"
#include "culto_panel.h"
#include "letra_panel.h"
#include "patente.h"

#include <QKeyEvent>
#include <QListWidget>
#include <QPainter>
#include <QRandomGenerator>

namespace {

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

void tecla(Programa &p, int cual, Qt::KeyboardModifiers m = Qt::NoModifier)
{
	QKeyEvent e(QEvent::KeyPress, cual, m);
	QApplication::sendEvent(p.ventana.get(), &e);
	esperar(60);
}

// La ventana abierta de ese nombre, o nulo.
QDialog *abierta(Programa &p, const QString &nombre)
{
	for (QDialog *d : p.ventana->findChildren<QDialog *>(nombre))
		if (d->isVisible())
			return d;
	return nullptr;
}

// Una opción del engranaje, que se arma al abrirlo.
void elige(Programa &p, const QString &nombre)
{
	auto *menu = en<QMenu>(p.ventana.get(), u"menuCulto"_s);
	emit menu->aboutToShow();
	en<QAction>(menu, nombre)->trigger();
	esperar(60);
}

QImage programaDibujado(const QStringList &lineas, double grados, int ruido)
{
	QImage hoja(1400, 1000, QImage::Format_RGB32);
	hoja.fill(QColor(228, 224, 214));
	{
		QPainter p(&hoja);
		p.setRenderHint(QPainter::TextAntialiasing);
		p.translate(700, 500);
		p.rotate(grados);
		p.translate(-700, -500);
		p.setPen(QColor(35, 30, 30));
		p.setFont(QFont(u"Arial"_s, 34));
		for (int i = 0; i < lineas.size(); ++i)
			p.drawText(180, 180 + i * 100, lineas.at(i));
		// Una sombra, como la de la mano que hace la foto.
		QLinearGradient sombra(0, 0, 1400, 1000);
		sombra.setColorAt(0, QColor(0, 0, 0, 0));
		sombra.setColorAt(1, QColor(0, 0, 0, 90));
		p.resetTransform();
		p.fillRect(hoja.rect(), sombra);
	}
	QRandomGenerator azar(7);
	for (int i = 0; i < ruido; ++i) {
		const int x = azar.bounded(hoja.width()), y = azar.bounded(hoja.height());
		const int v = azar.bounded(256);
		hoja.setPixel(x, y, qRgb(v, v, v));
	}
	return hoja;
}

const QStringList impreso{u"Himno 3"_s, u"Oración"_s, u"Génesis 1:2"_s, u"Himno 5"_s, u"Anuncios"_s};

void probarImagen()
{
	// El enderezado no depende de Windows.
	for (const double grados : {-6.0, 0.0, 4.5}) {
		const double medido = inclinacionDe(mejorarFoto(programaDibujado(impreso, grados, 4000)));
		std::printf("inclinación %.1f: se midió %.1f\n", grados, medido);
		COMPROBAR(std::abs(medido - grados) <= 1.0);
	}
}

void configurar(Programa &p, const std::function<void(Configuracion &)> &f)
{
	Configuracion c = p.ventana->configuracion();
	f(c);
	COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
	esperar(30);
}

void conectar(Programa &p, const CamaraFalsa &camara, ConexionEstado estado = ConexionEstado::Conectada)
{
	configurar(p, [&](Configuracion &c) {
		c.ptzIp = u"127.0.0.1"_s;
		c.ptzPuerto = camara.puerto();
		c.ptzTipo = u"udp"_s;
	});
	COMPROBAR(llega([&] { return p.ventana->camara().estado() == estado; }, 8000));
}

qint64 idas(const CamaraFalsa &c, int memoria, qint64 desde)
{
	return c.cuantos(Visca::recordarMemoria(memoria), desde);
}

Paso pasoDe(TipoPaso tipo, const QString &texto = {}, int ms = 0)
{
	Paso p;
	p.tipo = tipo;
	p.texto = texto;
	p.ms = ms;
	return p;
}

void probarOrden(Motor &motor, Programa &p)
{
	PanelCulto &c = p.ventana->culto();
	auto *lista = en<QListWidget>(p.ventana.get(), u"cultoLista"_s);
	auto *aviso = en<QLabel>(p.ventana.get(), u"cultoAviso"_s);
	auto *campo = en<QLineEdit>(p.ventana.get(), u"cultoCampo"_s);
	en<QPushButton>(p.ventana.get(), u"pestanaOrden"_s)->click();
	for (const QString &texto : {u"Himno 2"_s, u"Génesis 1:1-2"_s, u"Oración"_s, u"Himno 900"_s, u"Juan 99:1"_s}) {
		campo->setText(texto);
		emit campo->returnPressed();
	}
	c.cambiarCulto(u"Entradas"_s, [&](Culto &culto) {
		OrdenCulto *o = culto.orden(culto.actual);
		for (const QString &n : {u"Roto"_s, u"Aviso"_s})
			o->puntos.append({QUuid::createUuid(), TipoPunto::Entrada, n, 0, p.id(n)});
	});
	COMPROBAR(c.culto().ordenes.size() == 1 && lista->count() == 7);
	// Lo que no existe se marca antes.
	for (const int i : {3, 4, 5})
		COMPROBAR(lista->item(i)->text().contains(u"⚠"_s) && !c.falta(c.culto().orden(c.culto().actual)->puntos[i]).isEmpty());
	for (const int i : {0, 1, 2, 6})
		COMPROBAR(!lista->item(i)->text().contains(u"⚠"_s));

	// Avanzar: partes del himno, versículos, texto, y lo roto se salta.
	p.ventana->sesion().lanzar(p.id(u"General"_s), AMBAS);
	auto *siguiente = en<QPushButton>(p.ventana.get(), u"cultoSiguiente"_s);
	siguiente->click();
	COMPROBAR(c.punto() == 0 && motor.letra().pie == u"Himno 2 · 1 de 4"_s);
	tecla(p, Qt::Key_Right, Qt::ControlModifier);
	COMPROBAR(c.parte() == 1 && motor.letra().pie == u"Himno 2 · 2 de 4"_s);
	// El mando de presentaciones sigue con el orden.
	tecla(p, Qt::Key_PageDown);
	tecla(p, Qt::Key_PageDown);
	COMPROBAR(c.punto() == 0 && c.parte() == 3);
	tecla(p, Qt::Key_PageDown);
	COMPROBAR(c.punto() == 1 && motor.letra().pie == u"Génesis 1:1"_s);
	siguiente->click();
	COMPROBAR(motor.letra().pie == u"Génesis 1:2"_s);
	siguiente->click();
	COMPROBAR(c.punto() == 2 && !motor.hayLetra());
	siguiente->click();
	COMPROBAR(c.punto() == 6 && p.alAire() == p.id(u"Aviso"_s) && aviso->text().contains(u"Se saltó"_s));
	// Nunca se lanzó lo que falta.
	c.irA(5);
	COMPROBAR(c.punto() == 6 && p.alAire() == p.id(u"Aviso"_s) && aviso->text().contains(u"no-esta.png"_s));
	siguiente->click();
	COMPROBAR(c.punto() == 6);
	// Hacia atrás se entra por el final.
	en<QPushButton>(p.ventana.get(), u"cultoAnterior"_s)->click();
	COMPROBAR(c.punto() == 2);
	tecla(p, Qt::Key_Left, Qt::ControlModifier);
	COMPROBAR(c.punto() == 1 && motor.letra().pie == u"Génesis 1:2"_s);
	// Saltar y volver.
	c.irA(0);
	COMPROBAR(c.punto() == 0 && c.parte() == 0);
	en<QPushButton>(p.ventana.get(), u"cultoVolver"_s)->click();
	COMPROBAR(c.punto() == 1);

	// Si otro panel pone letra, el mando vuelve a ser suyo.
	COMPROBAR(c.manda() && p.ventana->lateral().himnos().ponerNumero(4));
	COMPROBAR(!c.manda());
	tecla(p, Qt::Key_PageDown);
	COMPROBAR(motor.letra().pie == u"Himno 4 · 2 de 4"_s && c.punto() == 1);

	// Ordenar y deshacer; el punto en el que se está se sigue.
	c.irA(2);
	c.mover(2, 0);
	COMPROBAR(c.punto() == 0 && c.culto().orden(c.culto().actual)->puntos[0].texto == u"Oración"_s);
	p.deshacer();
	COMPROBAR(c.punto() == 2 && c.culto().orden(c.culto().actual)->puntos[0].himno == 2);
	// Arrastrar en la lista pasa al proyecto.
	{
		lista->model()->moveRow({}, 6, {}, 0);
		esperar(80);
		COMPROBAR(c.culto().orden(c.culto().actual)->puntos[0].tipo == TipoPunto::Entrada);
		p.deshacer();
	}
	// Destino propio: solo en la sala.
	c.cambiarCulto(u"Destino"_s, [](Culto &culto) {
		culto.orden(culto.actual)->puntos[0].destino = DestinoCulto::Sala;
	});
	c.irA(0);
	COMPROBAR(motor.letraVisible(SALA) && !motor.letraVisible(YT));
	motor.quitarLetra();

	// Copiar el de otra fecha.
	const QUuid primero = c.culto().actual;
	elige(p, u"nuevoOrden"_s);
	COMPROBAR(c.culto().ordenes.size() == 2 && lista->count() == 0 && c.punto() == -1);
	elige(p, u"copiar:Culto"_s);
	COMPROBAR(c.culto().ordenes.size() == 3 && lista->count() == 7);
	auto *ordenes = en<QComboBox>(p.ventana.get(), u"ordenes"_s);
	ordenes->setCurrentIndex(0);
	emit ordenes->activated(0);
	COMPROBAR(c.culto().actual == primero);
}

void probarAutomatizaciones(Motor &motor, Programa &p)
{
	PanelCulto &c = p.ventana->culto();
	auto *aviso = en<QLabel>(p.ventana.get(), u"cultoAviso"_s);
	auto *roles = en<QLabel>(p.ventana.get(), u"cultoRoles"_s);

	// La plantilla y los roles, desde sus ventanas.
	elige(p, u"editarAutomatizaciones"_s);
	QDialog *d = abierta(p, u"automatizaciones"_s);
	COMPROBAR(d && !d->isModal());
	en<QAction>(d, u"plantillaHimno"_s)->trigger();
	esperar(100);
	auto *pasos = en<QListWidget>(d, u"listaPasos"_s);
	COMPROBAR(pasos->count() == 5 && pasos->item(1)->text().contains(u"no disponible"_s));
	pasos->setCurrentRow(1);
	esperar(100);
	for (QAction *a : en<QMenu>(d, u"tiposDePaso"_s)->actions())
		COMPROBAR(!a->text().contains(u"ransmi"_s));
	foto(d, "automatizaciones");
	en<QPushButton>(d, u"guardarAutomatizaciones"_s)->click();
	esperar(100);
	COMPROBAR(c.culto().automatizaciones.size() == 1 && c.culto().automatizaciones[0].casilla == 1);
	COMPROBAR(roles->isVisibleTo(p.ventana.get()) && roles->text().contains(u"general"_s));
	const QUuid himno = c.culto().automatizaciones[0].id;

	// Sin la cámara configurada no empieza ni toca nada.
	p.ventana->sesion().lanzar(p.id(u"Aviso"_s), AMBAS);
	en<QPushButton>(p.ventana.get(), u"accion:Himno"_s)->click();
	esperar(60);
	COMPROBAR(!c.corriendo() && p.alAire() == p.id(u"Aviso"_s) && aviso->text().contains(u"no está configurada"_s));

	CamaraFalsa camara;
	camara.viajeMs = 1500;
	configurar(p, [](Configuracion &x) {
		x.ptzPosiciones = {{u"0"_s, u"Músicos"_s}, {u"1"_s, u"Púlpito"_s}};
		x.ptzEsperaS = 5;
	});
	conectar(p, camara);
	// Sin roles se dice cuál falta.
	p.ventana->lateral().himnos().ponerNumero(5);
	motor.quitarLetra();
	qint64 desde = ahoraCamara();
	c.ejecutar(himno);
	COMPROBAR(!c.corriendo() && idas(camara, 0, desde) == 0 && aviso->text().contains(u"cámara general"_s));
	elige(p, u"asignarRoles"_s);
	d = abierta(p, u"roles"_s);
	COMPROBAR(d != nullptr);
	auto *general = en<QComboBox>(d, u"rolGeneral"_s);
	auto *ptz = en<QComboBox>(d, u"rolPtz"_s);
	general->setCurrentText(u"General"_s);
	ptz->setCurrentText(u"PTZ"_s);
	foto(d, "roles");
	en<QPushButton>(d, u"guardarRoles"_s)->click();
	esperar(60);
	// Se guardan donde los usa la página de la cámara: no hay dos sitios.
	COMPROBAR(p.proyecto().camaraPtz() == p.id(u"PTZ"_s) && p.proyecto().camaraGeneral() == p.id(u"General"_s) &&
			  !roles->isVisibleTo(p.ventana.get()));
	p.ventana->ponerCamaras(p.id(u"PTZ"_s), p.id(u"Aviso"_s));
	elige(p, u"asignarRoles"_s);
	d = abierta(p, u"roles"_s);
	COMPROBAR(d && en<QComboBox>(d, u"rolGeneral"_s)->currentText() == u"Aviso"_s);
	d->close();
	p.ventana->ponerCamaras(p.id(u"PTZ"_s), p.id(u"General"_s));

	auto &control = p.ventana->camara();
	const auto quieta = [&] { return llega([&] { return !control.viajando() && !camara.viajando(); }, 8000); };
	const auto terminada = [&] { return llega([&] { return !c.corriendo(); }, 12000); };
	const auto ponerPtz = [&](const Destinos &donde) {
		p.ventana->sesion().lanzar(p.id(u"PTZ"_s), donde);
		esperar(700);
	};

	// En ningún cuadro de YouTube se ve la PTZ mientras se mueve, con fundido y todo.
	motor.ponerTransicion(YT, Transicion::Fundido);
	for (const bool reciénQuitada : {false, true}) {
		ponerPtz({YT});
		desde = ahoraCamara();
		// El operador la acaba de quitar: su fundido todavía no ha terminado.
		if (reciénQuitada)
			p.ventana->sesion().lanzar(p.id(u"General"_s), {YT});
		c.ejecutar(himno);
		int muestras = 0, peor = 0;
		QElapsedTimer t;
		t.start();
		while (c.corriendo() && t.elapsed() < 12000) {
			const bool antes = camara.viajando();
			const QImage cuadro = motor.capturar(YT);
			if (antes && camara.viajando() && !cuadro.isNull()) {
				++muestras;
				peor = std::max(peor, cuadro.pixelColor(cuadro.width() / 4, cuadro.height() / 4).blue());
			}
			esperar(5);
		}
		std::printf("PTZ en movimiento: %d cuadros mirados, azul máximo %d\n", muestras, peor);
		COMPROBAR(muestras > 20 && peor < 30);
		COMPROBAR(!c.corriendo() && idas(camara, 0, desde) == 1 && p.alAire() == p.id(u"PTZ"_s));
		COMPROBAR(motor.letra().pie == u"Himno 5 · 1 de 4"_s);
		motor.quitarLetra();
	}
	motor.ponerTransicion(YT, Transicion::Corte);
	// Desde el panel de himnos, el mando sigue con él.
	p.ventana->lateral().himnos().ponerNumero(5);
	tecla(p, Qt::Key_PageDown);
	COMPROBAR(motor.letra().pie == u"Himno 5 · 2 de 4"_s);
	motor.quitarLetra();

	// Mientras corre se ve el paso y la lista no pierde alto.
	ponerPtz({YT});
	en<QPushButton>(p.ventana.get(), u"accion:Himno"_s)->click();
	esperar(900);
	COMPROBAR(c.corriendo() && p.alAire() == p.id(u"General"_s) && camara.viajando());
	COMPROBAR(en<QWidget>(p.ventana.get(), u"cultoMarcha"_s)->isVisibleTo(p.ventana.get()) &&
			  en<QLabel>(p.ventana.get(), u"cultoPaso"_s)->text().contains(u"paso 3 de 5"_s));
	foto(p.ventana.get(), "automatización en marcha");
	COMPROBAR(terminada() && p.alAire() == p.id(u"PTZ"_s));

	// Escape y el botón detienen sin tocar lo que hay.
	for (const bool conEscape : {true, false}) {
		ponerPtz({YT});
		tecla(p, Qt::Key_Escape);
		c.ejecutarCasilla(1);
		esperar(300);
		COMPROBAR(c.corriendo() && p.alAire() == p.id(u"General"_s));
		if (conEscape)
			tecla(p, Qt::Key_Escape);
		else
			en<QPushButton>(p.ventana.get(), u"cultoDetener"_s)->click();
		COMPROBAR(!c.corriendo() && quieta());
		esperar(300);
		COMPROBAR(p.alAire() == p.id(u"General"_s));
	}
	// Si el operador cambia algo al aire, se detiene y no se lo quita.
	c.ejecutar(himno);
	esperar(100);
	p.ventana->sesion().lanzar(p.id(u"Aviso"_s), {YT});
	COMPROBAR(terminada() && quieta());
	esperar(300);
	COMPROBAR(p.alAire() == p.id(u"Aviso"_s) && aviso->text().contains(u"cambiaste"_s));

	// Mover a mano, «Detener cámara» o llamar otra posición la detienen igual.
	motor.quitarLetra();
	for (int como = 0; como < 3; ++como) {
		ponerPtz({YT});
		c.ejecutar(himno);
		COMPROBAR(llega([&] { return camara.viajando(); }) && p.alAire() == p.id(u"General"_s));
		desde = ahoraCamara();
		if (como == 0) {
			control.mover({1});
			esperar(100);
			control.mover({});
		} else if (como == 1) {
			control.detener();
		} else {
			control.ir(1);
		}
		const QString motivos[] = {u"se movió la cámara a mano"_s, u"se detuvo la cámara"_s,
								  u"se llamó una posición"_s};
		COMPROBAR(!c.corriendo() && aviso->text().contains(motivos[como]));
		COMPROBAR(quieta());
		esperar(400);
		COMPROBAR(p.alAire() == p.id(u"General"_s) && !motor.hayLetra());
		COMPROBAR(como != 2 || idas(camara, 1, desde) == 1);
	}

	// La general ya la había puesto la cámara (posición a mano) y entonces corre la
	// automatización: manda ella, y lo tapado antes no se vuelve a poner encima.
	ponerPtz({YT});
	control.ir(1);
	esperar(300);
	COMPROBAR(p.alAire() == p.id(u"General"_s) && camara.viajando());
	c.ejecutar(himno);
	COMPROBAR(c.corriendo());
	COMPROBAR(terminada() && p.alAire() == p.id(u"PTZ"_s) && motor.letra().pie == u"Himno 5 · 1 de 4"_s);
	motor.quitarLetra();

	// Con una automatización que no usa la cámara, la cámara tapa y destapa sin detenerla.
	Automatizacion espera{QUuid::createUuid(), u"Espera"_s, 0, {pasoDe(TipoPaso::Esperar, {}, 3500)}};
	Automatizacion mueve{QUuid::createUuid(), u"Mueve"_s, 0, {pasoDe(TipoPaso::Ptz, u"Púlpito"_s)}};
	c.cambiarCulto(u"Más"_s, [&](Culto &culto) { culto.automatizaciones << espera << mueve; });
	COMPROBAR(p.ventana->findChild<QMenu *>(u"menuAcciones"_s) != nullptr);
	ponerPtz({YT});
	aviso->hide();
	en<QAction>(p.ventana.get(), u"accion:Espera"_s)->trigger();
	COMPROBAR(c.corriendo());
	control.ir(0);
	COMPROBAR(p.alAire() == p.id(u"General"_s));
	COMPROBAR(quieta() && llega([&] { return p.alAire() == p.id(u"PTZ"_s); }) && c.corriendo());
	COMPROBAR(terminada() && !aviso->isVisibleTo(p.ventana.get()));

	// Un paso de cámara con la PTZ al aire: pone la general y ahí la deja.
	ponerPtz({YT});
	desde = ahoraCamara();
	c.ejecutar(mueve.id);
	COMPROBAR(terminada() && p.alAire() == p.id(u"General"_s));
	COMPROBAR(llega([&] { return idas(camara, 1, desde) == 1; }) && quieta());
	// Con «mostrar la webcam» apagado no se cambia lo que está al aire, por ninguno de los dos.
	configurar(p, [](Configuracion &x) { x.ptzWebcam = false; });
	ponerPtz({YT});
	desde = ahoraCamara();
	c.ejecutar(mueve.id);
	COMPROBAR(llega([&] { return camara.viajando(); }) && p.alAire() == p.id(u"PTZ"_s));
	COMPROBAR(terminada() && quieta() && p.alAire() == p.id(u"PTZ"_s));
	control.ir(0);
	esperar(300);
	COMPROBAR(p.alAire() == p.id(u"PTZ"_s) && quieta());
	configurar(p, [](Configuracion &x) { x.ptzWebcam = true; });

	// La cámara responde error: falla diciendo por qué, y la PTZ no se lanza.
	camara.error = true;
	ponerPtz({YT});
	c.ejecutar(himno);
	COMPROBAR(terminada() && p.alAire() == p.id(u"General"_s) && !motor.hayLetra());
	COMPROBAR(aviso->text().contains(u"no pudo ir"_s));
	camara.error = false;

	// Un punto de himno puede llevar su automatización: la letra es la de ese himno.
	c.cambiarCulto(u"Al llegar"_s, [himno](Culto &culto) {
		OrdenCulto *o = culto.orden(culto.actual);
		o->puntos[0].destino = DestinoCulto::Habitual;
		o->puntos[0].automatizacion = himno;
	});
	motor.quitarLetra();
	c.irA(0);
	COMPROBAR(terminada());
	COMPROBAR(motor.letra().pie == u"Himno 2 · 1 de 4"_s && c.manda());
	tecla(p, Qt::Key_PageDown);
	COMPROBAR(motor.letra().pie == u"Himno 2 · 2 de 4"_s);
	motor.quitarLetra();

	// Una cámara que nunca contesta: se da por llegada por tiempo.
	{
		CamaraFalsa muda;
		muda.muda = true;
		configurar(p, [](Configuracion &x) { x.ptzEsperaS = 1; });
		conectar(p, muda, ConexionEstado::SinContestar);
		ponerPtz({YT});
		c.ejecutar(himno);
		COMPROBAR(c.corriendo() && terminada() && p.alAire() == p.id(u"PTZ"_s));
		motor.quitarLetra();
		configurar(p, [](Configuracion &x) { x.ptzEsperaS = 5; });
	}
	// Sin la cámara, el punto que la necesita se marca antes y no se lanza.
	configurar(p, [](Configuracion &x) { x.ptzIp.clear(); });
	auto *lista = en<QListWidget>(p.ventana.get(), u"cultoLista"_s);
	COMPROBAR(lista->item(0)->text().contains(u"⚠"_s));
	const QUuid puesto = p.alAire();
	c.irA(0);
	COMPROBAR(!c.corriendo() && !motor.hayLetra() && p.alAire() == puesto);
}

// Abre el menú del botón derecho de ese punto y pulsa la acción.
void delPunto(Programa &p, int fila, const QString &accion)
{
	auto *lista = en<QListWidget>(p.ventana.get(), u"cultoLista"_s);
	lista->scrollToItem(lista->item(fila));
	emit lista->customContextMenuRequested(lista->visualItemRect(lista->item(fila)).center());
	auto *menu = p.ventana->findChild<QMenu *>(u"menuPunto"_s);
	COMPROBAR(menu && menu->isVisible());
	if (!menu)
		return;
	en<QAction>(menu, accion)->trigger();
	menu->close();
	esperar(80);
}

void probarMenus(Programa &p)
{
	PanelCulto &c = p.ventana->culto();
	const auto puntos = [&c] { return c.culto().orden(c.culto().actual)->puntos; };
	elige(p, u"nuevoOrden"_s);
	for (const QString &texto : {u"Himno 1"_s, u"Oración"_s, u"Himno 2"_s})
		c.agregarEscrito(texto);
	const int n = int(puntos().size());
	COMPROBAR(n == 3);

	delPunto(p, 1, u"irPunto"_s);
	COMPROBAR(c.punto() == 1);
	p.r.texto = u"Anuncios"_s;
	delPunto(p, 1, u"editarPunto"_s);
	COMPROBAR(puntos().at(1).texto == u"Anuncios"_s && puntos().at(1).tipo == TipoPunto::Texto);
	p.r.texto = u"Una nota inventada"_s;
	delPunto(p, 1, u"notaPunto"_s);
	COMPROBAR(puntos().at(1).nota == u"Una nota inventada"_s);
	for (const DestinoCulto d : {DestinoCulto::YouTube, DestinoCulto::Sala, DestinoCulto::Ambas,
								 DestinoCulto::Habitual}) {
		delPunto(p, 0, u"destino:%1"_s.arg(int(d)));
		COMPROBAR(puntos().at(0).destino == d);
	}
	delPunto(p, 0, u"alLlegar:Himno"_s);
	COMPROBAR(puntos().at(0).automatizacion == c.culto().automatizaciones.first().id);
	delPunto(p, 0, u"alLlegar:nada"_s);
	COMPROBAR(puntos().at(0).automatizacion.isNull());
	delPunto(p, 0, u"duplicarPunto"_s);
	COMPROBAR(puntos().size() == 4 && puntos().at(1).himno == 1 && puntos().at(1).id != puntos().at(0).id);
	delPunto(p, 1, u"quitarPunto"_s);
	COMPROBAR(puntos().size() == 3 && puntos().at(1).texto == u"Anuncios"_s);
	delPunto(p, 1, u"subirPunto"_s);
	COMPROBAR(puntos().at(0).texto == u"Anuncios"_s);
	delPunto(p, 0, u"bajarPunto"_s);
	COMPROBAR(puntos().at(1).texto == u"Anuncios"_s);

	// Y las del engranaje que faltaban.
	p.r.texto = u"05-01-2027 Vigilia"_s;
	elige(p, u"datosOrden"_s);
	COMPROBAR(c.culto().orden(c.culto().actual)->nombre == u"Vigilia"_s &&
			  c.culto().orden(c.culto().actual)->fecha == QDate(2027, 1, 5));
	elige(p, u"agregar:Aviso"_s);
	elige(p, u"agregarAccion:Espera"_s);
	COMPROBAR(puntos().size() == 5 && puntos().at(3).tipo == TipoPunto::Entrada &&
			  puntos().at(4).tipo == TipoPunto::Automatizacion);
	const int ordenes = int(c.culto().ordenes.size());
	p.r.botones = {u"Borrar"_s};
	elige(p, u"borrarOrden"_s);
	COMPROBAR(int(c.culto().ordenes.size()) == ordenes - 1);
}

void probarLectura(Programa &p, const QString &base)
{
	PanelCulto &c = p.ventana->culto();
	const auto puntos = [&c] { return c.culto().orden(c.culto().actual)->puntos.size(); };
	const int antes = int(puntos());
	elige(p, u"desdeTexto"_s);
	QDialog *d = abierta(p, u"pegarPrograma"_s);
	COMPROBAR(d != nullptr);
	en<QPlainTextEdit>(d, u"textoPrograma"_s)->setPlainText(u"PROGRAMA\nHimno l\nOración\nHimno 888\nGénesis 1:2"_s);
	en<QPushButton>(d, u"leerTexto"_s)->click();
	esperar(100);
	d = abierta(p, u"revisarPrograma"_s);
	COMPROBAR(d && !d->isModal() && int(puntos()) == antes);
	// Lo dudoso, marcado; el título, para comparar.
	COMPROBAR(!en<QCheckBox>(d, u"incluir:0"_s)->isChecked());
	COMPROBAR(en<QLabel>(d, u"nota:1"_s)->property("duda").toBool() &&
			  en<QLabel>(d, u"nota:1"_s)->text().contains(u"Canción inventada 1"_s));
	COMPROBAR(en<QLabel>(d, u"nota:3"_s)->property("duda").toBool());
	auto *corregir = en<QLineEdit>(d, u"linea:3"_s);
	corregir->setText(u"Himno 6"_s);
	emit corregir->textEdited(corregir->text());
	COMPROBAR(!en<QLabel>(d, u"nota:3"_s)->property("duda").toBool());
	foto(d, "revisar texto");
	en<QPushButton>(d, u"agregarLeido"_s)->click();
	esperar(100);
	const QList<Punto> nuevos = c.culto().orden(c.culto().actual)->puntos.mid(antes);
	COMPROBAR(nuevos.size() == 4 && nuevos[0].himno == 1 && nuevos[2].himno == 6 &&
			  nuevos[3].tipo == TipoPunto::Lectura);
	p.deshacer();

	// Desde una foto de verdad, inventada, girada y con ruido.
	const QList<IdiomaLectura> idiomas = idiomasDeLectura();
	if (idiomas.isEmpty()) {
		std::printf("SE SALTA la lectura de fotos: este PC no tiene ningún idioma de lectura.\n");
		return;
	}
	const QString idioma = idiomaEspanol(idiomas).isEmpty() ? idiomas.first().etiqueta : idiomaEspanol(idiomas);
	std::printf("lectura de fotos en %s\n", qPrintable(idioma));
	const QString ruta = base + u"/programa.jpg"_s;
	COMPROBAR(programaDibujado(impreso, 5, 6000).save(ruta, "jpg", 80));
	QElapsedTimer t;
	t.start();
	c.leerFoto(ruta, idioma);
	// No detiene la ventana.
	COMPROBAR(t.elapsed() < 500 && c.leyendo());
	COMPROBAR(llega([&] { return !c.leyendo(); }, 60000));
	esperar(100);
	d = abierta(p, u"revisarPrograma"_s);
	COMPROBAR(d != nullptr && int(puntos()) == antes);
	if (!d)
		return;
	QStringList leidas;
	for (QLineEdit *l : d->findChildren<QLineEdit *>())
		leidas.append(l->text());
	std::printf("leído en %lld ms: %s\n", t.elapsed(), qPrintable(leidas.join(u" | "_s)));
	COMPROBAR(leidas.contains(u"Himno 3"_s) && leidas.contains(u"Himno 5"_s) && leidas.contains(u"Génesis 1:2"_s));
	foto(d, "revisar foto");
	d->close();
	// De lado, como sale de un teléfono.
	COMPROBAR(programaDibujado(impreso, 0, 1000).transformed(QTransform().rotate(90)).save(ruta));
	const LecturaFoto deLado = leerFoto(ruta, idioma);
	const QList<Propuesta> l = analizarPrograma(deLado.lineas);
	COMPROBAR(deLado.error.isEmpty() && std::ranges::any_of(l, [](const Propuesta &x) { return x.himno == 3; }));
	// Lo que no es una foto se explica.
	escribir(base + u"/roto.jpg"_s, "nada");
	COMPROBAR(!leerFoto(base + u"/roto.jpg"_s, idioma).error.isEmpty());
}

void retratar(Programa &p, const QSize &tamano)
{
	p.ventana->resize(tamano);
	p.ventana->culto().irA(1);
	esperar(900);
	auto *lista = en<QListWidget>(p.ventana.get(), u"cultoLista"_s);
	const auto cuantosSeVen = [&](const char *cuando) {
		lista->scrollToTop();
		esperar(100);
		int enteros = 0;
		for (int i = 0; i < lista->count(); ++i)
			{
			// Los largos se recortan con puntos: cuenta el alto.
			const QRect r = lista->visualItemRect(lista->item(i));
			enteros += r.top() >= 0 && r.bottom() < lista->viewport()->height();
		}
		std::printf("%dx%d %s: la lista del orden mide %d y enseña %d puntos\n", tamano.width(), tamano.height(),
					cuando, lista->viewport()->height(), enteros);
		COMPROBAR(lista->count() >= 4 && enteros >= 4);
	};
	cuantosSeVen("quieta");
	auto *lateral = en<QFrame>(p.ventana.get(), u"lateral"_s);
	// Todas las pestañas y los botones caben.
	for (QPushButton *b : lateral->findChildren<QPushButton *>())
		if (b->isVisible())
			COMPROBAR(b->mapTo(lateral, QPoint(b->width(), b->height())).x() <= lateral->width() &&
					  b->mapTo(lateral, QPoint(0, b->height())).y() <= lateral->height() &&
					  b->width() >= b->fontMetrics().horizontalAdvance(b->text()));
	foto(p.ventana.get(),
		 u"orden %1x%2"_s.arg(tamano.width()).arg(tamano.height()).toUtf8().constData());
	en<QAction>(p.ventana.get(), u"accion:Espera"_s)->trigger();
	esperar(100);
	COMPROBAR(p.ventana->culto().corriendo());
	cuantosSeVen("en marcha");
	p.ventana->culto().detener();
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
		std::this_thread::sleep_for(std::chrono::seconds(200));
		std::printf("La prueba no termina; la última comprobación fue la de la línea %d\n", ultimaLinea.load());
		std::_Exit(4);
	}).detach();

	QTemporaryDir temporal;
	const QString base = temporal.path();
	const QString configuracion = base + u"/configuracion"_s;
	probarImagen();
	{
		Himnario h(configuracion);
		COMPROBAR(h.importar(himnarioInventado(base, 8)).isEmpty());
		Biblia b;
		b.nombre = u"Inventada"_s;
		for (int v = 1; v <= 5; ++v)
			b.libros[1][1][v] = u"Versículo ficticio %1."_s.arg(v);
		COMPROBAR(Biblias(configuracion).guardar(b).isEmpty());
	}
	QString motivo;
	std::unique_ptr<Motor> motor = Motor::iniciar({base + u"/motor"_s, false}, &motivo);
	if (!motor) {
		std::printf("No arranca el motor: %s\n", qPrintable(motivo));
		return 1;
	}
	{
		Programa p(*motor, configuracion);
		motor->ponerTransicion(YT, Transicion::Corte);
		motor->ponerTransicion(SALA, Transicion::Corte);
		Proyecto proyecto;
		proyecto.agregar(entrada(u"General"_s, TipoContenido::Imagen, pintar(base + u"/general.png"_s, verde)));
		proyecto.agregar(entrada(u"PTZ"_s, TipoContenido::Imagen, pintar(base + u"/ptz.png"_s, azul)));
		proyecto.agregar(entrada(u"Aviso"_s, TipoContenido::Imagen, pintar(base + u"/aviso.png"_s, rojo)));
		proyecto.agregar(entrada(u"Roto"_s, TipoContenido::Imagen, base + u"/no-esta.png"_s));
		p.ventana->usarSinGuardar(proyecto, u"Culto"_s);
		p.ventana->resize(1440, 900);
		esperar(300);

		probarOrden(*motor, p);
		probarAutomatizaciones(*motor, p);
		probarLectura(p, base);
		probarMenus(p);
		retratar(p, {1440, 900});
		retratar(p, {1366, 768});
	}
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
