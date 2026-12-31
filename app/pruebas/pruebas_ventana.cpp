// Pruebas de la ventana de verdad: se muestra sin quitar el foco, con una carpeta de
// configuración temporal, se maneja con eventos como los del ratón y se cierra sola.
// Las preguntas del sistema se contestan con las funciones inyectadas en «dialogos».

#include "programa.h"

#include "escritorio.h"

namespace {

struct Medios {
	QString carpeta, rojo, azul, verde, corto, largo, audio;
};

void probarAccionesBasicas(Motor &motor, const Medios &m, const QString &base)
{
	Programa p(motor, base + u"/basicas"_s);
	COMPROBAR(p.proyecto().entradas().isEmpty());

	// Soltar archivos; el rechazado se nombra una sola vez.
	const QString notas = m.carpeta + u"/notas.txt"_s;
	escribir(notas, "x");
	p.soltar({QUrl::fromLocalFile(m.rojo), QUrl::fromLocalFile(m.azul), QUrl::fromLocalFile(m.largo),
			  QUrl::fromLocalFile(notas)});
	COMPROBAR(p.nombres() == QStringList{u"rojo"_s, u"azul"_s, u"largo"_s});
	COMPROBAR(p.r.titulos.value(0) == u"Archivos no agregados"_s);
	COMPROBAR(p.r.textos.value(0).count(u"notas.txt"_s) == 1);

	// Los filtros del diálogo salen de la lista del núcleo.
	p.r.archivos = {m.audio};
	p.accion(p.ventana.get(), u"Video…"_s)->trigger();
	for (const QString &extension : extensiones(TipoContenido::Video))
		COMPROBAR(p.r.filtro.contains(u"*."_s + extension));
	COMPROBAR(p.r.filtro.contains(u"*.ts"_s) && p.r.filtro.contains(u"*.mpg"_s));
	COMPROBAR(filtroDeArchivos(TipoContenido::Imagen).contains(u"*.tiff"_s));
	COMPROBAR(filtroDeArchivos(TipoContenido::Audio).contains(u"*.opus"_s));
	COMPROBAR(p.entrada(u"tono"_s) != nullptr);
	p.r.texto = u"Bienvenidos"_s;
	p.accion(p.ventana.get(), u"Texto…"_s)->trigger();
	p.r.color = QColor(0, 0, 200);
	p.accion(p.ventana.get(), u"Color…"_s)->trigger();
	esperar(30);
	COMPROBAR(p.proyecto().entradas().size() == 6);

	// Clic, doble clic normal y lento.
	p.clic(u"rojo"_s);
	COMPROBAR(llega([&] { return p.ventana->sesion().previo() == p.id(u"rojo"_s); }));
	p.dobleClic(u"azul"_s);
	COMPROBAR(p.alAire(YT) == p.id(u"azul"_s) && p.alAire(SALA) == p.id(u"azul"_s));
	COMPROBAR(p.ventana->sesion().previo() == p.id(u"rojo"_s));
	p.dobleClic(u"largo"_s, 420);
	COMPROBAR(p.alAire(YT) == p.id(u"largo"_s));
	COMPROBAR(p.ventana->sesion().previo() == p.id(u"rojo"_s));
	COMPROBAR(p.ventana->sinSuspension() == false);

	// Fallo 1: un Corte que no cambia nada no afecta a lo siguiente.
	p.clic(u"largo"_s);
	esperar(380);
	p.boton(p.ventana.get(), u"Corte"_s)->click();
	p.dobleClic(u"azul"_s);
	COMPROBAR(motor.ultimaTransicion(YT) == Transicion::Fundido);
	p.clic(u"rojo"_s);
	esperar(380);
	p.boton(p.ventana.get(), u"Corte"_s)->click();
	COMPROBAR(p.alAire(YT) == p.id(u"rojo"_s) && motor.ultimaTransicion(YT) == Transicion::Corte);
	p.dobleClic(u"azul"_s);
	COMPROBAR(motor.ultimaTransicion(YT) == Transicion::Fundido);

	// Quitar algo al aire se rechaza.
	p.boton(p.recuadro(u"azul"_s), u"Quitar de la bóveda"_s)->click();
	esperar(30);
	COMPROBAR(p.entrada(u"azul"_s) != nullptr);

	// Quitar y deshacer.
	p.boton(p.recuadro(u"Bienvenidos"_s), u"Quitar de la bóveda"_s)->click();
	esperar(30);
	COMPROBAR(p.entrada(u"Bienvenidos"_s) == nullptr);
	p.deshacer();
	COMPROBAR(p.entrada(u"Bienvenidos"_s) != nullptr);

	// Reordenar arrastrando.
	const QStringList orden = p.nombres();
	p.soltar({}, p.id(orden.last()).toByteArray(), {20, 60});
	COMPROBAR(p.nombres().first() == orden.last());
	p.deshacer();
	COMPROBAR(p.nombres() == orden);

	// Menú del botón derecho.
	QStringList hay = p.menu(u"rojo"_s);
	for (const QString &opcion : {u"Renombrar…"_s, u"Duplicar"_s, u"Cambiar archivo…"_s, u"Mover al principio"_s,
								  u"Mover al final"_s, u"Mostrar en la carpeta"_s, u"Quitar"_s})
		COMPROBAR(hay.contains(opcion));
	p.r.texto = u"Fondo rojo"_s;
	p.menu(u"rojo"_s, u"Renombrar…"_s);
	COMPROBAR(p.entrada(u"Fondo rojo"_s) != nullptr);
	p.deshacer();
	COMPROBAR(p.entrada(u"rojo"_s) != nullptr);
	p.menu(u"rojo"_s, u"Duplicar"_s);
	COMPROBAR(p.entrada(u"rojo (copia)"_s) != nullptr);
	p.deshacer();
	COMPROBAR(p.entrada(u"rojo (copia)"_s) == nullptr);
	p.menu(u"largo"_s, u"Mover al principio"_s);
	COMPROBAR(p.nombres().first() == u"largo"_s);
	p.menu(u"largo"_s, u"Mover al final"_s);
	COMPROBAR(p.nombres().last() == u"largo"_s);
	p.deshacer();
	p.deshacer();
	COMPROBAR(p.nombres() == orden);
	p.menu(u"rojo"_s, u"Mostrar en la carpeta"_s);
	COMPROBAR(p.r.mostrado == m.rojo);
	p.menu(u"Bienvenidos"_s, u"Quitar"_s);
	COMPROBAR(p.entrada(u"Bienvenidos"_s) == nullptr);
	p.deshacer();

	// Cambiar el archivo de algo que está al aire pide confirmación.
	COMPROBAR(p.alAire() == p.id(u"azul"_s));
	p.r.archivo = m.verde;
	p.r.botones = {u"Cancelar"_s};
	p.menu(u"azul"_s, u"Cambiar archivo…"_s);
	COMPROBAR(p.entrada(u"azul"_s)->contenido.dato == m.azul);
	p.r.botones = {u"Cambiar"_s};
	p.menu(u"azul"_s, u"Cambiar archivo…"_s);
	COMPROBAR(p.entrada(u"azul"_s)->contenido.dato == m.verde);
	COMPROBAR(llega([&] { return centro(motor.ultimaMiniatura(p.id(u"azul"_s)), QColor(0, 200, 0)); }));
	p.deshacer();
	COMPROBAR(p.entrada(u"azul"_s)->contenido.dato == m.azul);

	// Ajustes de un video: aceptar guarda cada campo.
	const Entrada antes = *p.entrada(u"largo"_s);
	const auto rellenar = [](QDialog *d) {
		d->findChild<QLineEdit *>(u"nombre"_s)->setText(u"Testimonio"_s);
		auto *destino = d->findChild<QComboBox *>(u"destino"_s);
		destino->setCurrentIndex((destino->currentIndex() + 1) % destino->count());
		for (const QString &casilla : {u"sonido"_s, u"repetir"_s, u"empezar"_s, u"rebobinar"_s})
			d->findChild<QCheckBox *>(casilla)->toggle();
		d->findChild<QSlider *>(u"volumen"_s)->setValue(30);
		auto *final_ = d->findChild<QComboBox *>(u"alTerminar"_s);
		final_->setCurrentIndex(final_->count() - 1);
		d->findChild<QComboBox *>(u"siguiente"_s)->setCurrentIndex(0);
		d->findChild<QAbstractSpinBox *>(u"inicio"_s)->setProperty("value", 1);
		d->findChild<QAbstractSpinBox *>(u"fin"_s)->setProperty("value", 8);
	};
	p.clic(u"rojo"_s);
	p.dobleClic(u"rojo"_s);
	p.ajustes(u"largo"_s, [&](QDialog *d) {
		rellenar(d);
		d->reject();
	});
	COMPROBAR(*p.entrada(u"largo"_s) == antes);
	p.ajustes(u"largo"_s, [&](QDialog *d) {
		rellenar(d);
		d->accept();
	});
	const Entrada *despues = p.entrada(u"Testimonio"_s);
	COMPROBAR(despues != nullptr);
	if (despues) {
		const Contenido &c = despues->contenido;
		COMPROBAR(despues->destinoHabitual != antes.destinoHabitual);
		COMPROBAR(c.audio != antes.contenido.audio && c.repetir != antes.contenido.repetir);
		COMPROBAR(despues->reproduccion.empezarAlLanzar != antes.reproduccion.empezarAlLanzar);
		COMPROBAR(despues->reproduccion.rebobinarAlSalir != antes.reproduccion.rebobinarAlSalir);
		COMPROBAR(std::abs(c.volumen - 0.3) < 0.001 && c.inicioMs == 1000 && c.finMs == 8000);
		COMPROBAR(despues->reproduccion.alTerminar != antes.reproduccion.alTerminar);
		p.deshacer();
		COMPROBAR(*p.entrada(u"largo"_s) == antes);
	}
	p.ajustes(u"Bienvenidos"_s, [](QDialog *d) {
		d->findChild<QPlainTextEdit *>(u"texto"_s)->setPlainText(u"Feliz sábado"_s);
		d->accept();
	});
	COMPROBAR(p.entrada(u"Bienvenidos"_s)->contenido.dato == u"Feliz sábado"_s);
	p.r.color = QColor(200, 0, 0);
	p.ajustes(u"Color"_s, [](QDialog *d) {
		d->findChild<QPushButton *>(u"color"_s)->click();
		d->accept();
	});
	COMPROBAR(QColor(p.entrada(u"Color"_s)->contenido.dato) == QColor(200, 0, 0));
	p.r.archivo = m.verde;
	p.ajustes(u"azul"_s, [](QDialog *d) {
		d->findChild<QPushButton *>(u"archivo"_s)->click();
		d->accept();
	});
	COMPROBAR(p.entrada(u"azul"_s)->contenido.dato == m.verde);
	p.deshacer();

	// Volumen en el propio recuadro: se oye al arrastrar y es un solo paso.
	p.dobleClic(u"largo"_s);
	QPushButton *altavoz = p.recuadro(u"largo"_s)->findChild<QPushButton *>(u"sonido"_s);
	emit altavoz->customContextMenuRequested(QPoint(5, 5));
	auto *popup = p.ventana->findChild<QMenu *>(u"menuVolumen"_s);
	COMPROBAR(popup && popup->isVisible());
	if (popup) {
		auto *barra = popup->findChild<QSlider *>();
		barra->setValue(70);
		const double a70 = motor.volumenPuesto(p.id(u"largo"_s));
		barra->setValue(40);
		const double a40 = motor.volumenPuesto(p.id(u"largo"_s));
		COMPROBAR(std::abs(a70 - 0.7) < 0.01 && std::abs(a40 - 0.4) < 0.01);
		COMPROBAR(p.entrada(u"largo"_s)->contenido.volumen == 1.0);
		popup->close();
		esperar(60);
		COMPROBAR(std::abs(p.entrada(u"largo"_s)->contenido.volumen - 0.4) < 0.001);
		p.deshacer();
		COMPROBAR(p.entrada(u"largo"_s)->contenido.volumen == 1.0);
		COMPROBAR(std::abs(motor.volumenPuesto(p.id(u"largo"_s)) - 1.0) < 0.01);
	}

	// Monitores: recordar, no abrir sola en el principal, identificar.
	SalidaSala &sala = p.ventana->sala();
	COMPROBAR(!sala.abrirAlIniciar() && sala.monitorRecordado().isEmpty());
	sala.iniciar();
	COMPROBAR(!sala.visible());
	const QScreen *principal = QGuiApplication::primaryScreen();
	{
		QSettings s(p.configuracion + u"/ajustes.ini"_s, QSettings::IniFormat);
		s.setValue(u"sala/monitor"_s, QStringList{principal->name(), principal->manufacturer(), principal->model(),
												  principal->serialNumber()}
										  .join(u'|'));
		s.setValue(u"sala/alIniciar"_s, true);
	}
	p.reabrir();
	COMPROBAR(p.ventana->sala().abrirAlIniciar() && !p.ventana->sala().monitorRecordado().isEmpty());
	p.ventana->sala().iniciar();
	esperar(100);
	COMPROBAR(!p.ventana->sala().visible());
	const QList<QWidget *> carteles = p.ventana->sala().identificar(80);
	COMPROBAR(carteles.size() == QGuiApplication::screens().size());
	QList<QPointer<QWidget>> vivos(carteles.begin(), carteles.end());
	COMPROBAR(llega([&] { return std::ranges::all_of(vivos, [](const auto &w) { return w.isNull(); }); }));

	// Guardar y reabrir; tamaño y posición.
	const QStringList guardados = p.nombres();
	p.ventana->setGeometry(60, 80, 1300, 900);
	esperar(50);
	p.ventana->close();
	COMPROBAR(!p.ventana->isVisible());
	p.reabrir();
	COMPROBAR(p.nombres() == guardados);
	COMPROBAR(p.ventana->restaurarGeometria());
	esperar(50);
	COMPROBAR(p.ventana->size() == QSize(1300, 900));

	// Grabar impide la suspensión; el audio va a 192 kbps.
	p.boton(p.ventana.get(), u"Grabar"_s)->click();
	COMPROBAR(llega([&] { return motor.grabando(); }));
	COMPROBAR(llega([&] { return p.ventana->sinSuspension(); }));
	obs_encoder_t *aac = obs_get_encoder_by_name("audio de la grabación");
	COMPROBAR(aac != nullptr);
	if (aac) {
		obs_data_t *datos = obs_encoder_get_settings(aac);
		COMPROBAR(obs_data_get_int(datos, "bitrate") == 192);
		obs_data_release(datos);
		obs_encoder_release(aac);
	}

	// Fallo 3: grabando y sin nada al aire también se avisa al cambiar de proyecto.
	const QString otro = p.configuracion + u"/otro.json"_s;
	Proyecto vacio;
	vacio.agregar(nuevaEntrada(TipoContenido::Texto, u"Otro"_s, u"otro"_s));
	COMPROBAR(Almacen::guardar(vacio, otro).correcto);
	p.r.titulos.clear();
	p.r.textos.clear();
	p.r.botones = {u"Cancelar"_s};
	p.ventana->abrirRuta(otro);
	COMPROBAR(p.r.titulos.value(0) == u"Cambiar de proyecto"_s && p.r.textos.value(0).contains(u"grabando"_s));
	COMPROBAR(p.nombres() == guardados);
	p.r.botones = {u"Cancelar"_s};
	p.ventana->close();
	COMPROBAR(p.ventana->isVisible() && motor.grabando());
	p.r.botones = {u"Detener"_s};
	enGrabando(p, "detenerGrabacion");
	COMPROBAR(llega([&] { return !motor.grabando() && !p.ventana->sinSuspension(); }, 8000));
}

void probarGuardadoYApertura(Motor &motor, const Medios &m, const QString &base)
{
	Programa p(motor, base + u"/guardado"_s);
	const QString uno = p.configuracion + u"/uno.json"_s;
	p.soltar({QUrl::fromLocalFile(m.rojo)});
	p.r.guardar = uno;
	p.accion(p.ventana.get(), u"Guardar como…"_s)->trigger();
	COMPROBAR(p.ventana->ruta() == uno);

	// Fallo 2: reabrir el mismo proyecto con el guardado pendiente.
	p.r.texto = u"Cambiado"_s;
	p.menu(u"rojo"_s, u"Renombrar…"_s);
	p.ventana->abrirRuta(uno);
	esperar(30);
	COMPROBAR(p.entrada(u"Cambiado"_s) != nullptr);
	COMPROBAR(Almacen::cargar(uno).proyecto.entradas().value(0).nombre == u"Cambiado"_s);

	// Si no se puede guardar, se pregunta y no se pierde nada.
	QFile::setPermissions(uno, QFile::ReadOwner);
	p.r.texto = u"Sin sitio"_s;
	p.menu(u"Cambiado"_s, u"Renombrar…"_s);
	p.r.titulos.clear();
	p.r.botones = {u"Cancelar"_s};
	p.ventana->close();
	COMPROBAR(p.ventana->isVisible() && p.r.titulos.value(0) == u"No se pudo guardar"_s);
	p.r.titulos.clear();
	p.r.botones = {u"Cancelar"_s};
	p.ventana->abrirRuta(uno);
	COMPROBAR(p.r.titulos.value(0) == u"No se pudo guardar"_s && p.entrada(u"Sin sitio"_s) != nullptr);
	// Reintentar, con el archivo ya libre.
	p.r.botones = {u"Reintentar"_s};
	p.r.alPreguntar = [&] { QFile::setPermissions(uno, QFile::ReadOwner | QFile::WriteOwner); };
	p.ventana->close();
	p.r.alPreguntar = nullptr;
	COMPROBAR(!p.ventana->isVisible());
	COMPROBAR(Almacen::cargar(uno).proyecto.entradas().value(0).nombre == u"Sin sitio"_s);
	p.reabrir();

	// Guardar en otro sitio.
	const QString dos = p.configuracion + u"/dos.json"_s;
	QFile::setPermissions(uno, QFile::ReadOwner);
	p.r.texto = u"En otro sitio"_s;
	p.menu(u"Sin sitio"_s, u"Renombrar…"_s);
	p.r.guardar = dos;
	p.r.botones = {u"Guardar en otro sitio…"_s};
	p.ventana->close();
	COMPROBAR(!p.ventana->isVisible());
	COMPROBAR(Almacen::cargar(dos).proyecto.entradas().value(0).nombre == u"En otro sitio"_s);
	QFile::setPermissions(uno, QFile::ReadOwner | QFile::WriteOwner);
	p.reabrir();
	COMPROBAR(p.ventana->ruta() == dos);

	// El último proyecto no está al iniciar: no se pierde la referencia ni se escribe nada.
	const QString guardado = p.configuracion + u"/aparte.json"_s;
	const QString sinTitulo = p.configuracion + u"/sin titulo.json"_s;
	p.ventana.reset();
	COMPROBAR(QFile::rename(dos, guardado));
	const QByteArray antes = leer(sinTitulo);
	p.r.titulos.clear();
	p.r.botones = {u"Reintentar"_s, u"Seguir sin abrirlo"_s};
	p.abrir();
	COMPROBAR(p.r.titulos.size() == 2 && p.proyecto().entradas().isEmpty());
	p.soltar({QUrl::fromLocalFile(m.azul)});
	esperar(1700);
	COMPROBAR(!QFile::exists(dos) && leer(sinTitulo) == antes);
	p.r.botones = {u"No guardar"_s};
	p.ventana->close();
	COMPROBAR(!p.ventana->isVisible() && !QFile::exists(dos) && leer(sinTitulo) == antes);
	// Reintentar funciona en cuanto el archivo aparece.
	p.ventana.reset();
	p.r.botones = {u"Reintentar"_s};
	p.r.alPreguntar = [&] { QFile::rename(guardado, dos); };
	p.abrir();
	p.r.alPreguntar = nullptr;
	COMPROBAR(p.ventana->ruta() == dos && p.entrada(u"En otro sitio"_s) != nullptr);

	// Recientes: diez, el último primero.
	for (int i = 0; i < 12; ++i) {
		const QString ruta = p.configuracion + u"/r%1.json"_s.arg(i);
		COMPROBAR(Almacen::guardar(p.proyecto(), ruta).correcto);
		p.ventana->abrirRuta(ruta);
	}
	COMPROBAR(p.ventana->recientes().size() == 10);
	COMPROBAR(p.ventana->recientes().first().endsWith(u"r11.json"_s));
	COMPROBAR(p.ventana->recientes().last().endsWith(u"r2.json"_s));

	// Archivos que faltan: diálogo, buscar en una carpeta y el motor los reabre.
	const QString sitio = m.carpeta + u"/sitio"_s;
	QDir().mkpath(sitio + u"/dentro"_s);
	const QString foto = pintar(sitio + u"/foto.png"_s, QColor(200, 0, 0));
	const QString otra = pintar(sitio + u"/otra.png"_s, QColor(0, 200, 0));
	Proyecto con;
	con.agregarArchivos({foto, otra});
	const QString faltan = p.configuracion + u"/faltan.json"_s;
	COMPROBAR(Almacen::guardar(con, faltan).correcto);
	COMPROBAR(QFile::rename(foto, sitio + u"/dentro/foto.png"_s));
	COMPROBAR(QFile::rename(otra, sitio + u"/otra.guardada"_s));
	p.r.carpeta = sitio + u"/dentro"_s;
	int listados = 0;
	p.alDialogo([&](QDialog *d) {
		listados = d->findChild<QListWidget *>()->count();
		d->accept();
	});
	p.ventana->abrirRuta(faltan);
	COMPROBAR(listados == 2);
	COMPROBAR(p.entrada(u"foto"_s)->contenido.dato == sitio + u"/dentro/foto.png"_s);
	COMPROBAR(llega([&] { return centro(motor.ultimaMiniatura(p.id(u"foto"_s)), QColor(200, 0, 0)); }));
	// El otro vuelve a su sitio: desde el menú Proyecto.
	COMPROBAR(QFile::rename(sitio + u"/otra.guardada"_s, otra));
	p.accion(p.ventana.get(), u"Buscar archivos que faltan…"_s)->trigger();
	COMPROBAR(llega([&] { return centro(motor.ultimaMiniatura(p.id(u"otra"_s)), QColor(0, 200, 0)); }));
}

void probarRepetirYMiniaturas(Motor &motor, const Medios &m, const QString &base)
{
	Programa p(motor, base + u"/repetir"_s);
	p.soltar({QUrl::fromLocalFile(m.corto), QUrl::fromLocalFile(m.rojo)});
	const QUuid corto = p.id(u"corto"_s);

	// Fallo 6: repetir en algo que ya terminó al aire.
	p.dobleClic(u"corto"_s);
	COMPROBAR(llega([&] { return motor.medio(corto).reproduciendo; }));
	COMPROBAR(llega([&] { return !motor.medio(corto).reproduciendo; }, 6000));
	p.boton(p.recuadro(u"corto"_s), u"Repetir en bucle"_s)->click();
	esperar(600);
	COMPROBAR(motor.medio(corto).reproduciendo);
	COMPROBAR(p.boton(p.recuadro(u"corto"_s), u"Reproducir o pausar"_s)->text() ==
			  QString(QChar(Estilo::Icono::pausar)));

	// Solo se dibujan las visibles, y lo quieto no se redibuja.
	Proyecto muchas;
	for (int i = 0; i < 60; ++i)
		muchas.agregar(nuevaEntrada(TipoContenido::Texto, u"T%1"_s.arg(i), u"línea %1"_s.arg(i)));
	const QString ruta = p.configuracion + u"/muchas.json"_s;
	COMPROBAR(Almacen::guardar(muchas, ruta).correcto);
	p.r.botones = {u"Cambiar de proyecto"_s, u"No guardar"_s};
	p.ventana->abrirRuta(ruta);
	p.r.botones.clear();
	COMPROBAR(p.proyecto().entradas().size() == 60);
	const QUuid primera = p.id(u"T0"_s), ultima = p.id(u"T59"_s);
	esperar(2500);
	const int dibujadas = motor.miniaturasDibujadas(primera);
	COMPROBAR(dibujadas >= 1 && dibujadas <= 3);
	COMPROBAR(motor.miniaturasDibujadas(ultima) == 0);
	esperar(1000);
	COMPROBAR(motor.miniaturasDibujadas(primera) == dibujadas);
	auto *area = p.ventana->findChild<QScrollArea *>();
	area->verticalScrollBar()->setValue(area->verticalScrollBar()->maximum());
	COMPROBAR(llega([&] { return motor.miniaturasDibujadas(ultima) > 0; }));
}

void probarInstancia(Motor &, const QString &base)
{
	const QString carpeta = base + u"/instancia"_s;
	Instancia primera(carpeta);
	int llamadas = 0;
	primera.alLlamar = [&llamadas] { ++llamadas; };
	COMPROBAR(primera.principal());
	QProcess otra;
	sinVentana(otra);
	otra.start(QCoreApplication::applicationDirPath() + u"/transmision.exe"_s, {u"--config"_s, carpeta});
	COMPROBAR(llega([&] { return otra.state() == QProcess::NotRunning; }, 15000));
	COMPROBAR(otra.exitCode() == 0);
	COMPROBAR(llega([&] { return llamadas == 1; }));
	if (otra.state() != QProcess::NotRunning) {
		otra.kill();
		otra.waitForFinished(3000);
	}
}

} // namespace

