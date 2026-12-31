// Presentaciones, ventanas, entrada de audio y cámara por red. Nada del escritorio
// del usuario: solo ventanas y medios que crea la propia prueba.

#include "tipos_comun.h"

#include "clave.h"
#include "pantallas.h"
#include "pdf.h"
#include "proceso.h"

#include <QProcess>
#include <QTcpServer>
#include <QSet>
#include <QTcpSocket>
#include <QUdpSocket>

#include <windows.h>


namespace {

void probarPresentacion(Motor &motor, Programa &p, const QString &base)
{
	const QString ruta = crearPdf(base + u"/culto.pdf"_s, {rojo, verde, azul});
	p.r.archivo = ruta;
	QElapsedTimer t;
	t.start();
	p.accion(p.ventana.get(), u"Presentación…"_s)->trigger();
	esperar(20);
	const QString nombre = u"culto"_s;
	const QUuid id = p.id(nombre);
	COMPROBAR(t.elapsed() < 500);
	lanzar(p, nombre);
	COMPROBAR(sale(motor, rojo, 5000));
	std::printf("pdf: la primera lámina al aire a %lld ms\n", t.elapsed());
	COMPROBAR(motor.medio(id).elemento == 1 && motor.medio(id).elementos == 3);
	monitor(p, "siguiente");
	COMPROBAR(sale(motor, verde));
	p.boton(p.recuadro(nombre), u"Siguiente"_s)->click();
	COMPROBAR(sale(motor, azul));
	esperar(200);
	foto(p.ventana.get(), "pdf-al-aire");
	// Nítida a 1080p: las rayas de dos puntos se distinguen una de otra.
	const QImage imagen = motor.capturar(YT);
	COMPROBAR(imagen.width() > 0);
	int cambios = 0;
	bool claro = false;
	for (int x = 0; x < imagen.width(); ++x) {
		const bool ahora = imagen.pixelColor(x, 850 * imagen.height() / 1080).green() > 128;
		cambios += ahora != claro;
		claro = ahora;
	}
	std::printf("pdf: %d bordes en las rayas, con la captura de %dx%d\n", cambios, imagen.width(), imagen.height());
	COMPROBAR(cambios >= 40);
	monitor(p, "anterior");
	COMPROBAR(sale(motor, verde));
	// Ir a una lámina desde el número.
	monitor(p, "cual");
	auto *menu = p.ventana->findChild<QMenu *>(u"menuLaminas"_s);
	COMPROBAR(menu && menu->actions().size() == 3);
	if (menu) {
		menu->actions().at(0)->trigger();
		menu->close();
	}
	COMPROBAR(sale(motor, rojo));
	// Cambiar de sitio no la devuelve al principio.
	motor.irAElemento(id, 2);
	p.ventana->sesion().vaciar(YT);
	esperar(900);
	lanzar(p, nombre);
	COMPROBAR(sale(motor, azul));
	p.ventana->sesion().vaciar(YT);

	// Como pieza de una composición: la lámina elegida y siguiente bajo el monitor.
	p.r.botones = {u"Vacía"_s};
	p.boton(p.ventana.get(), u"Nueva composición"_s)->click();
	esperar(60);
	if (Editor *e = p.ventana->editor()) {
		QMimeData datos;
		datos.setData(u"application/x-transmision-entrada"_s, id.toByteArray());
		QDragEnterEvent entra({100, 100}, Qt::CopyAction, &datos, Qt::LeftButton, Qt::NoModifier);
		QApplication::sendEvent(&e->lienzo(), &entra);
		QDropEvent suelta({100, 100}, Qt::CopyAction, &datos, Qt::LeftButton, Qt::NoModifier);
		QApplication::sendEvent(&e->lienzo(), &suelta);
		esperar(200);
		const QString comp = e->copia().nombre;
		p.boton(e, u"Listo"_s)->click();
		esperar(150);
		lanzar(p, comp);
		COMPROBAR(sale(motor, rojo, 5000));
		monitor(p, "siguiente");
		COMPROBAR(sale(motor, verde));
		p.ventana->sesion().vaciar(YT);
	} else {
		COMPROBAR(false);
	}

	// Un archivo que no es un PDF: aviso, sin caerse.
	escribir(base + u"/roto.pdf"_s, "esto no es un PDF");
	p.r.archivo = base + u"/roto.pdf"_s;
	p.accion(p.ventana.get(), u"Presentación…"_s)->trigger();
	COMPROBAR(llega(
		[&] {
			for (QLabel *l : p.ventana->findChildren<QLabel *>())
				if (l->text().contains(u"No se pudo mostrar"_s))
					return true;
			return false;
		},
		5000));
}

// Una ventana de Windows corriente, pintada de rojo, en el escritorio de la prueba.
HWND ventanaDePrueba(COLORREF color)
{
	// La clase se registra una vez: al volver a abrirla es «la misma ventana».
	const std::wstring clase = L"PruebaDeCaptura1";
	WNDCLASSW c = {};
	c.lpfnWndProc = DefWindowProcW;
	c.hInstance = GetModuleHandleW(nullptr);
	c.hbrBackground = CreateSolidBrush(color);
	c.lpszClassName = clase.c_str();
	RegisterClassW(&c);
	const HWND h = CreateWindowExW(0, clase.c_str(), L"Ventana de prueba", WS_POPUP, 50, 50, 640, 360, nullptr,
								   nullptr, c.hInstance, nullptr);
	ShowWindow(h, SW_SHOWNOACTIVATE);
	UpdateWindow(h);
	return h;
}

bool avisado(Programa &p, const QString &parte, int ms = 3000)
{
	return llega(
		[&] {
			for (QLabel *l : p.ventana->findChildren<QLabel *>())
				if (l->text().contains(parte))
					return true;
			return false;
		},
		ms);
}

void probarVentanaYPantalla(Motor &motor, Programa &p)
{
	const HWND ventana = ventanaDePrueba(RGB(220, 0, 0));
	// La lista del programa deja fuera las suyas: aquí se da la de prueba.
	p.ventana->dialogos.ventanas = [] {
		return QList<Motor::Camara>{
			{u"Ventana de prueba"_s, u"Ventana de prueba\nPruebaDeCaptura1\npruebas_fuentes.exe"_s}};
	};
	agregar(p, TipoContenido::Ventana, [](QDialog *d) {
		COMPROBAR(campo<QComboBox>(d, "cual")->count() == 1);
		foto(d, "ventana-crear");
	});
	lanzar(p, u"Ventana"_s);
	QElapsedTimer t;
	t.start();
	COMPROBAR(sale(motor, rojo, 6000));
	std::printf("ventana: imagen a %lld ms\n", t.elapsed());
	foto(p.ventana.get(), "ventana-al-aire");

	// Se cierra y se vuelve a abrir: se recupera sola.
	DestroyWindow(ventana);
	COMPROBAR(sale(motor, negro, 3000));
	const HWND otra = ventanaDePrueba(RGB(220, 0, 0));
	COMPROBAR(sale(motor, rojo, 4000));
	DestroyWindow(otra);
	p.ventana->sesion().vaciar(YT);

	// Una pantalla que no está: aviso, y ninguna captura del escritorio.
	agregar(p, TipoContenido::Pantalla, [](QDialog *) {});
	COMPROBAR(avisado(p, u"no está conectada"_s));
}

void probarEntradaDeAudio(Programa &p)
{
	agregar(p, TipoContenido::EntradaAudio, [](QDialog *d) { foto(d, "audio-crear"); });
	const QString nombre = u"Entrada de audio"_s;
	COMPROBAR(avisado(p, u"no está conectado"_s));
	// Siempre en la mezcla: no se lanza. Nace cerrada y la abre quien opera.
	const QUuid id = p.id(nombre);
	COMPROBAR(!p.ventana->sesion().lanzar(id));
	COMPROBAR(!p.entrada(nombre)->contenido.audio);
	const auto boton = [&p, &nombre] { return p.recuadro(nombre)->findChild<QPushButton *>(u"abrirAudio"_s); };
	COMPROBAR(boton() && boton()->text() == u"Silenciado"_s);
	foto(p.ventana.get(), "audio-silenciado");
	boton()->click();
	esperar(80);
	COMPROBAR(p.entrada(nombre)->contenido.audio);
	COMPROBAR(boton() && boton()->text() == u"ABIERTO: al aire"_s);
	foto(p.ventana.get(), "audio-abierto");

	// Abierta, pero la copia y la pieza nacen cerradas.
	Proyecto copia = p.proyecto();
	const QUuid doble = copia.duplicar(id);
	COMPROBAR(copia.buscar(doble) && !copia.buscar(doble)->contenido.audio && copia.buscar(id)->contenido.audio);
	const Entrada composicion = nuevaEntrada(TipoContenido::Composicion, u"con micrófono"_s);
	const QUuid c = copia.agregar(composicion);
	const QUuid pieza = copia.agregarPiezaDesdeBoveda(c, id, QRect(0, 0, 100, 100));
	COMPROBAR(!pieza.isNull() && !copia.buscar(c)->piezas.at(0).contenido.audio);
	copia.buscar(c);
	// Duplicar una composición con el micrófono abierto tampoco lo abre dos veces.
	Entrada con = *copia.buscar(c);
	con.piezas[0].contenido.audio = true;
	con.id = QUuid();
	con.piezas[0].id = QUuid();
	const QUuid abierta = copia.agregar(con);
	const QUuid otra = copia.duplicar(abierta);
	COMPROBAR(copia.buscar(otra) && !copia.buscar(otra)->piezas.at(0).contenido.audio);
	boton()->click();
	esperar(80);
	COMPROBAR(!p.entrada(nombre)->contenido.audio);
	foto(p.ventana.get(), "audio-en-boveda");
}

// Un equipo RTSP que pide clave: apunta lo que le llega y contesta que no.
struct EquipoConClave {
	QTcpServer servidor;
	QList<QByteArray> peticiones;
	EquipoConClave()
	{
		QObject::connect(&servidor, &QTcpServer::newConnection, &servidor, [this] {
			QTcpSocket *s = servidor.nextPendingConnection();
			QObject::connect(s, &QTcpSocket::readyRead, s, [this, s] {
				const QByteArray pedido = s->readAll();
				peticiones.append(pedido);
				const qsizetype i = pedido.indexOf("CSeq: ");
				const QByteArray numero = i < 0 ? QByteArray("1") : pedido.mid(i + 6, pedido.indexOf('\r', i) - i - 6);
				s->write("RTSP/1.0 401 Unauthorized\r\nCSeq: " + numero +
						 "\r\nWWW-Authenticate: Basic realm=\"x\"\r\n\r\n");
			});
		});
		servidor.listen(QHostAddress::LocalHost);
	}
};

void probarSecretos(Programa &p, const QString &base)
{
	EquipoConClave equipo;
	const int puerto = equipo.servidor.serverPort();
	const QString camino = u"/vivo?Token=Tk%2F9+a/b==&canal=2&password=Pw!d$1&key=K3y;z&secret=S3creto~(x)"_s;
	const QString usuario = u"op%20uno"_s, clave = u"cl%40ve%3Acon%2Fraros"_s;
	agregar(p, TipoContenido::CamaraRed, [&](QDialog *d) {
		campo<QLineEdit>(d, "direccion")
			->setText(u"rtsp://"_s + usuario + u':' + clave + u"@127.0.0.1:"_s + QString::number(puerto) + camino);
	});
	const Entrada e = p.proyecto().entradas().last();
	COMPROBAR(e.contenido.dato ==
			  u"rtsp://127.0.0.1:%1/vivo?Token=***&canal=2&password=***&key=***&secret=***"_s.arg(puerto));
	COMPROBAR(secretosDeTexto(descifrarTexto(e.contenido.ajustes[u"secretos"_s].toString())).size() == 4);

	lanzar(p, e.nombre);
	const auto conClave = [&equipo] {
		for (const QByteArray &q : equipo.peticiones)
			if (q.contains("Authorization: Basic "))
				return q;
		return QByteArray();
	};
	COMPROBAR(llega([&] { return !conClave().isEmpty(); }, 6000));
	const QByteArray pedido = conClave();
	// La dirección que llega es la que se escribió.
	const QByteArray primera = pedido.left(pedido.indexOf('\r'));
	COMPROBAR(primera.endsWith((u"127.0.0.1:"_s + QString::number(puerto) + camino + u" RTSP/1.0"_s).toUtf8()));
	const qsizetype i = pedido.indexOf("Basic ") + 6;
	const QByteArray credenciales = QByteArray::fromBase64(pedido.mid(i, pedido.indexOf('\r', i) - i));
	std::printf("secretos: llega %s y la clave como «%s»\n", primera.constData(), credenciales.constData());
	COMPROBAR(credenciales == "op uno:cl@ve:con/raros");
	p.ventana->sesion().vaciar(YT);
	p.ventana->sesion().vaciar(SALA);
	esperar(1800);
	QFile proyecto(base + u"/configuracion/sin titulo.json"_s);
	COMPROBAR(proyecto.open(QIODevice::ReadOnly));
	const QByteArray datos = proyecto.readAll();
	const QByteArray registro = leer(base + u"/motor/registro.log"_s);
	for (const char *secreto : {"Tk%2F9", "Pw!d$1", "K3y;z", "S3creto", "cl%40ve", "cl@ve"}) {
		COMPROBAR(!datos.contains(secreto));
		COMPROBAR(!registro.contains(secreto));
	}
	for (QLabel *l : p.ventana->findChildren<QLabel *>())
		COMPROBAR(!l->text().contains(u"S3creto"_s) && !l->text().contains(u"Pw!d"_s));
}

// Una conversión de PDF de mentira, usada por última vez hace «dias».
QString conversion(const QString &raiz, const QString &nombre, int dias)
{
	const QString carpeta = raiz + u'/' + nombre;
	QDir().mkpath(carpeta);
	for (const char *archivo : {"total", "0001.png", "uso"}) {
		QFile f(carpeta + u'/' + QString::fromLatin1(archivo));
		if (f.open(QIODevice::ReadWrite)) {
			f.write("1");
			f.flush();
			f.setFileTime(QDateTime::currentDateTime().addDays(-dias), QFileDevice::FileModificationTime);
		}
	}
	return carpeta;
}

QString huella(char letra)
{
	return QString(40, QLatin1Char(letra));
}

bool unir(const QString &enlace, const QString &destino)
{
	QProcess p;
	sinVentana(p);
	p.start(u"cmd.exe"_s, {u"/c"_s, u"mklink"_s, u"/J"_s, QDir::toNativeSeparators(enlace),
						   QDir::toNativeSeparators(destino)});
	return p.waitForFinished(5000) && p.exitCode() == 0;
}

void probarLimpieza(const QString &base)
{
	const QString raiz = base + u"/limpieza/pdf"_s;
	const QString fuera = base + u"/limpieza/fuera"_s;
	const QString vieja = conversion(raiz, huella('a'), 40);
	const QString reciente = conversion(raiz, huella('b'), 29);
	const QString ajena = conversion(raiz, u"mis cosas"_s, 400);
	const QString conMas = conversion(raiz, huella('c'), 40);
	QDir().mkpath(conMas + u"/dentro"_s);
	escribir(conMas + u"/dentro/0001.png"_s, "no es de la conversión");
	escribir(conMas + u"/notas.txt"_s, "tampoco");
	// Lo de fuera tiene la misma pinta y es viejo: solo un enlace lleva hasta ahí.
	conversion(fuera, huella('d'), 400);
	const QString destino = fuera + u'/' + huella('d');
	COMPROBAR(unir(raiz + u'/' + huella('d'), destino));
	const QString conEnlace = conversion(raiz, huella('e'), 40);
	COMPROBAR(unir(conEnlace + u"/dentro"_s, destino));
	// La de un PDF del proyecto abierto se queda aunque sea vieja.
	const QString pdf = base + u"/limpieza/culto.pdf"_s;
	escribir(pdf, "%PDF");
	ConversionPdf(pdf, raiz);
	QString suya;
	for (const QString &n : QDir(raiz).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
		if (n.size() == 40 && n.count(n[0]) != 40)
			suya = raiz + u'/' + n;
	COMPROBAR(!suya.isEmpty());
	conversion(raiz, QFileInfo(suya).fileName(), 40);

	const std::atomic<bool> parar = false;
	ConversionPdf::limpiar(raiz, {pdf}, parar);
	COMPROBAR(!QDir(vieja).exists());
	COMPROBAR(QDir(reciente).exists() && QDir(ajena).exists() && QDir(suya).exists());
	COMPROBAR(QFile::exists(suya + u"/0001.png"_s));
	COMPROBAR(QFile::exists(conMas + u"/dentro/0001.png"_s) && QFile::exists(conMas + u"/notas.txt"_s));
	for (const char *archivo : {"total", "0001.png", "uso"})
		COMPROBAR(QFile::exists(destino + u'/' + QString::fromLatin1(archivo)));
	// Una carpeta «pdf» que es un enlace no se toca.
	const QString enlazada = base + u"/limpieza/enlazada"_s;
	COMPROBAR(unir(enlazada, fuera));
	ConversionPdf::limpiar(enlazada, {}, parar);
	COMPROBAR(QFile::exists(destino + u"/total"_s));
}

// Pinta una textura de 4x2 (izquierda roja, derecha azul) girada y lee lo que sale.
QList<QRgb> girada(int grados)
{
	const uint32_t rojoPuro = 0xFFFF0000, azulPuro = 0xFF0000FF;
	const uint32_t pixeles[8] = {rojoPuro, rojoPuro, azulPuro, azulPuro, rojoPuro, rojoPuro, azulPuro, azulPuro};
	const uint8_t *datos = reinterpret_cast<const uint8_t *>(pixeles);
	const uint32_t ancho = grados % 180 ? 2 : 4, alto = grados % 180 ? 4 : 2;
	QList<QRgb> salida;
	obs_enter_graphics();
	gs_texture_t *textura = gs_texture_create(4, 2, GS_BGRA, 1, &datos, 0);
	gs_texrender_t *lienzo = gs_texrender_create(GS_BGRA, GS_ZS_NONE);
	gs_stagesurf_t *copia = gs_stagesurface_create(ancho, alto, GS_BGRA);
	if (gs_texrender_begin(lienzo, ancho, alto)) {
		gs_ortho(0.0f, float(ancho), 0.0f, float(alto), -100.0f, 100.0f);
		dibujarCaptura(textura, grados, false);
		gs_texrender_end(lienzo);
		gs_stage_texture(copia, gs_texrender_get_texture(lienzo));
		uint8_t *mapa = nullptr;
		uint32_t linea = 0;
		if (gs_stagesurface_map(copia, &mapa, &linea)) {
			// Las cuatro esquinas: arriba izquierda y derecha, abajo izquierda y derecha.
			for (const uint32_t y : {0u, alto - 1})
				for (const uint32_t x : {0u, ancho - 1})
					salida.append(*reinterpret_cast<const uint32_t *>(mapa + y * linea + x * 4));
			gs_stagesurface_unmap(copia);
		}
	}
	gs_stagesurface_destroy(copia);
	gs_texrender_destroy(lienzo);
	gs_texture_destroy(textura);
	obs_leave_graphics();
	return salida;
}

void probarGiro()
{
	const QRgb r = 0xFFFF0000, a = 0xFF0000FF;
	COMPROBAR((girada(0) == QList<QRgb>{r, a, r, a}));
	COMPROBAR((girada(90) == QList<QRgb>{r, r, a, a}));
	COMPROBAR((girada(180) == QList<QRgb>{a, r, a, r}));
	COMPROBAR((girada(270) == QList<QRgb>{a, a, r, r}));
}

obs_source_t *captura(const char *tipo, const char *clave, const QString &id, bool compatible)
{
	obs_data_t *ajustes = obs_data_create();
	obs_data_set_string(ajustes, clave, id.toUtf8().constData());
	obs_data_set_bool(ajustes, "compatible", compatible);
	obs_source_t *f = obs_source_create_private(tipo, "prueba de resistencia", ajustes);
	obs_data_release(ajustes);
	return f;
}

// Cientos de capturas que nacen y mueren mientras se dibujan, con la ventana cerrándose.
void probarCrearYDestruir()
{
	const QString id = u"Ventana de prueba\nPruebaDeCaptura1\npruebas_fuentes.exe"_s;
	HWND ventana = ventanaDePrueba(RGB(220, 0, 0));
	obs_scene_t *escena = obs_scene_create_private("resistencia");
	obs_set_output_source(60, obs_scene_get_source(escena));
	QList<obs_sceneitem_t *> puestas;
	const auto quitar = [&puestas] { obs_sceneitem_remove(puestas.takeFirst()); };
	const int antes = capturasVivas();
	for (int i = 0; i < 300; ++i) {
		const bool pantalla = i % 10 == 9;
		obs_source_t *f = pantalla ? captura(tipoFuentePantalla, "id", u"NO_EXISTE"_s, false)
								   : captura(tipoFuenteVentana, "ventana", id, i % 3 == 0);
		puestas.append(obs_scene_add(escena, f));
		if (!pantalla && i % 7 == 0) {
			obs_data_t *cambio = obs_data_create();
			obs_data_set_bool(cambio, "compatible", i % 14 == 0);
			obs_source_update(f, cambio);
			obs_data_release(cambio);
		}
		obs_source_release(f);
		if (puestas.size() > 6)
			quitar();
		if (i % 60 == 59) {
			DestroyWindow(ventana);
			esperar(60);
			ventana = ventanaDePrueba(RGB(220, 0, 0));
		}
		esperar(12);
	}
	std::printf("resistencia: 300 capturas; vivas al terminar el bucle %d\n", capturasVivas() - antes);
	while (!puestas.isEmpty())
		quitar();
	obs_set_output_source(60, nullptr);
	obs_scene_release(escena);
	DestroyWindow(ventana);
	COMPROBAR(llega([antes] { return capturasVivas() == antes; }, 5000));
	COMPROBAR(capturasLiberadasFueraDeHilo() == 0);
}

// La mayor pausa del hilo de la ventana mientras pasan «ms».
qint64 mayorPausa(int ms)
{
	QElapsedTimer total, paso;
	total.start();
	paso.start();
	qint64 mayor = 0;
	while (total.elapsed() < ms) {
		QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
		QThread::msleep(5);
		mayor = std::max(mayor, paso.restart());
	}
	return mayor;
}

void probarCamaraRed(Motor &motor, Programa &p, const QString &base)
{
	int puerto = 0;
	{
		QUdpSocket libre;
		libre.bind(QHostAddress::LocalHost, 0);
		puerto = libre.localPort();
	}
	QProcess emisor;
	sinVentana(emisor);
	const auto emitir = [&] {
		emisor.start(QString::fromUtf8(FFMPEG),
					 {u"-v"_s, u"error"_s, u"-re"_s, u"-f"_s, u"lavfi"_s, u"-i"_s, u"color=0x00c800:s=640x360:r=30"_s,
					  u"-pix_fmt"_s, u"yuv420p"_s, u"-c:v"_s, u"libx264"_s, u"-preset"_s, u"ultrafast"_s,
					  u"-tune"_s, u"zerolatency"_s, u"-g"_s, u"15"_s, u"-f"_s, u"mpegts"_s,
					  u"srt://127.0.0.1:%1?mode=listener"_s.arg(puerto)});
		COMPROBAR(emisor.waitForStarted(5000));
	};
	emitir();
	agregar(p, TipoContenido::CamaraRed, [puerto](QDialog *d) {
		campo<QLineEdit>(d, "direccion")->setText(u"srt://127.0.0.1:%1"_s.arg(puerto));
		foto(d, "red-crear");
	});
	lanzar(p, u"Cámara por red"_s);
	QElapsedTimer t;
	t.start();
	COMPROBAR(sale(motor, verde, 8000));
	std::printf("cámara por red: imagen a %lld ms\n", t.elapsed());
	foto(p.ventana.get(), "red-al-aire");
	// Se corta y vuelve: reconecta sola.
	emisor.kill();
	emisor.waitForFinished(5000);
	COMPROBAR(sale(motor, negro, 10000));
	emitir();
	t.restart();
	COMPROBAR(sale(motor, verde, 15000));
	std::printf("cámara por red: vuelve a %lld ms de emitir otra vez\n", t.elapsed());
	// Como pieza de una composición.
	p.r.botones = {u"Vacía"_s};
	p.boton(p.ventana.get(), u"Nueva composición"_s)->click();
	esperar(60);
	if (Editor *e = p.ventana->editor()) {
		QMimeData datos;
		datos.setData(u"application/x-transmision-entrada"_s, p.id(u"Cámara por red"_s).toByteArray());
		QDragEnterEvent entra({100, 100}, Qt::CopyAction, &datos, Qt::LeftButton, Qt::NoModifier);
		QApplication::sendEvent(&e->lienzo(), &entra);
		QDropEvent suelta({100, 100}, Qt::CopyAction, &datos, Qt::LeftButton, Qt::NoModifier);
		QApplication::sendEvent(&e->lienzo(), &suelta);
		esperar(200);
		const QString comp = e->copia().nombre;
		p.boton(e, u"Listo"_s)->click();
		esperar(150);
		p.ventana->sesion().vaciar(YT);
		lanzar(p, comp);
		COMPROBAR(sale(motor, verde, 8000));
	} else {
		COMPROBAR(false);
	}
	emisor.kill();
	emisor.waitForFinished(5000);
	p.ventana->sesion().vaciar(YT);

	// Un equipo que acepta y no contesta, con usuario y clave en la dirección.
	QTcpServer mudo;
	COMPROBAR(mudo.listen(QHostAddress::LocalHost));
	const int tcp = mudo.serverPort();
	agregar(p, TipoContenido::CamaraRed, [tcp](QDialog *d) {
		campo<QLineEdit>(d, "direccion")->setText(u"rtsp://admin:SeCreto%40123@127.0.0.1:%1/vivo"_s.arg(tcp));
	});
	const Entrada muda = p.proyecto().entradas().last();
	COMPROBAR(muda.contenido.dato == u"rtsp://127.0.0.1:%1/vivo"_s.arg(tcp));
	COMPROBAR(muda.contenido.ajustes[u"usuario"_s].toString() == u"admin"_s);
	COMPROBAR(descifrarTexto(muda.contenido.ajustes[u"clave"_s].toString()) == u"SeCreto@123"_s);
	const qint64 pausa = mayorPausa(2500);
	// Y quitarla mientras todavía intenta conectar.
	t.restart();
	p.deshacer();
	const qint64 quitar = t.elapsed();
	std::printf("sin respuesta: mayor pausa %lld ms, quitarla %lld ms\n", pausa, quitar);
	COMPROBAR(pausa < 500 && quitar < 800);
	COMPROBAR(mayorPausa(1000) < 500);

	// La clave no está en el proyecto ni en el registro.
	QFile proyecto(base + u"/configuracion/sin titulo.json"_s);
	esperar(1800);
	COMPROBAR(proyecto.open(QIODevice::ReadOnly));
	const QByteArray datos = proyecto.readAll();
	COMPROBAR(datos.contains("127.0.0.1") && !datos.contains("SeCreto"));
	const QByteArray registro = leer(base + u"/motor/registro.log"_s);
	COMPROBAR(registro.contains("127.0.0.1") && !registro.contains("SeCreto"));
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
	std::thread([] {
		std::this_thread::sleep_for(std::chrono::seconds(150));
		std::printf("La prueba no termina; la última comprobación fue la de la línea %d\n", ultimaLinea.load());
		std::_Exit(4);
	}).detach();

	QSet<QByteArray> vistas;
	QString motivo;
	std::unique_ptr<Motor> motor = Motor::iniciar({base + u"/motor"_s, false}, &motivo);
	if (!motor) {
		std::printf("No arranca el motor: %s\n", qPrintable(motivo));
		return 1;
	}
	// Una conversión vieja de una sesión anterior: se va al abrir el primer proyecto.
	const QString abandonada = conversion(base + u"/motor/pdf"_s, huella('f'), 45);
	{
		Programa p(*motor, base + u"/configuracion"_s);
		motor->ponerTransicion(YT, Transicion::Corte);
		COMPROBAR(llega([&] { return !QDir(abandonada).exists(); }, 3000));
		probarLimpieza(base);
		probarPresentacion(*motor, p, base);
		probarVentanaYPantalla(*motor, p);
		probarEntradaDeAudio(p);
		probarCamaraRed(*motor, p, base);
		probarSecretos(p, base);
		probarGiro();
		probarCrearYDestruir();
		std::printf("buscar una ventana ausente: %.2f ms en el escritorio de la prueba\n",
					milisegundosEnBuscar(u"nada\nPruebaDeCaptura1\nnadie.exe"_s));
	}
	// Cerrar el programa con capturas recién soltadas: se liberan antes de apagar el motor.
	{
		const HWND ventana = ventanaDePrueba(RGB(220, 0, 0));
		obs_source_t *f = captura(tipoFuenteVentana, "ventana",
								  u"Ventana de prueba\nPruebaDeCaptura1\npruebas_fuentes.exe"_s, false);
		obs_source_inc_showing(f);
		esperar(1300);
		obs_source_release(f);
		motor.reset();
		COMPROBAR(capturasVivas() == 0);
		COMPROBAR(capturasLiberadasFueraDeHilo() == 0);
		DestroyWindow(ventana);
	}
	for (const QByteArray &linea : leer(base + u"/motor/registro.log"_s).split('\n'))
		if ((linea.contains("Captura de ventana") || linea.contains("winrt") || linea.contains("CreateForWindow")) &&
			!vistas.contains(linea.mid(linea.indexOf(':') + 1))) {
			vistas.insert(linea.mid(linea.indexOf(':') + 1));
			std::printf("registro: %s\n", linea.trimmed().constData());
		}
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
