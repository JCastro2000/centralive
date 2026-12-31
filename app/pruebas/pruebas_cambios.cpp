// Volver a lanzar lo terminado, deshacer, «Llevar a otro PC» en marcha y lo que
// quedaba por mirar de los tipos de entrada.

#include "tipos_comun.h"

#include "oido.h"

#include <QProgressDialog>
#include <QTime>

#include <atomic>

namespace {

struct Medios {
	QString roja, largo, tono, otroTono, mascara;
};

// Lo que terminó empieza de nuevo al lanzarlo.
void probarRelanzar(Motor &motor, Programa &p, const Medios &m)
{
	p.soltar({QUrl::fromLocalFile(m.roja)});
	const QString video = u"roja"_s;
	const QUuid id = p.id(video);
	lanzar(p, video);
	COMPROBAR(sale(motor, rojo));
	COMPROBAR(llega([&] { return !motor.medio(id).reproduciendo; }, 4000));
	COMPROBAR(motor.medio(id).posicionMs > 1000);
	lanzar(p, video);
	COMPROBAR(llega([&] { return motor.medio(id).reproduciendo && motor.medio(id).posicionMs < 700; }, 1500));
	// A medias sigue donde estaba.
	esperar(400);
	motor.reproducir(id, false);
	const qint64 donde = motor.medio(id).posicionMs;
	lanzar(p, video);
	esperar(200);
	COMPROBAR(!motor.medio(id).reproduciendo && std::abs(motor.medio(id).posicionMs - donde) < 200);

	agregar(p, TipoContenido::CuentaRegresiva, [](QDialog *d) {
		campo<QSpinBox>(d, "minutos")->setValue(0);
		campo<QSpinBox>(d, "segundos")->setValue(1);
	});
	const QString cuenta = u"Cuenta regresiva"_s;
	p.ajustes(cuenta, [](QDialog *d) {
		campo<QComboBox>(d, "alTerminar")->setCurrentIndex(3);
		d->accept();
	});
	lanzar(p, cuenta);
	COMPROBAR(llega([&] { return p.ventana->sesion().enNegro(YT); }, 3000));
	lanzar(p, cuenta);
	COMPROBAR(!p.ventana->sesion().enNegro(YT));
	COMPROBAR(llega([&] { return motor.medio(p.id(cuenta)).reproduciendo; }, 600));
	COMPROBAR(llega([&] { return p.ventana->sesion().enNegro(YT); }, 3000));
	p.ventana->sesion().ponerNegro(YT, false);
	p.ventana->sesion().vaciar(YT);
	p.boton(p.recuadro(cuenta), u"Quitar de la bóveda"_s)->click();
	esperar(150);
}

void probarCuentaHastaHora(Motor &motor, Programa &p)
{
	const QString hora = QTime::currentTime().addSecs(5).toString(u"H:mm:ss"_s);
	agregar(p, TipoContenido::CuentaRegresiva, [&hora](QDialog *d) {
		campo<QComboBox>(d, "modo")->setCurrentIndex(1);
		campo<QLineEdit>(d, "hora")->setText(hora);
		campo<QLineEdit>(d, "textoFinal")->setText(u"EMPEZAMOS"_s);
	});
	const QString nombre = p.nombres().last();
	const QUuid id = p.id(nombre);
	p.ajustes(nombre, [](QDialog *d) {
		campo<QComboBox>(d, "alTerminar")->setCurrentIndex(3);
		d->accept();
	});
	QElapsedTimer t;
	t.start();
	lanzar(p, nombre);
	COMPROBAR(llega([&] { return claros(motor.capturar(YT)) > 100; }, 1500));
	COMPROBAR(llega([&] { return p.ventana->sesion().enNegro(YT); }, 6000));
	const int desfase = QTime::fromString(hora, u"H:mm:ss"_s).msecsTo(QTime::currentTime());
	std::printf("cuenta hasta una hora: terminó %d ms después de la hora (%lld ms tras lanzarla)\n", desfase, t.elapsed());
	COMPROBAR(desfase > -300 && desfase < 1200);
	COMPROBAR(p.ventana->sesion().alAire(YT) == id);
	// Una hora que ya pasó no dispara nada.
	p.ventana->sesion().vaciar(YT);
	p.ventana->sesion().ponerNegro(YT, false);
	esperar(900);
	lanzar(p, nombre);
	esperar(800);
	COMPROBAR(!p.ventana->sesion().enNegro(YT));
	p.ventana->sesion().vaciar(YT);
	p.boton(p.recuadro(nombre), u"Quitar de la bóveda"_s)->click();
	esperar(150);
}

void probarListaDeAudios(Programa &p, const Medios &m)
{
	Oido oido;
	const audio_convert_info formato = {48000, AUDIO_FORMAT_FLOAT_PLANAR, SPEAKERS_STEREO, false};
	obs_add_raw_audio_callback(0, &formato, Oido::recibir, &oido);
	p.r.archivos = {m.tono, m.otroTono};
	agregar(p, TipoContenido::Lista, [](QDialog *) {});
	const QString nombre = p.nombres().last();
	const QUuid id = p.id(nombre);
	const QUuid antes = p.alAire();
	p.boton(p.recuadro(nombre), u"Sonar"_s)->click();
	QElapsedTimer t;
	t.start();
	COMPROBAR(llega([&] { return oido.tono(500) > 0.03; }, 2000));
	COMPROBAR(oido.tono(900) < 0.01);
	// No ocupa la imagen.
	COMPROBAR(p.alAire() == antes);
	COMPROBAR(llega([&] { return oido.tono(900) > 0.03; }, 3000));
	std::printf("lista de audios: el segundo suena a %lld ms\n", t.elapsed());
	COMPROBAR(llega([&] { return oido.tono(900) < 0.005 && oido.tono(500) < 0.005; }, 3000));
	// Terminada, «Sonar» otra vez (quitar y volver a poner) la empieza de nuevo.
	if (p.ventana->sesion().suena(id))
		p.ventana->sesion().detenerAudio(id);
	p.ventana->sesion().lanzar(id);
	COMPROBAR(llega([&] { return oido.tono(500) > 0.03; }, 2000));
	p.ventana->sesion().detenerAudio(id);

	// Un audio como pieza de una composición suena con ella.
	p.r.botones = {u"Vacía"_s};
	p.boton(p.ventana.get(), u"Nueva composición"_s)->click();
	esperar(60);
	Editor *e = p.ventana->editor();
	COMPROBAR(e != nullptr);
	if (e) {
		QMimeData datos;
		datos.setUrls({QUrl::fromLocalFile(m.tono)});
		QDragEnterEvent entra({100, 100}, Qt::CopyAction, &datos, Qt::LeftButton, Qt::NoModifier);
		QApplication::sendEvent(&e->lienzo(), &entra);
		QDropEvent suelta({100, 100}, Qt::CopyAction, &datos, Qt::LeftButton, Qt::NoModifier);
		QApplication::sendEvent(&e->lienzo(), &suelta);
		esperar(200);
		COMPROBAR(e->copia().piezas.size() == 1);
		const QString comp = e->copia().nombre;
		p.boton(e, u"Listo"_s)->click();
		esperar(400);
		COMPROBAR(oido.tono(500) < 0.01);
		lanzar(p, comp);
		COMPROBAR(llega([&] { return oido.tono(500) > 0.03; }, 2500));
		p.ventana->sesion().vaciar(YT);
		p.ventana->sesion().vaciar(SALA);
		p.ventana->sesion().seguirYouTube(SALA, true);
		COMPROBAR(llega([&] { return oido.tono(500) < 0.005; }, 2500));
	}
	obs_remove_raw_audio_callback(0, Oido::recibir, &oido);
}

void probarTitulosYDeshacer(Motor &motor, Programa &p)
{
	const int antes = int(p.nombres().size());
	agregar(p, TipoContenido::Titulo, [](QDialog *d) {
		campo<QLineEdit>(d, "nombrePersona")->setText(u"MMMMMMMM"_s);
		campo<QLineEdit>(d, "cargo")->setText(u"MMMMMMMM"_s);
		campo<QComboBox>(d, "plantilla")->setCurrentIndex(1);
	});
	const QString nombre = p.nombres().last();
	const QColor franja(0x1f, 0x3a, 0x5f);
	lanzar(p, nombre);
	// Centrado: letras en medio y nada abajo.
	COMPROBAR(llega([&] { return claros(motor.capturar(YT)) > 100; }));
	esperar(700);
	COMPROBAR(color(motor.capturar(YT), negro, 100, 990));
	foto(p.ventana.get(), "titulo-centrado");
	p.ajustes(nombre, [](QDialog *d) {
		QTimer::singleShot(30, d, [d] {
			if (auto *dentro = d->findChild<QDialog *>(u"titulo"_s)) {
				campo<QComboBox>(dentro, "plantilla")->setCurrentIndex(2);
				dentro->accept();
			}
		});
		campo<QPushButton>(d, "contenidoTipo")->click();
		d->accept();
	});
	// Al costado: la franja ocupa el tercio izquierdo.
	COMPROBAR(sale(motor, franja, 3000, 100, 100));
	COMPROBAR(color(motor.capturar(YT), franja, 600, 1000));
	COMPROBAR(color(motor.capturar(YT), negro, 700, 1000));
	foto(p.ventana.get(), "titulo-costado");

	p.deshacer();
	COMPROBAR(p.entrada(nombre)->contenido.ajustes[u"plantilla"_s].toString() == u"centrado"_s);
	COMPROBAR(sale(motor, negro, 3000, 100, 100));
	p.ventana->sesion().vaciar(YT);
	esperar(900);
	p.deshacer();
	COMPROBAR(p.nombres().size() == antes);
}

// Reloj, lista, cuenta y título como piezas de una composición.
void probarPiezas(Motor &motor, Programa &p)
{
	const QColor franja(0x1f, 0x3a, 0x5f);
	const QStringList fuentes{p.nombres().filter(u"Lista"_s).value(1), p.nombres().filter(u"Reloj"_s).value(0),
							  u"Cuenta regresiva"_s, p.nombres().filter(u"Persona"_s).value(0)};
	for (const QString &origen : fuentes) {
		const QUuid de = p.id(origen);
		p.r.botones = {u"Vacía"_s};
		p.boton(p.ventana.get(), u"Nueva composición"_s)->click();
		esperar(60);
		Editor *e = p.ventana->editor();
		COMPROBAR(e != nullptr);
		if (!e)
			return;
		QMimeData datos;
		datos.setData(u"application/x-transmision-entrada"_s, de.toByteArray());
		QDragEnterEvent entra({100, 100}, Qt::CopyAction, &datos, Qt::LeftButton, Qt::NoModifier);
		QApplication::sendEvent(&e->lienzo(), &entra);
		QDropEvent suelta({100, 100}, Qt::CopyAction, &datos, Qt::LeftButton, Qt::NoModifier);
		QApplication::sendEvent(&e->lienzo(), &suelta);
		esperar(200);
		COMPROBAR(e->copia().piezas.size() == 1);
		const QString comp = e->copia().nombre;
		p.boton(e, u"Listo"_s)->click();
		esperar(150);
		lanzar(p, comp);
		const TipoContenido tipo = p.entrada(origen)->contenido.tipo;
		bool bien = false;
		if (tipo == TipoContenido::Lista)
			bien = llega([&] { return motor.medio(p.id(comp)).elementos == 2; });
		else if (tipo == TipoContenido::Titulo)
			bien = sale(motor, franja, 3000, 100, 990);
		else
			bien = llega([&] { return claros(motor.capturar(YT)) > 100; });
		if (!bien)
			std::printf("  la pieza «%s» no se ve\n", qPrintable(origen));
		COMPROBAR(bien);
		if (tipo == TipoContenido::CuentaRegresiva) {
			const QImage al = motor.capturar(YT);
			COMPROBAR(llega([&] { return motor.capturar(YT) != al; }, 2000));
		}
		p.ventana->sesion().vaciar(YT);
		esperar(100);
	}
}

// La copia va aparte: el programa sigue, no se deja cerrar ni cambiar, y se cancela.
void probarLlevar(Motor &motor, Programa &p, const QString &base)
{
	// Un filtro con una máscara: también tiene que viajar.
	const Proyecto antes = p.proyecto();
	const QString destino = base + u"/memoria"_s;
	QDir().mkpath(destino);
	escribir(destino + u"/de antes.txt"_s, "no tocar");

	std::atomic<bool> suelta = false;
	std::atomic<int> partes = 0;
	p.ventana->dialogos.alCopiarParte = [&] {
		++partes;
		while (!suelta)
			QThread::msleep(5);
	};
	p.r.carpeta = destino;
	p.accion(p.ventana.get(), u"Llevar a otro PC…"_s)->trigger();
	COMPROBAR(llega([&] { return partes > 0; }));
	auto *espera = p.ventana->findChild<QProgressDialog *>(u"copiando"_s);
	COMPROBAR(espera && espera->isVisible() && !espera->isModal());
	COMPROBAR(!p.ventana->close() && p.ventana->isVisible());
	p.r.botones = {u"No guardar"_s};
	p.accion(p.ventana.get(), u"Nuevo"_s)->trigger();
	esperar(100);
	COMPROBAR(p.proyecto().entradas() == antes.entradas());
	p.r.botones.clear();
	// El culto sigue: se puede lanzar y la imagen cambia.
	lanzar(p, u"Cuenta regresiva"_s);
	COMPROBAR(llega([&] { return claros(motor.capturar(YT)) > 100; }));
	foto(p.ventana.get(), "llevar-copiando");
	p.ventana->sesion().vaciar(YT);
	espera->findChild<QPushButton *>()->click();
	suelta = true;
	COMPROBAR(llega([&] { return !p.ventana->findChild<QProgressDialog *>(u"copiando"_s); }, 5000));
	// Solo se borra lo que creó la copia.
	COMPROBAR(QDir(destino).entryList(QDir::AllEntries | QDir::NoDotAndDotDot) == QStringList{u"de antes.txt"_s});

	p.ventana->dialogos.alCopiarParte = {};
	p.r.titulos.clear();
	p.accion(p.ventana.get(), u"Llevar a otro PC…"_s)->trigger();
	COMPROBAR(llega([&] { return p.r.titulos.contains(u"Listo para llevar"_s); }, 8000));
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

	QTemporaryDir temporal;
	const QString base = temporal.path();
	Medios m;
	const auto generar = [&](const QString &nombre, const QStringList &entrada) {
		const QString ruta = base + u'/' + nombre;
		COMPROBAR(hecho(QString::fromUtf8(FFMPEG),
						QStringList{u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s} + entrada + QStringList{ruta}));
		return ruta;
	};
	m.roja = generar(u"roja.mp4"_s, {u"color=0xdc0000:s=320x180:r=30:d=1.6"_s, u"-pix_fmt"_s, u"yuv420p"_s});
	m.tono = generar(u"tono.wav"_s, {u"sine=f=500:sample_rate=48000:d=1.5"_s});
	m.otroTono = generar(u"otro.wav"_s, {u"sine=f=900:sample_rate=48000:d=1.5"_s});

	std::thread([] {
		std::this_thread::sleep_for(std::chrono::seconds(100));
		std::printf("La prueba no termina; la última comprobación fue la de la línea %d\n", ultimaLinea.load());
		std::_Exit(4);
	}).detach();

	QString motivo;
	const std::unique_ptr<Motor> motor = Motor::iniciar({base + u"/motor"_s, false}, &motivo);
	if (!motor) {
		std::printf("No arranca el motor: %s\n", qPrintable(motivo));
		return 1;
	}
	{
		Programa p(*motor, base + u"/configuracion"_s);
		motor->ponerTransicion(YT, Transicion::Corte);
		probarRelanzar(*motor, p, m);
		probarCuentaHastaHora(*motor, p);
		probarListaDeAudios(p, m);
		agregar(p, TipoContenido::Reloj, [](QDialog *) {});
		agregar(p, TipoContenido::Titulo, [](QDialog *d) {
			campo<QLineEdit>(d, "nombrePersona")->setText(u"Persona"_s);
		});
		probarTitulosYDeshacer(*motor, p);
		// Para ponerlos como piezas.
		agregar(p, TipoContenido::CuentaRegresiva, [](QDialog *) {});
		p.r.archivos = {m.roja, m.roja};
		agregar(p, TipoContenido::Lista, [](QDialog *) {});
		probarPiezas(*motor, p);
		probarLlevar(*motor, p, base);
	}
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