int main(int argc, char *argv[])
{
	// Antes de crear nada: estas ventanas no pueden salir en el escritorio del usuario.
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
	m.carpeta = base + u"/medios"_s;
	QDir().mkpath(m.carpeta);
	m.rojo = pintar(m.carpeta + u"/rojo.png"_s, QColor(200, 0, 0));
	m.azul = pintar(m.carpeta + u"/azul.png"_s, QColor(0, 0, 200));
	m.verde = pintar(m.carpeta + u"/verde.png"_s, QColor(0, 200, 0));
	m.corto = m.carpeta + u"/corto.mp4"_s;
	m.largo = m.carpeta + u"/largo.mp4"_s;
	m.audio = m.carpeta + u"/tono.wav"_s;
	const QString ffmpeg = QString::fromUtf8(FFMPEG);
	const auto video = [&](const QString &ruta, const char *segundos) {
		return hecho(ffmpeg, {u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s,
							  u"color=red:s=320x180:r=30:d=%1"_s.arg(QString::fromLatin1(segundos)), u"-pix_fmt"_s,
							  u"yuv420p"_s, ruta});
	};
	COMPROBAR(video(m.corto, "1.5") && video(m.largo, "30"));
	COMPROBAR(hecho(ffmpeg, {u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s, u"sine=f=300:d=3"_s, m.audio}));

	QString motivo;
	const std::unique_ptr<Motor> motor = Motor::iniciar({base + u"/motor"_s, false}, &motivo);
	if (!motor) {
		std::printf("No arranca el motor: %s\n", qPrintable(motivo));
		return 1;
	}
	probarAccionesBasicas(*motor, m, base);
	probarGuardadoYApertura(*motor, m, base);
	probarRepetirYMiniaturas(*motor, m, base);
	probarInstancia(*motor, base);

	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
