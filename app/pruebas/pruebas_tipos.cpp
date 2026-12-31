// Fotos, listas, cuenta regresiva, reloj y títulos, creados desde la ventana y
// mirados en los píxeles de lo que está al aire.

#include "tipos_comun.h"

namespace {

struct Medios {
	QStringList fotos;
	QString verde, azul, roja;
};

void probarFotos(Motor &motor, Programa &p, const Medios &m)
{
	p.r.archivos = m.fotos;
	agregar(p, TipoContenido::Fotos, [](QDialog *d) {
		foto(d, "fotos-crear");
		COMPROBAR(campo<QListWidget>(d, "lista")->count() == 3);
		campo<QSpinBox>(d, "fundido")->setValue(0);
	});
	const QString nombre = u"Fotos en secuencia"_s;
	const QUuid id = p.id(nombre);
	COMPROBAR(p.entrada(nombre)->contenido.elementos.size() == 3);

	// A mano: anterior y siguiente bajo el monitor y en el recuadro.
	lanzar(p, nombre);
	COMPROBAR(sale(motor, rojo));
	COMPROBAR(motor.medio(id).elemento == 1 && motor.medio(id).elementos == 3);
	esperar(400);
	foto(p.ventana.get(), "fotos-al-aire");
	COMPROBAR(motor.medio(id).elemento == 1);
	p.boton(p.recuadro(nombre), u"Siguiente"_s)->click();
	COMPROBAR(sale(motor, verde));
	monitor(p, "siguiente");
	COMPROBAR(sale(motor, azul));
	// Sin repetir, no da la vuelta.
	monitor(p, "siguiente");
	esperar(300);
	COMPROBAR(motor.medio(id).elemento == 3);
	monitor(p, "anterior");
	COMPROBAR(sale(motor, verde));
	p.boton(p.recuadro(nombre), u"Anterior"_s)->click();
	COMPROBAR(sale(motor, rojo));

	// Con tiempo y al terminar, negro.
	p.ajustes(nombre, [](QDialog *d) {
		bool visto = false;
		QTimer::singleShot(30, d, [d, &visto] {
			auto *dentro = d->findChild<QDialog *>(u"elementos"_s);
			visto = dentro && dentro->isVisible();
			if (dentro) {
				campo<QSpinBox>(dentro, "segundos")->setValue(1);
				dentro->accept();
			}
		});
		campo<QPushButton>(d, "contenidoTipo")->click();
		COMPROBAR(visto);
		campo<QComboBox>(d, "alTerminar")->setCurrentIndex(3);
		d->accept();
	});
	COMPROBAR(p.entrada(nombre)->contenido.ajustes[u"segundos"_s].toInt() == 1);
	COMPROBAR(p.entrada(nombre)->reproduccion.alTerminar == AlTerminar::Negro);

	// En previo no avanza.
	p.ventana->sesion().vaciar(YT);
	p.ventana->sesion().ponerEnPrevio(id);
	esperar(1600);
	COMPROBAR(motor.medio(id).elemento == 1 && !motor.medio(id).reproduciendo);

	QElapsedTimer t;
	t.start();
	lanzar(p, nombre);
	COMPROBAR(sale(motor, rojo, 800));
	COMPROBAR(sale(motor, verde, 2000));
	const qint64 segunda = t.elapsed();
	COMPROBAR(sale(motor, azul, 2000));
	const qint64 tercera = t.elapsed();
	COMPROBAR(sale(motor, negro, 2000));
	const qint64 final = t.elapsed();
	std::printf("fotos: segunda a %lld ms, tercera a %lld, negro a %lld\n", segunda, tercera, final);
	COMPROBAR(segunda > 800 && segunda < 1700);
	COMPROBAR(tercera - segunda > 700 && tercera - segunda < 1400);
	COMPROBAR(final - tercera > 700 && final - tercera < 2000);

	// Una desactivada se salta; el fundido se ve a medias.
	p.ajustes(nombre, [](QDialog *d) {
		QTimer::singleShot(30, d, [d] {
			auto *dentro = d->findChild<QDialog *>(u"elementos"_s);
			if (!dentro)
				return;
			campo<QSpinBox>(dentro, "segundos")->setValue(0);
			campo<QSpinBox>(dentro, "fundido")->setValue(1500);
			campo<QListWidget>(dentro, "lista")->item(1)->setCheckState(Qt::Unchecked);
			dentro->accept();
		});
		campo<QPushButton>(d, "contenidoTipo")->click();
		d->accept();
	});
	p.ventana->sesion().vaciar(YT);
	esperar(800);
	lanzar(p, nombre);
	COMPROBAR(sale(motor, rojo));
	monitor(p, "siguiente");
	COMPROBAR(llega(
		[&] {
			const QImage imagen = motor.capturar(YT);
			const QColor c = imagen.pixelColor(imagen.width() / 2, imagen.height() / 2);
			return c.red() > 50 && c.red() < 190 && c.blue() > 50 && c.blue() < 190 && c.green() < 60;
		},
		1400));
	COMPROBAR(sale(motor, azul, 2000));
	COMPROBAR(motor.medio(id).elemento == 3);
}

void probarLista(Motor &motor, Programa &p, const Medios &m)
{
	p.r.archivos = {m.verde, m.roja, m.azul};
	agregar(p, TipoContenido::Lista, [](QDialog *d) {
		campo<QListWidget>(d, "lista")->item(1)->setCheckState(Qt::Unchecked);
		// Ordenar: el azul primero y vuelve a su sitio.
		campo<QListWidget>(d, "lista")->setCurrentRow(2);
		campo<QPushButton>(d, "subir")->click();
		campo<QPushButton>(d, "bajar")->click();
		foto(d, "lista-crear");
	});
	const QString nombre = u"Lista de videos o audios"_s;
	const QUuid id = p.id(nombre);
	COMPROBAR(p.entrada(nombre)->contenido.elementos.at(2).ruta.endsWith(u"azul.mp4"_s));
	QElapsedTimer t;
	t.start();
	lanzar(p, nombre);
	COMPROBAR(sale(motor, verde));
	esperar(300);
	foto(p.ventana.get(), "lista-al-aire");
	COMPROBAR(sale(motor, azul, 3000));
	const qint64 cambio = t.elapsed();
	std::printf("lista: el segundo entra a %lld ms\n", cambio);
	COMPROBAR(cambio > 1200 && cambio < 2800);
	// Último cuadro: sin repetir se queda.
	esperar(2200);
	COMPROBAR(color(motor.capturar(YT), azul));
	COMPROBAR(!motor.medio(id).reproduciendo);
	monitor(p, "anterior");
	motor.reproducir(id, true);
	COMPROBAR(sale(motor, verde));
	monitor(p, "siguiente");
	COMPROBAR(sale(motor, azul));

	p.boton(p.recuadro(nombre), u"Repetir en bucle"_s)->click();
	esperar(60);
	COMPROBAR(p.entrada(nombre)->contenido.repetir);
	lanzar(p, nombre);
	motor.irA(id, 0);
	COMPROBAR(sale(motor, verde, 6000));
	COMPROBAR(sale(motor, azul, 4000));
	COMPROBAR(sale(motor, verde, 4000));
}

void probarCuenta(Motor &motor, Programa &p)
{
	agregar(p, TipoContenido::CuentaRegresiva, [](QDialog *d) {
		campo<QSpinBox>(d, "minutos")->setValue(0);
		campo<QSpinBox>(d, "segundos")->setValue(3);
		campo<QLineEdit>(d, "textoFinal")->setText(u"YA"_s);
		foto(d, "cuenta-crear");
	});
	const QString nombre = u"Cuenta regresiva"_s;
	const QUuid id = p.id(nombre);
	p.ajustes(nombre, [](QDialog *d) {
		campo<QComboBox>(d, "alTerminar")->setCurrentIndex(3);
		d->accept();
	});

	p.ventana->sesion().ponerEnPrevio(id);
	esperar(800);
	COMPROBAR(motor.medio(id).posicionMs == 0 && motor.medio(id).duracionMs == 3000);

	QElapsedTimer t;
	t.start();
	lanzar(p, nombre);
	COMPROBAR(llega([&] { return claros(motor.capturar(YT)) > 100; }));
	const QImage tres = motor.capturar(YT);
	foto(p.ventana.get(), "cuenta-al-aire");
	esperar(300);
	COMPROBAR(motor.capturar(YT) != tres);
	// Al llegar a cero, negro.
	COMPROBAR(llega([&] { return claros(motor.capturar(YT)) == 0; }, 4000));
	const qint64 fin = t.elapsed();
	std::printf("cuenta de 3 s: terminó a %lld ms\n", fin);
	COMPROBAR(fin > 2900 && fin < 4000);

	// Pausada no avanza.
	p.ventana->sesion().vaciar(YT);
	esperar(800);
	lanzar(p, nombre);
	esperar(500);
	motor.reproducir(id, false);
	const qint64 quieta = motor.medio(id).posicionMs;
	esperar(600);
	COMPROBAR(motor.medio(id).posicionMs == quieta && quieta > 300 && quieta < 1200);
	std::printf("cuenta pausada en %lld ms\n", quieta);
}

void probarRelojYTitulo(Motor &motor, Programa &p)
{
	agregar(p, TipoContenido::Reloj, [](QDialog *d) { campo<QCheckBox>(d, "conSegundos")->setChecked(true); });
	lanzar(p, u"Reloj"_s);
	COMPROBAR(llega([&] { return claros(motor.capturar(YT)) > 100; }));
	const QImage hora = motor.capturar(YT);
	COMPROBAR(llega([&] { return motor.capturar(YT) != hora; }, 1600));
	foto(p.ventana.get(), "reloj-al-aire");

	agregar(p, TipoContenido::Titulo, [](QDialog *d) {
		campo<QLineEdit>(d, "nombrePersona")->setText(u"Ana Pérez"_s);
		campo<QLineEdit>(d, "cargo")->setText(u"Pastora"_s);
		campo<QPushButton>(d, "agregarPersona")->click();
		campo<QLineEdit>(d, "nombrePersona")->setText(u"Luis Soto Barraza"_s);
		campo<QLineEdit>(d, "cargo")->setText(u"Director del coro"_s);
		campo<QListWidget>(d, "personas")->setCurrentRow(0);
		foto(d, "titulo-crear");
	});
	const QString nombre = u"Ana Pérez"_s;
	COMPROBAR(personas(p.entrada(nombre)->contenido.ajustes).size() == 2);
	const QColor franja(0x1f, 0x3a, 0x5f);
	lanzar(p, nombre);
	COMPROBAR(sale(motor, franja, 3000, 100, 990));
	COMPROBAR(color(motor.capturar(YT), negro, 960, 300));
	// Hasta que el fundido acabe y el texto esté dibujado.
	QImage ana;
	COMPROBAR(llega([&] {
		ana = motor.capturar(YT);
		esperar(300);
		return claros(ana) > 50 && ana == motor.capturar(YT);
	}));
	foto(p.ventana.get(), "titulo-al-aire");

	// Otra persona sin tocar el diseño, con el título al aire.
	p.menu(nombre, u"Luis Soto Barraza"_s, u"Persona"_s);
	COMPROBAR(llega([&] { return motor.capturar(YT) != ana; }));
	COMPROBAR(sale(motor, franja, 3000, 100, 990));
	p.deshacer();
	COMPROBAR(personaActual(p.entrada(nombre)->contenido.ajustes) == 0);
	const bool volvio = llega([&] { return motor.capturar(YT) == ana; });
	if (!volvio) {
		// Para saber si el texto quedó mal o solo tardó: se mira un rato más y se guarda lo que difiere.
		const bool tarde = llega([&] { return motor.capturar(YT) == ana; }, 10000);
		const QImage ahora = motor.capturar(YT);
		int puntos = 0, mayor = 0;
		for (int y = 0; y < ahora.height() && ahora.size() == ana.size(); ++y)
			for (int x = 0; x < ahora.width(); ++x) {
				const QRgb u = ahora.pixel(x, y), v = ana.pixel(x, y);
				const int d = std::max({std::abs(qRed(u) - qRed(v)), std::abs(qGreen(u) - qGreen(v)),
										std::abs(qBlue(u) - qBlue(v))});
				puntos += d > 0;
				mayor = std::max(mayor, d);
			}
		const QString destino = QDir::tempPath() + u"/titulo-"_s + QString::number(QCoreApplication::applicationPid());
		ana.save(destino + u"-antes.png"_s);
		ahora.save(destino + u"-despues.png"_s);
		std::printf("título tras deshacer: %s; difieren %d puntos, hasta %d niveles; %s-*.png\n",
					tarde ? "volvió tarde" : "no volvió", puntos, mayor, qPrintable(destino));
	}
	COMPROBAR(volvio);
}

void probarPiezaYGuardado(Motor &motor, Programa &p)
{
	const QString fotos = u"Fotos en secuencia"_s;
	p.r.botones = {u"Vacía"_s};
	p.boton(p.ventana.get(), u"Nueva composición"_s)->click();
	esperar(60);
	Editor *e = p.ventana->editor();
	COMPROBAR(e != nullptr);
	if (!e)
		return;
	// Desde la bóveda al lienzo, como cualquier otra entrada.
	QMimeData datos;
	datos.setData(u"application/x-transmision-entrada"_s, p.id(fotos).toByteArray());
	QDragEnterEvent entra({100, 100}, Qt::CopyAction, &datos, Qt::LeftButton, Qt::NoModifier);
	QApplication::sendEvent(&e->lienzo(), &entra);
	QDropEvent suelta({100, 100}, Qt::CopyAction, &datos, Qt::LeftButton, Qt::NoModifier);
	QApplication::sendEvent(&e->lienzo(), &suelta);
	esperar(200);
	COMPROBAR(e->copia().piezas.size() == 1 && e->copia().piezas.first().contenido.elementos.size() == 3);
	const QString comp = e->copia().nombre;
	p.boton(e, u"Listo"_s)->click();
	esperar(150);
	p.ventana->sesion().vaciar(YT);
	lanzar(p, comp);
	const QUuid id = p.id(comp);
	COMPROBAR(llega([&] { return motor.medio(id).elementos == 3; }));
	COMPROBAR(llega([&] { return claros(motor.capturar(YT)) == 0 && !motor.capturar(YT).isNull(); }));
	const QImage primera = motor.capturar(YT);
	monitor(p, "siguiente");
	COMPROBAR(llega([&] { return motor.capturar(YT) != primera; }, 3000));

	const Proyecto antes = p.proyecto();
	p.ventana->sesion().vaciar(YT);
	p.ventana->sesion().vaciar(SALA);
	COMPROBAR(p.ventana->close());
	p.reabrir();
	COMPROBAR(p.proyecto().entradas() == antes.entradas());
}

// Buscar, tamaños, plantillas de culto y «Llevar a otro PC».
void probarBoveda(Motor &motor, Programa &p, const Medios &m, const QString &base)
{
	const auto visibles = [&p] {
		int n = 0;
		for (QFrame *f : p.ventana->findChildren<QFrame *>(u"recuadro"_s))
			n += f->isVisible();
		return n;
	};
	const int todas = int(p.nombres().size());
	COMPROBAR(visibles() == todas);
	QLineEdit *buscar = p.ventana->findChild<QLineEdit *>(u"buscar"_s);
	COMPROBAR(buscar != nullptr);
	// Sin tildes ni mayúsculas.
	buscar->setText(u"ana perez"_s);
	esperar(60);
	COMPROBAR(visibles() == 1);
	foto(p.ventana.get(), "boveda-buscar");
	buscar->setText(u"no existe"_s);
	esperar(60);
	COMPROBAR(visibles() == 0);
	buscar->clear();
	esperar(60);
	COMPROBAR(visibles() == todas);

	const QStringList tamanos{u"Pequeños"_s, u"Medianos"_s, u"Grandes"_s};
	const int anchos[]{176, 200, 272};
	for (const int i : {0, 2}) {
		p.accion(p.ventana.get(), tamanos.at(i))->trigger();
		esperar(300);
		COMPROBAR(p.recuadro(u"Reloj"_s)->width() == anchos[i]);
		foto(p.ventana.get(), i ? "boveda-grande" : "boveda-pequena");
	}
	COMPROBAR(p.ventana->close());
	p.reabrir();
	COMPROBAR(p.recuadro(u"Reloj"_s)->width() == 272);

	p.r.texto = u"Culto de domingo"_s;
	p.accion(p.ventana.get(), u"Guardar como plantilla…"_s)->trigger();
	esperar(60);
	const QStringList guardadas = p.nombres();
	p.r.botones = {u"No guardar"_s};
	p.accion(p.ventana.get(), u"Nuevo"_s)->trigger();
	esperar(100);
	COMPROBAR(p.nombres().isEmpty());
	QMenu *plantillas = p.ventana->findChild<QMenu *>(u"plantillas"_s);
	COMPROBAR(plantillas != nullptr);
	emit plantillas->aboutToShow();
	p.accion(plantillas, u"Culto de domingo"_s)->trigger();
	esperar(150);
	COMPROBAR(p.nombres() == guardadas);

	// A otra carpeta, que después cambia de sitio y sin los originales.
	const QString destino = base + u"/memoria"_s;
	QDir().mkpath(destino + u"/Proyecto"_s);
	escribir(destino + u"/Proyecto/de antes.txt"_s, "no tocar");
	p.r.carpeta = destino;
	p.r.titulos.clear();
	p.accion(p.ventana.get(), u"Llevar a otro PC…"_s)->trigger();
	esperar(200);
	COMPROBAR(p.r.titulos.contains(u"Listo para llevar"_s));
	// No escribe sobre la carpeta que ya estaba.
	COMPROBAR(leer(destino + u"/Proyecto/de antes.txt"_s) == "no tocar");
	COMPROBAR(QFile::exists(destino + u"/Proyecto (2)/Proyecto (2).json"_s) ||
			  QFile::exists(destino + u"/Proyecto (2)/Proyecto.json"_s));
	const QString movida = base + u"/otro pc"_s;
	COMPROBAR(QDir().rename(destino + u"/Proyecto (2)"_s, movida));
	p.r.botones = {u"No guardar"_s};
	p.accion(p.ventana.get(), u"Nuevo"_s)->trigger();
	esperar(100);
	for (const QString &ruta : m.fotos + QStringList{m.verde, m.azul, m.roja})
		COMPROBAR(QFile::remove(ruta));
	p.r.archivo = movida + u"/Proyecto.json"_s;
	p.accion(p.ventana.get(), u"Abrir…"_s)->trigger();
	esperar(300);
	COMPROBAR(p.nombres() == guardadas);
	const Entrada *fotos = p.entrada(u"Fotos en secuencia"_s);
	COMPROBAR(fotos != nullptr);
	if (!fotos)
		return;
	for (const Elemento &e : fotos->contenido.elementos)
		COMPROBAR(e.ruta.startsWith(movida) && QFile::exists(e.ruta));
	lanzar(p, u"Lista de videos o audios"_s);
	COMPROBAR(llega([&] { return color(motor.capturar(YT), verde) || color(motor.capturar(YT), azul); }, 4000));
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
	const QList<QColor> colores{rojo, verde, azul};
	for (int i = 0; i < 3; ++i)
		m.fotos.append(pintar(base + u"/foto%1.png"_s.arg(i + 1), colores.at(i)));
	const auto video = [&](const QString &nombre, const QString &color) {
		const QString ruta = base + u'/' + nombre;
		COMPROBAR(hecho(QString::fromUtf8(FFMPEG),
						{u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s,
						 u"color=%1:s=320x180:r=30:d=1.6"_s.arg(color), u"-pix_fmt"_s, u"yuv420p"_s, ruta}));
		return ruta;
	};
	m.verde = video(u"verde.mp4"_s, u"0x00c800"_s);
	m.roja = video(u"roja.mp4"_s, u"0xdc0000"_s);
	m.azul = video(u"azul.mp4"_s, u"0x0000dc"_s);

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
		probarFotos(*motor, p, m);
		probarLista(*motor, p, m);
		probarCuenta(*motor, p);
		probarRelojYTitulo(*motor, p);
		probarPiezaYGuardado(*motor, p);
		probarBoveda(*motor, p, m, base);
	}
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
