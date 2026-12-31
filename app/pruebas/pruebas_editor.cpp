// El editor de composiciones manejado con el ratón y el teclado, mirando los
// píxeles de la copia y de lo que está al aire.

#include "programa.h"

#include "captura.h"
#include "editor.h"
#include "escritorio.h"

#include <QDropEvent>
#include <QSpinBox>

#include <thread>

namespace {

const QColor rojo(220, 0, 0), verde(0, 200, 0), azul(0, 0, 220), blanco(255, 255, 255), negro(0, 0, 0),
	amarillo(230, 230, 0);

// Con la variable CAPTURAS puesta, guarda ahí imágenes para revisar el aspecto.
void foto(QWidget *w, const char *nombre)
{
	const QString carpeta = qEnvironmentVariable("CAPTURAS");
	if (carpeta.isEmpty() || !w)
		return;
	esperar(900);
	QDir().mkpath(carpeta);
	if (!imagenDeVentana(w->window()).save(carpeta + u'/' + QString::fromUtf8(nombre) + u".png"_s))
		comprobar(false, nombre, __FILE__, __LINE__);
}

// El color de la imagen en un punto del lienzo de 1920x1080.
bool es(const QImage &imagen, int x, int y, const QColor &color)
{
	if (imagen.isNull())
		return false;
	const QColor c = imagen.pixelColor(x * imagen.width() / 1920, y * imagen.height() / 1080);
	return std::abs(c.red() - color.red()) < 60 && std::abs(c.green() - color.green()) < 60 &&
		   std::abs(c.blue() - color.blue()) < 60;
}

struct Punto {
	int x, y;
	QColor color;
};

// Espera a que la copia del editor muestre esos colores.
bool sale(Motor &motor, const QList<Punto> &puntos, int ms = 3000)
{
	QImage imagen;
	const bool bien = llega(
		[&] {
			imagen = motor.capturarEdicion();
			return std::ranges::all_of(puntos,
									   [&](const Punto &p) { return es(imagen, p.x, p.y, p.color); });
		},
		ms);
	if (!bien)
		for (const Punto &p : puntos) {
			const QColor c = imagen.isNull()
								 ? QColor()
								 : imagen.pixelColor(p.x * imagen.width() / 1920, p.y * imagen.height() / 1080);
			std::printf("  en %d,%d hay %s y se esperaba %s\n", p.x, p.y, qPrintable(c.name()),
						qPrintable(p.color.name()));
		}
	return bien;
}

bool alAire(Motor &motor, const QList<Punto> &puntos, int ms = 3000)
{
	return llega(
		[&] {
			const QImage imagen = motor.capturar(YT);
			return std::ranges::all_of(puntos,
									   [&](const Punto &p) { return es(imagen, p.x, p.y, p.color); });
		},
		ms);
}

// El ratón sobre el lienzo, en sus píxeles.
void raton(Editor &e, QEvent::Type tipo, QPointF punto, Qt::KeyboardModifiers teclas = {})
{
	LienzoEditor &l = e.lienzo();
	const QPointF donde = l.aControl(punto);
	const Qt::MouseButton boton = tipo == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
	QMouseEvent evento(tipo, donde, l.mapToGlobal(donde), boton,
					   tipo == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, teclas);
	QApplication::sendEvent(&l, &evento);
}

void arrastrar(Editor &e, QPointF desde, QPointF hasta, Qt::KeyboardModifiers teclas = Qt::ControlModifier)
{
	raton(e, QEvent::MouseButtonPress, desde, teclas);
	raton(e, QEvent::MouseMove, (desde + hasta) / 2, teclas);
	raton(e, QEvent::MouseMove, hasta, teclas);
	raton(e, QEvent::MouseButtonRelease, hasta, teclas);
	esperar(30);
}

void clicEn(Editor &e, QPointF punto)
{
	raton(e, QEvent::MouseButtonPress, punto);
	raton(e, QEvent::MouseButtonRelease, punto);
	esperar(20);
}

void tecla(Editor &e, int clave, Qt::KeyboardModifiers teclas = {})
{
	QKeyEvent evento(QEvent::KeyPress, clave, teclas);
	QApplication::sendEvent(&e.lienzo(), &evento);
	esperar(20);
}

void soltarEnLienzo(Editor &e, const QList<QUrl> &urls, const QByteArray &entrada = {})
{
	QMimeData datos;
	if (!urls.isEmpty())
		datos.setUrls(urls);
	if (!entrada.isEmpty())
		datos.setData(u"application/x-transmision-entrada"_s, entrada);
	const QPoint punto(100, 100);
	QDragEnterEvent entra(punto, Qt::CopyAction, &datos, Qt::LeftButton, Qt::NoModifier);
	QApplication::sendEvent(&e.lienzo(), &entra);
	COMPROBAR(entra.isAccepted());
	QDropEvent suelta(punto, Qt::CopyAction, &datos, Qt::LeftButton, Qt::NoModifier);
	QApplication::sendEvent(&e.lienzo(), &suelta);
	esperar(150);
}

struct Controles {
	Programa &p;
	Editor &e;
	template<class T> T *campo(const char *nombre) const
	{
		T *t = e.findChild<T *>(QString::fromLatin1(nombre));
		if (!t) {
			std::printf("No hay «%s»\n", nombre);
			std::fflush(stdout);
			std::_Exit(1);
		}
		return t;
	}
	void poner(const char *nombre, int valor) const
	{
		campo<QSpinBox>(nombre)->setValue(valor);
		esperar(20);
	}
	void pulsar(const QString &texto) const
	{
		p.boton(&e, texto)->click();
		esperar(30);
	}
	const Pieza &pieza(const QString &nombre) const
	{
		for (const Pieza &x : e.copia().piezas)
			if (x.nombre == nombre)
				return x;
		std::printf("No hay pieza «%s»\n", qPrintable(nombre));
		std::fflush(stdout);
		std::_Exit(1);
	}
	QRect caja(const QString &nombre) const { return e.caja(pieza(nombre).id); }
	QStringList nombres() const
	{
		QStringList lista;
		for (const Pieza &x : e.copia().piezas)
			lista.append(x.nombre);
		return lista;
	}
};

struct Medios {
	QString carpeta, cuadros, amarillo, video;
};

// Cuatro cuartos de color: así se nota un giro, un volteo o un recorte.
void pintarCuadros(const QString &ruta)
{
	QImage imagen(320, 180, QImage::Format_RGB32);
	for (int y = 0; y < 180; ++y)
		for (int x = 0; x < 320; ++x)
			imagen.setPixelColor(x, y, y < 90 ? (x < 160 ? rojo : verde) : (x < 160 ? azul : blanco));
	COMPROBAR(imagen.save(ruta));
}

Editor &nueva(Programa &p, const QString &plantilla = u"Vacía"_s)
{
	p.r.botones = {plantilla};
	p.boton(p.ventana.get(), u"Nueva composición"_s)->click();
	esperar(60);
	Editor *e = p.ventana->editor();
	if (!e) {
		std::printf("No se abrió el editor\n");
		std::fflush(stdout);
		std::_Exit(1);
	}
	return *e;
}

void probarGeometria(Motor &motor, const Medios &m, const QString &base)
{
	Programa p(motor, base + u"/geometria"_s);
	p.soltar({QUrl::fromLocalFile(m.amarillo)});
	Editor &e = nueva(p);
	Controles c{p, e};
	const QUuid composicion = e.copia().id;
	COMPROBAR(p.nombres() == QStringList({u"amarillo"_s, u"Composición 1"_s}));
	COMPROBAR(sale(motor, {{960, 540, negro}}) && !e.hayCambios());

	// Desde el Explorador: se ajusta sola al saberse su tamaño.
	soltarEnLienzo(e, {QUrl::fromLocalFile(m.cuadros)});
	COMPROBAR(c.nombres() == QStringList{u"cuadros"_s} && e.elegida() == c.pieza(u"cuadros"_s).id);
	COMPROBAR(sale(motor, {{480, 270, rojo}, {1440, 270, verde}, {480, 810, azul}, {1440, 810, blanco}}));
	COMPROBAR(e.hayCambios());
	// La bóveda no cambia hasta aplicar.
	COMPROBAR(p.proyecto().buscar(composicion)->piezas.isEmpty());

	// Medidas a mano: la otra acompaña.
	c.poner("ancho", 640);
	c.poner("x", 100);
	c.poner("y", 100);
	COMPROBAR(c.caja(u"cuadros"_s) == QRect(100, 100, 640, 360));
	COMPROBAR(sale(motor, {{260, 190, rojo}, {580, 190, verde}, {260, 370, azul}, {580, 370, blanco},
						   {900, 190, negro}, {60, 60, negro}}));

	// Mover con el ratón.
	arrastrar(e, {400, 300}, {800, 600});
	COMPROBAR(c.caja(u"cuadros"_s) == QRect(500, 400, 640, 360));
	COMPROBAR(sale(motor, {{660, 490, rojo}, {260, 190, negro}}));
	// Un clic flojo no mueve.
	arrastrar(e, {800, 600}, {801, 600});
	COMPROBAR(c.caja(u"cuadros"_s).topLeft() == QPoint(500, 400));

	// Imán: cerca del centro queda centrada y se ven las guías mientras tanto.
	raton(e, QEvent::MouseButtonPress, {800, 600});
	raton(e, QEvent::MouseMove, {943, 577});
	COMPROBAR(c.caja(u"cuadros"_s).center() == QRect(640, 360, 640, 360).center());
	COMPROBAR(e.lienzo().marca().guias.verticales.contains(960) &&
			  e.lienzo().marca().guias.horizontales.contains(540));
	raton(e, QEvent::MouseButtonRelease, {943, 577});
	esperar(150);
	COMPROBAR(e.lienzo().marca().guias.verticales.isEmpty());
	// Con Ctrl no se pega.
	arrastrar(e, {960, 540}, {965, 545});
	COMPROBAR(c.caja(u"cuadros"_s).topLeft() == QPoint(645, 365));
	arrastrar(e, {960, 540}, {955, 535});

	// Las flechas: de a uno, y con Mayús de a diez.
	tecla(e, Qt::Key_Right);
	tecla(e, Qt::Key_Down, Qt::ShiftModifier);
	COMPROBAR(c.caja(u"cuadros"_s).topLeft() == QPoint(641, 370));
	tecla(e, Qt::Key_Left);
	tecla(e, Qt::Key_Up, Qt::ShiftModifier);
	COMPROBAR(c.caja(u"cuadros"_s) == QRect(640, 360, 640, 360));

	// Escalar por una esquina, conservando la proporción.
	arrastrar(e, {1280, 720}, {1600, 730});
	COMPROBAR(c.caja(u"cuadros"_s) == QRect(640, 360, 960, 540) && !c.pieza(u"cuadros"_s).estirar);
	COMPROBAR(sale(motor, {{660, 380, rojo}, {1580, 880, blanco}, {600, 380, negro}, {1660, 880, negro}}));
	c.pulsar(u"Deshacer en el editor (Ctrl+Z)"_s);
	COMPROBAR(c.caja(u"cuadros"_s) == QRect(640, 360, 640, 360));
	// Por un lado, deformando con Mayús.
	arrastrar(e, {1280, 540}, {1600, 540}, Qt::ControlModifier | Qt::ShiftModifier);
	COMPROBAR(c.caja(u"cuadros"_s) == QRect(640, 360, 960, 360) && c.pieza(u"cuadros"_s).estirar);
	COMPROBAR(sale(motor, {{1580, 450, verde}, {1100, 450, rojo}, {1140, 450, verde}}));
	c.pulsar(u"Deshacer en el editor (Ctrl+Z)"_s);
	COMPROBAR(!c.pieza(u"cuadros"_s).estirar);

	// Recortar con Alt: se tapa la mitad izquierda y lo demás no se mueve.
	raton(e, QEvent::MouseButtonPress, {640, 540}, Qt::AltModifier);
	raton(e, QEvent::MouseMove, {960, 540}, Qt::AltModifier | Qt::ControlModifier);
	COMPROBAR(e.lienzo().marca().recortando);
	raton(e, QEvent::MouseButtonRelease, {960, 540});
	esperar(30);
	COMPROBAR(c.pieza(u"cuadros"_s).recorte == QMargins(160, 0, 0, 0));
	COMPROBAR(c.caja(u"cuadros"_s) == QRect(960, 360, 320, 360));
	COMPROBAR(sale(motor, {{800, 450, negro}, {1120, 450, verde}, {1120, 630, blanco}}));
	COMPROBAR(c.campo<QSpinBox>("recorteIzquierda")->value() == 160);
	// Y por número, por el otro lado.
	c.poner("recorteAbajo", 90);
	COMPROBAR(c.caja(u"cuadros"_s) == QRect(960, 360, 320, 180));
	COMPROBAR(sale(motor, {{1120, 450, verde}, {1120, 630, negro}}));
	c.poner("recorteIzquierda", 0);
	c.poner("recorteAbajo", 0);
	COMPROBAR(c.caja(u"cuadros"_s) == QRect(640, 360, 640, 360));

	// Voltear.
	c.pulsar(u"Voltear horizontal"_s);
	COMPROBAR(sale(motor, {{800, 450, verde}, {1120, 450, rojo}, {800, 630, blanco}, {1120, 630, azul}}));
	c.pulsar(u"Voltear vertical"_s);
	COMPROBAR(sale(motor, {{800, 450, blanco}, {1120, 450, azul}, {800, 630, verde}, {1120, 630, rojo}}));
	// Recortar volteada: el lado que se ve a la izquierda.
	arrastrar(e, {640, 540}, {960, 540}, Qt::AltModifier | Qt::ControlModifier);
	COMPROBAR(c.pieza(u"cuadros"_s).recorte == QMargins(0, 0, 160, 0));
	COMPROBAR(sale(motor, {{800, 450, negro}, {1120, 450, azul}}));
	c.pulsar(u"Deshacer en el editor (Ctrl+Z)"_s);
	c.pulsar(u"Voltear vertical"_s);
	c.pulsar(u"Voltear horizontal"_s);

	// Girar un cuarto: lo de arriba a la izquierda pasa arriba a la derecha.
	c.pulsar(u"Girar 90°"_s);
	COMPROBAR(c.pieza(u"cuadros"_s).giro == 90);
	COMPROBAR(sale(motor, {{1050, 380, rojo}, {1050, 700, verde}, {870, 380, azul}, {870, 700, blanco},
						   {700, 540, negro}}));
	// Se puede agarrar donde se ve girada, y el asa gira con ella.
	clicEn(e, {100, 100});
	COMPROBAR(e.elegida().isNull());
	clicEn(e, {960, 260});
	COMPROBAR(e.elegida() == c.pieza(u"cuadros"_s).id);
	// El asa del lado derecho de la pieza mira ahora hacia abajo.
	arrastrar(e, {960, 860}, {960, 940});
	COMPROBAR(c.pieza(u"cuadros"_s).rectangulo.width() == 720);
	c.pulsar(u"Deshacer en el editor (Ctrl+Z)"_s);
	c.poner("giro", 180);
	COMPROBAR(sale(motor, {{800, 450, blanco}, {1120, 630, rojo}}));
	c.poner("giro", 0);

	// Centrar, ajustar y llenar.
	c.poner("x", 0);
	c.pulsar(u"Centrar"_s);
	COMPROBAR(c.caja(u"cuadros"_s) == QRect(640, 360, 640, 360));
	c.pulsar(u"Llenar"_s);
	COMPROBAR(c.caja(u"cuadros"_s) == QRect(0, 0, 1920, 1080));
	c.pulsar(u"Girar 90°"_s);
	c.pulsar(u"Ajustar"_s);
	// Tumbada cabe de alto: 1080 de alto por 607 de ancho.
	COMPROBAR(envolvente(c.caja(u"cuadros"_s), 90).height() == 1080 &&
			  std::abs(envolvente(c.caja(u"cuadros"_s), 90).width() - 608) <= 1);
	COMPROBAR(sale(motor, {{1100, 100, rojo}, {600, 100, negro}, {820, 1000, blanco}}));
	c.pulsar(u"Llenar"_s);
	COMPROBAR(envolvente(c.caja(u"cuadros"_s), 90).width() == 1920);
	c.poner("giro", 0);
	c.pulsar(u"Ajustar"_s);
	COMPROBAR(c.caja(u"cuadros"_s) == QRect(0, 0, 1920, 1080));

	// Los sitios ya hechos.
	c.pulsar(u"Mitad derecha"_s);
	COMPROBAR(c.caja(u"cuadros"_s) == QRect(960, 270, 960, 540));
	c.pulsar(u"Esquina"_s);
	COMPROBAR(c.caja(u"cuadros"_s) == QRect(1296, 708, 576, 324));
	c.pulsar(u"Esquina"_s);
	COMPROBAR(c.caja(u"cuadros"_s) == QRect(48, 708, 576, 324));
	COMPROBAR(sale(motor, {{192, 789, rojo}, {480, 951, blanco}, {960, 540, negro}}));
	foto(p.ventana.get(), "editor-geometria");

	// Bloqueada: ni el ratón ni las flechas la mueven, y no tiene asas.
	c.campo<QCheckBox>("bloqueada")->setChecked(true);
	const QRect fija = c.caja(u"cuadros"_s);
	arrastrar(e, {300, 800}, {700, 400});
	arrastrar(e, {620, 1028}, {900, 1070});
	COMPROBAR(e.elegida() == c.pieza(u"cuadros"_s).id);
	tecla(e, Qt::Key_Right);
	COMPROBAR(c.caja(u"cuadros"_s) == fija);
	c.campo<QCheckBox>("bloqueada")->setChecked(false);

	// Cientos de cambios seguidos mientras se dibuja no traban el programa. Con un
	// recorte, que es cuando libobs pide los gráficos al quitar la pieza.
	c.poner("recorteAbajo", 10);
	const QRect recortada = c.caja(u"cuadros"_s);
	raton(e, QEvent::MouseButtonPress, {300, 800}, Qt::ControlModifier);
	for (int i = 0; i < 600; ++i) {
		raton(e, QEvent::MouseMove, QPointF(300 + i % 90 * 4, 800 - i % 60 * 3), Qt::ControlModifier);
		QCoreApplication::processEvents();
		QThread::msleep(1);
	}
	raton(e, QEvent::MouseMove, {300, 800}, Qt::ControlModifier);
	raton(e, QEvent::MouseButtonRelease, {300, 800});
	COMPROBAR(c.caja(u"cuadros"_s) == recortada);
	c.pulsar(u"Deshacer en el editor (Ctrl+Z)"_s);
	c.pulsar(u"Deshacer en el editor (Ctrl+Z)"_s);
	COMPROBAR(c.caja(u"cuadros"_s) == fija);

	// Oculta: no se ve.
	c.campo<QCheckBox>("visible")->setChecked(false);
	COMPROBAR(sale(motor, {{192, 789, negro}}));
	c.campo<QCheckBox>("visible")->setChecked(true);
	COMPROBAR(sale(motor, {{192, 789, rojo}}));
}

void probarPiezas(Motor &motor, const Medios &m, const QString &base)
{
	Programa p(motor, base + u"/piezas"_s);
	p.soltar({QUrl::fromLocalFile(m.amarillo)});
	Editor &e = nueva(p);
	Controles c{p, e};
	const QUuid composicion = e.copia().id;

	// De la bóveda arrastrando, y un color desde el menú.
	auto *deBoveda = c.campo<QListWidget>("bovedaEditor");
	const std::unique_ptr<QMimeData> llevado(deBoveda->model()->mimeData({deBoveda->model()->index(0, 0)}));
	COMPROBAR(llevado->data(u"application/x-transmision-entrada"_s) == p.id(u"amarillo"_s).toString().toLatin1());
	soltarEnLienzo(e, {}, p.id(u"amarillo"_s).toString().toLatin1());
	COMPROBAR(c.nombres() == QStringList{u"amarillo"_s} && sale(motor, {{960, 540, amarillo}}));
	p.r.color = azul;
	p.accion(&e, u"Color…"_s)->trigger();
	esperar(60);
	COMPROBAR(c.nombres() == QStringList({u"Color"_s, u"amarillo"_s}) && sale(motor, {{960, 540, azul}}));

	// Cambiar el orden arrastrando en la lista.
	auto *lista = c.campo<QListWidget>("piezas");
	COMPROBAR(lista->count() == 2);
	lista->model()->moveRow({}, 0, {}, 2);
	esperar(80);
	COMPROBAR(c.nombres() == QStringList({u"amarillo"_s, u"Color"_s}) && sale(motor, {{960, 540, amarillo}}));
	// Se oculta desde su casilla en la lista.
	lista->item(0)->setCheckState(Qt::Unchecked);
	esperar(80);
	COMPROBAR(!c.pieza(u"amarillo"_s).visible && sale(motor, {{960, 540, azul}}));
	lista->item(0)->setCheckState(Qt::Checked);
	esperar(80);

	// Renombrar, duplicar y quitar.
	lista->setCurrentRow(0);
	p.r.texto = u"Fondo"_s;
	c.pulsar(u"Renombrar…"_s);
	COMPROBAR(c.nombres() == QStringList({u"Fondo"_s, u"Color"_s}));
	c.poner("ancho", 640);
	c.pulsar(u"Ctrl+D"_s);
	COMPROBAR(c.nombres() == QStringList({u"Fondo (copia)"_s, u"Fondo"_s, u"Color"_s}));
	COMPROBAR(c.pieza(u"Fondo (copia)"_s).id != c.pieza(u"Fondo"_s).id);
	COMPROBAR(c.pieza(u"Fondo (copia)"_s).rectangulo.topLeft() ==
			  c.pieza(u"Fondo"_s).rectangulo.topLeft() + QPoint(32, 32));
	tecla(e, Qt::Key_D, Qt::ControlModifier);
	COMPROBAR(e.copia().piezas.size() == 4);
	tecla(e, Qt::Key_Delete);
	tecla(e, Qt::Key_Delete);
	COMPROBAR(c.nombres() == QStringList({u"Fondo"_s, u"Color"_s}));
	c.pulsar(u"Quitar de la composición (Supr)"_s);
	COMPROBAR(e.copia().piezas.size() == 1);
	// El deshacer de arriba y Ctrl+Z son los del editor mientras está abierto.
	p.deshacer();
	COMPROBAR(c.nombres() == QStringList({u"Fondo"_s, u"Color"_s}));
	c.pulsar(u"Rehacer en el editor (Ctrl+Y)"_s);
	COMPROBAR(e.copia().piezas.size() == 1);
	c.pulsar(u"Deshacer en el editor (Ctrl+Z)"_s);

	// Un texto: se ve, y con doble clic se cambia.
	p.r.texto = u"█████"_s;
	p.accion(&e, u"Texto…"_s)->trigger();
	esperar(60);
	const QString letra = u"█████"_s;
	COMPROBAR(c.pieza(letra).contenido.tipo == TipoContenido::Texto);
	COMPROBAR(c.caja(letra) == QRect(0, 780, 1920, 300));
	COMPROBAR(sale(motor, {{960, 930, blanco}}));
	p.r.texto = u" "_s + letra;
	raton(e, QEvent::MouseButtonDblClick, {960, 930});
	esperar(60);
	COMPROBAR(c.pieza(letra).contenido.dato == u" "_s + letra);

	// Las ventanas de filtros y opciones de una pieza: cancelar no cambia nada.
	const Entrada antes = e.copia();
	for (const QString &cual : {u"Filtros…"_s, u"Opciones…"_s}) {
		bool visto = false;
		p.alDialogo([&](QDialog *d) {
			visto = true;
			d->reject();
		});
		c.pulsar(cual);
		COMPROBAR(visto && e.copia() == antes);
	}

	// Las plantillas reemplazan las piezas, preguntando.
	p.r.botones = {u"Usar plantilla"_s};
	p.accion(&e, u"Orador y lámina"_s)->trigger();
	esperar(60);
	COMPROBAR(c.nombres() == QStringList({u"Cámara de prueba A"_s, u"Lámina"_s, u"Fondo"_s}));
	COMPROBAR(c.pieza(u"Lámina"_s).contenido.dato.isEmpty());
	COMPROBAR(sale(motor, {{10, 10, QColor(0x17, 0x21, 0x2f)}}));
	foto(p.ventana.get(), "plantilla-orador-lamina");
	// El hueco de la lámina se llena eligiendo el archivo.
	e.elegir(c.pieza(u"Lámina"_s).id);
	p.r.archivo = m.amarillo;
	c.pulsar(u"Cambiar archivo…"_s);
	COMPROBAR(c.pieza(u"Lámina"_s).contenido.dato == m.amarillo && sale(motor, {{640, 540, amarillo}}));
	e.elegir(c.pieza(u"Cámara de prueba A"_s).id);
	COMPROBAR(p.ventana->findChild<QMenu *>(u"menuCamaras"_s) == nullptr);
	c.pulsar(u"Cambiar cámara"_s);
	auto *camaras = p.ventana->findChild<QMenu *>(u"menuCamaras"_s);
	COMPROBAR(camaras && camaras->actions().size() == 2);
	if (camaras) {
		camaras->actions().at(1)->trigger();
		camaras->close();
		esperar(30);
	}
	COMPROBAR(c.pieza(u"Cámara de prueba A"_s).contenido.dato == u"prueba-b"_s);

	p.r.botones = {u"Descartar"_s};
	c.pulsar(u"Volver a la bóveda"_s);
	COMPROBAR(!p.ventana->editor() && p.proyecto().buscar(composicion)->piezas.isEmpty());

	// Las otras dos plantillas, al crear.
	Editor &dos = nueva(p, u"Dos cámaras"_s);
	Controles cd{p, dos};
	COMPROBAR(cd.nombres() == QStringList({u"Cámara de prueba A"_s, u"Cámara de prueba B"_s, u"Fondo"_s}));
	COMPROBAR(dos.copia().piezas.at(0).rectangulo == QRect(0, 270, 960, 540) &&
			  dos.copia().piezas.at(1).rectangulo == QRect(960, 270, 960, 540));
	foto(p.ventana.get(), "plantilla-dos-camaras");
	cd.pulsar(u"Volver a la bóveda"_s);
	COMPROBAR(!p.ventana->editor());
	Editor &letraAbajo = nueva(p, u"Cámara con letra abajo"_s);
	Controles cl{p, letraAbajo};
	COMPROBAR(cl.nombres() == QStringList({u"Letra"_s, u"Cámara de prueba A"_s}));
	COMPROBAR(cl.caja(u"Letra"_s) == QRect(0, 810, 1920, 270));
	foto(p.ventana.get(), "plantilla-letra-abajo");
	cl.pulsar(u"Listo"_s);
	COMPROBAR(!p.ventana->editor() && p.nombres().size() == 4);
}

void probarAlAire(Motor &motor, const Medios &m, const QString &base)
{
	Programa p(motor, base + u"/aire"_s);
	Editor &e = nueva(p);
	Controles c{p, e};
	const QUuid composicion = e.copia().id;
	soltarEnLienzo(e, {QUrl::fromLocalFile(m.cuadros)});
	COMPROBAR(sale(motor, {{480, 270, rojo}}));
	c.poner("ancho", 960);
	c.poner("x", 0);
	c.poner("y", 0);
	c.pulsar(u"Aplicar"_s);
	COMPROBAR(!e.hayCambios() && p.proyecto().buscar(composicion)->piezas.size() == 1);
	p.ventana->sesion().lanzar(composicion, AMBAS);
	COMPROBAR(alAire(motor, {{240, 135, rojo}, {1440, 810, negro}}));

	// Editar lo que está al aire no lo cambia hasta aplicar.
	c.poner("x", 960);
	c.poner("y", 540);
	COMPROBAR(sale(motor, {{240, 135, negro}, {1200, 675, rojo}}));
	esperar(700);
	COMPROBAR(alAire(motor, {{240, 135, rojo}, {1200, 675, negro}}, 500));
	COMPROBAR(p.proyecto().buscar(composicion)->piezas.at(0).rectangulo.topLeft() == QPoint(0, 0));
	auto *estado = c.campo<QLabel>("estadoEditor");
	COMPROBAR(llega([&] { return estado->text().contains(u"Al aire en YouTube, Sala"_s); }, 500));
	foto(p.ventana.get(), "editor-al-aire");
	c.pulsar(u"Aplicar"_s);
	COMPROBAR(alAire(motor, {{240, 135, negro}, {1200, 675, rojo}}));

	// Una cámara al aire no cambia al probar filtros desde el editor.
	auto *menuCamara = p.accion(&e, u"Cámara"_s)->menu();
	Q_EMIT menuCamara->aboutToShow();
	menuCamara->actions().at(0)->trigger();
	esperar(60);
	const QUuid camara = c.pieza(u"Cámara de prueba A"_s).id;
	const auto filtrosDe = [&motor](const QUuid &pieza) {
		obs_source_t *f = motor.fuenteDe(pieza);
		const int n = f ? int(obs_source_filter_count(f)) : -1;
		obs_source_release(f);
		return n;
	};
	Contenido conFiltro = c.pieza(u"Cámara de prueba A"_s).contenido;
	conFiltro.filtros = {{QUuid::createUuid(), u"Color"_s, u"color_filter"_s, true, {}}};
	// Fuera del aire se ve al momento.
	motor.probarContenido(camara, conFiltro);
	COMPROBAR(filtrosDe(camara) == 1);
	motor.probarContenido(camara, c.pieza(u"Cámara de prueba A"_s).contenido);
	c.pulsar(u"Aplicar"_s);
	motor.probarContenido(camara, conFiltro);
	COMPROBAR(filtrosDe(camara) == 0);
	e.elegir(camara);
	c.pulsar(u"Quitar de la composición (Supr)"_s);
	c.pulsar(u"Aplicar"_s);

	// Cambiar la configuración de vídeo no deja el editor en negro.
	motor.editar(nullptr);
	COMPROBAR(sale(motor, {{1200, 675, rojo}}));

	// Un video que se agrega: se ve en el editor sin sonar, y al aplicar arranca al aire.
	soltarEnLienzo(e, {QUrl::fromLocalFile(m.video)});
	COMPROBAR(sale(motor, {{100, 100, verde}}, 6000));
	const QUuid video = c.pieza(u"video"_s).id;
	obs_source_t *fuente = motor.fuenteDe(video);
	COMPROBAR(fuente && obs_source_muted(fuente));
	obs_source_release(fuente);
	COMPROBAR(!motor.medio(composicion).hay);
	c.pulsar(u"Aplicar"_s);
	COMPROBAR(alAire(motor, {{100, 100, verde}}, 6000));
	COMPROBAR(llega([&] { return motor.medio(composicion).reproduciendo; }, 3000));
	const qint64 posicion = motor.medio(composicion).posicionMs;
	COMPROBAR(llega([&] { return motor.medio(composicion).posicionMs > posicion; }, 2000));

	// Cada aplicación es un solo paso de deshacer en la bóveda.
	c.pulsar(u"Volver a la bóveda"_s);
	COMPROBAR(!p.ventana->editor() && motor.capturarEdicion().isNull());
	p.deshacer();
	COMPROBAR(p.proyecto().buscar(composicion)->piezas.size() == 1);
	// Los dos de la cámara: quitarla y agregarla.
	p.deshacer();
	COMPROBAR(p.proyecto().buscar(composicion)->piezas.size() == 2);
	p.deshacer();
	p.deshacer();
	COMPROBAR(p.proyecto().buscar(composicion)->piezas.at(0).rectangulo.topLeft() == QPoint(0, 0));
	COMPROBAR(alAire(motor, {{240, 135, rojo}}));

	// Previsualizar aplica y la pone en el previo.
	p.boton(p.recuadro(u"Composición 1"_s), u"Ajustes y volumen"_s)->click();
	esperar(60);
	Editor *otra = p.ventana->editor();
	COMPROBAR(otra != nullptr);
	if (!otra)
		return;
	Controles co{p, *otra};
	otra->elegir(otra->copia().piezas.at(0).id);
	co.poner("x", 480);
	co.pulsar(u"Previsualizar"_s);
	COMPROBAR(p.ventana->sesion().previo() == composicion);
	COMPROBAR(p.proyecto().buscar(composicion)->piezas.at(0).rectangulo.x() == 480);

	// Con cambios sin aplicar, no se sale sin preguntar.
	co.poner("x", 500);
	p.r.titulos.clear();
	p.r.botones = {u"Seguir editando"_s};
	co.pulsar(u"Volver a la bóveda"_s);
	COMPROBAR(p.ventana->editor() == otra && p.r.titulos == QStringList{u"Cambios sin aplicar"_s});
	p.r.botones = {u"Seguir editando"_s};
	COMPROBAR(!p.ventana->close() && p.ventana->editor() == otra);
	p.r.botones = {u"Aplicar"_s};
	co.pulsar(u"Volver a la bóveda"_s);
	COMPROBAR(!p.ventana->editor() && p.proyecto().buscar(composicion)->piezas.at(0).rectangulo.x() == 500);

	// Se guarda: al volver a abrir el programa está igual, con su giro y su volteo.
	p.menu(u"Composición 1"_s, u"Editar composición…"_s);
	Editor *tercera = p.ventana->editor();
	COMPROBAR(tercera != nullptr);
	if (!tercera)
		return;
	Controles ct{p, *tercera};
	tercera->elegir(tercera->copia().piezas.at(0).id);
	ct.pulsar(u"Girar 90°"_s);
	ct.pulsar(u"Voltear horizontal"_s);
	ct.campo<QCheckBox>("bloqueada")->setChecked(true);
	ct.pulsar(u"Listo"_s);
	const Entrada guardada = *p.proyecto().buscar(composicion);
	p.r.botones = {u"Cerrar"_s};
	COMPROBAR(p.ventana->close());
	p.reabrir();
	COMPROBAR(p.proyecto().buscar(composicion) && *p.proyecto().buscar(composicion) == guardada);
	COMPROBAR(guardada.piezas.at(0).giro == 90 && guardada.piezas.at(0).volteoHorizontal &&
			  guardada.piezas.at(0).bloqueada);

	// Aplicar muchas veces seguidas a lo que está al aire no traba el programa.
	p.ventana->sesion().lanzar(composicion, AMBAS);
	p.menu(u"Composición 1"_s, u"Editar composición…"_s);
	Editor *ultima = p.ventana->editor();
	COMPROBAR(ultima != nullptr);
	if (!ultima)
		return;
	ultima->elegir(ultima->copia().piezas.at(0).id);
	Controles cu{p, *ultima};
	cu.poner("recorteAbajo", 20);
	for (int i = 0; i < 200; ++i) {
		cu.campo<QSpinBox>("x")->setValue(100 + i % 2);
		// Una pieza de más o de menos obliga a rehacer la escena, con una recortada dentro.
		if (i % 2)
			cu.pulsar(u"Quitar de la composición (Supr)"_s);
		else
			cu.pulsar(u"Ctrl+D"_s);
		ultima->aplicar();
		QCoreApplication::processEvents();
		QThread::msleep(2);
	}
	COMPROBAR(p.proyecto().buscar(composicion)->piezas.at(0).rectangulo.x() != 0);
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
	m.cuadros = m.carpeta + u"/cuadros.png"_s;
	pintarCuadros(m.cuadros);
	m.amarillo = pintar(m.carpeta + u"/amarillo.png"_s, amarillo);
	m.video = m.carpeta + u"/video.mp4"_s;
	COMPROBAR(hecho(QString::fromUtf8(FFMPEG), {u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s,
												u"color=0x00c800:s=320x180:r=30:d=20"_s, u"-pix_fmt"_s, u"yuv420p"_s,
												m.video}));

	// Si algo se queda esperando, que se sepa dónde en vez de agotar el plazo.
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
	probarGeometria(*motor, m, base);
	probarPiezas(*motor, m, base);
	probarAlAire(*motor, m, base);

	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
