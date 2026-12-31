#pragma once

// La ventana de verdad manejada desde las pruebas. Solo la incluye el archivo con main().

#include "comun.h"
#include "proceso.h"
#include "dialogos.h"
#include "estilo.h"
#include "instancia.h"
#include "ventana.h"

#include <obs.h>

#include <QAbstractSpinBox>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDialog>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSlider>
#include <QThread>

#include <memory>

namespace {

void esperar(int ms)
{
	QElapsedTimer t;
	t.start();
	do {
		QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
		QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
		QThread::msleep(5);
	} while (t.elapsed() < ms);
}

template<class F> bool llega(F condicion, int ms = 3000)
{
	QElapsedTimer t;
	t.start();
	while (!condicion()) {
		if (t.elapsed() > ms)
			return false;
		esperar(20);
	}
	return true;
}

// Ninguna ventana ni diálogo de las pruebas toma el foco.
class SinFoco : public QObject {
	bool eventFilter(QObject *objeto, QEvent *evento) override
	{
		if (evento->type() == QEvent::Polish)
			if (auto *w = qobject_cast<QWidget *>(objeto); w && w->isWindow())
				w->setAttribute(Qt::WA_ShowWithoutActivating);
		return false;
	}
};

// Lo que contesta el programa cuando pregunta.
struct Respuestas {
	QStringList botones; // En orden; sin respuesta se elige el último botón.
	QStringList titulos;
	QStringList textos;
	QStringList archivos;
	QString archivo;
	QString guardar;
	// Atajos globales simulados: nunca se registran en Windows.
	QHash<int, QString> globales;
	QStringList ocupados; // Teclas que «otra aplicación» ya tiene.
	QStringList rechazados; // Teclas que «Windows» no admite.
	QString carpeta;
	QString texto;
	QString filtro;
	QString mostrado;
	QString copiado;
	QColor color;
	std::function<void()> alPreguntar;
};

struct Programa {
	Motor &motor;
	QString configuracion;
	Respuestas r;
	std::unique_ptr<Ventana> ventana;

	Programa(Motor &motor, const QString &configuracion) : motor(motor), configuracion(configuracion)
	{
		// Lo que se grabe o capture, a la carpeta temporal y no a los videos del usuario.
		Configuracion c;
		c.carpeta = configuracion + u"/grabaciones"_s;
		COMPROBAR(Perfiles(configuracion).guardar(c).isEmpty());
		abrir();
	}

	void abrir()
	{
		ventana = std::make_unique<Ventana>(motor, configuracion);
		Dialogos &d = ventana->dialogos;
		d.elegir = [this](QWidget *, const QString &titulo, const QString &texto, const QStringList &botones) {
			r.titulos.append(titulo);
			r.textos.append(texto);
			if (r.alPreguntar)
				r.alPreguntar();
			if (r.botones.isEmpty())
				return int(botones.size()) - 1;
			const QString quiero = r.botones.takeFirst();
			const int i = int(botones.indexOf(quiero));
			if (i < 0)
				std::printf("No existe el botón «%s» en «%s»\n", qPrintable(quiero), qPrintable(titulo));
			COMPROBAR(i >= 0);
			return i;
		};
		d.abrirArchivos = [this](QWidget *, const QString &, const QString &filtro) {
			r.filtro = filtro;
			return r.archivos;
		};
		d.abrirArchivo = [this](QWidget *, const QString &, const QString &) { return r.archivo; };
		d.guardarArchivo = [this](QWidget *, const QString &, const QString &, const QString &) { return r.guardar; };
		d.carpeta = [this](QWidget *, const QString &, const QString &) { return r.carpeta; };
		d.texto = [this](QWidget *, const QString &, const QString &, bool) { return r.texto; };
		d.color = [this](QWidget *, const QString &, const QColor &) { return r.color; };
		d.mostrarEnCarpeta = [this](const QString &ruta) { r.mostrado = ruta; };
		d.copiar = [this](const QString &texto) { r.copiado = texto; };
		d.probarConexion = [](const QString &, int, std::function<void(bool)> listo) { listo(true); };
		d.camaras = [] {
			return QList<Motor::Camara>{{u"Cámara de prueba A"_s, u"prueba-a"_s},
										{u"Cámara de prueba B"_s, u"prueba-b"_s}};
		};
		// La búsqueda de cámaras nunca pregunta en la red: cada prueba dice dónde.
		d.direccionesCamara = [] { return QList<DestinoPtz>(); };
		// Nada de este PC: ni su pantalla, ni sus programas, ni su micrófono.
		d.pantallas = [] { return QList<Motor::Camara>{{u"Pantalla que no está"_s, u"\\\\.\\NO_EXISTE"_s}}; };
		d.ventanas = [] { return Motor::ventanas(); };
		d.registrarGlobal = [this](quintptr, int id, const QKeySequence &teclas) {
			const QString t = teclas.toString(QKeySequence::PortableText);
			if (r.ocupados.contains(t))
				return RegistroGlobal::Ocupado;
			if (r.rechazados.contains(t))
				return RegistroGlobal::Rechazado;
			r.globales.insert(id, t);
			return RegistroGlobal::Puesto;
		};
		d.quitarGlobal = [this](quintptr, int id) { r.globales.remove(id); };
		d.monitores = [] { return QList<MonitorDelPc>{{u"monitor-operador"_s, u"Operador"_s, true}}; };
		d.abrirCamara = [](const QString &) -> obs_source_t * { return nullptr; };
		d.abrirMicrofono = [](const QString &, const QString &) -> obs_source_t * { return nullptr; };
		d.salidasDeAudio = [] {
			return QList<Motor::Camara>{{u"Consola por USB"_s, u"mesa-usb"_s}, {u"Audífonos de prueba"_s, u"fonos-sim"_s}};
		};
		d.microfonos = [] {
			return QList<Motor::Camara>{{u"Micrófono que no está"_s, u"{0.0.1.00000000}.{no-existe}"_s}};
		};
		ventana->setAttribute(Qt::WA_ShowWithoutActivating);
		ventana->resize(1440, 1000);
		ventana->show();
		ventana->abrirInicial();
		esperar(30);
	}

	void reabrir()
	{
		ventana.reset();
		esperar(20);
		abrir();
	}

	const Proyecto &proyecto() const { return ventana->proyecto(); }
	const Entrada *entrada(const QString &nombre) const
	{
		for (const Entrada &e : proyecto().entradas())
			if (e.nombre == nombre)
				return &e;
		return nullptr;
	}
	QUuid id(const QString &nombre) const
	{
		const Entrada *e = entrada(nombre);
		COMPROBAR(e != nullptr);
		return e ? e->id : QUuid();
	}
	QStringList nombres() const
	{
		QStringList lista;
		for (const Entrada &e : proyecto().entradas())
			lista.append(e.nombre);
		return lista;
	}

	QWidget *recuadro(const QString &nombre) const
	{
		for (QFrame *f : ventana->findChildren<QFrame *>(u"recuadro"_s))
			if (f->isVisible())
				for (QLabel *l : f->findChildren<QLabel *>())
					if (l->toolTip() == nombre)
						return f;
		std::printf("No hay recuadro «%s»\n", qPrintable(nombre));
		COMPROBAR(false);
		std::fflush(stdout);
		std::_Exit(1);
	}

	QPushButton *boton(QWidget *donde, const QString &texto) const
	{
		for (QPushButton *b : donde->findChildren<QPushButton *>())
			if (b->text() == texto || b->toolTip() == texto)
				return b;
		std::printf("No hay botón «%s»\n", qPrintable(texto));
		std::fflush(stdout);
		std::_Exit(1);
	}

	QAction *accion(QWidget *donde, const QString &texto) const
	{
		for (QAction *a : donde->findChildren<QAction *>())
			if (a->text() == texto)
				return a;
		std::printf("No hay acción «%s»\n", qPrintable(texto));
		std::fflush(stdout);
		std::_Exit(1);
	}

	static void raton(QWidget *w, QEvent::Type tipo, Qt::MouseButton boton = Qt::LeftButton)
	{
		const QPointF punto(40, 50);
		QMouseEvent e(tipo, punto, w->mapToGlobal(punto), boton,
					  tipo == QEvent::MouseButtonRelease ? Qt::NoButton : boton, Qt::NoModifier);
		QApplication::sendEvent(w, &e);
	}
	void clic(const QString &nombre)
	{
		QWidget *w = recuadro(nombre);
		raton(w, QEvent::MouseButtonPress);
		raton(w, QEvent::MouseButtonRelease);
	}
	// «pausa» es el tiempo entre los dos clics.
	void dobleClic(const QString &nombre, int pausa = 40)
	{
		clic(nombre);
		esperar(pausa);
		QWidget *w = recuadro(nombre);
		raton(w, QEvent::MouseButtonDblClick);
		raton(w, QEvent::MouseButtonRelease);
		esperar(30);
	}

	// Abre el menú del botón derecho y elige; vacío solo lo abre y lo cierra.
	QStringList menu(const QString &nombre, const QString &elegir = {}, const QString &dentro = {})
	{
		QWidget *w = recuadro(nombre);
		QContextMenuEvent e(QContextMenuEvent::Mouse, QPoint(40, 50), w->mapToGlobal(QPoint(40, 50)));
		QApplication::sendEvent(w, &e);
		auto *m = ventana->findChild<QMenu *>(u"menuEntrada"_s);
		COMPROBAR(m && m->isVisible());
		QStringList hay;
		if (!m)
			return hay;
		for (QAction *a : m->actions())
			if (!a->isSeparator())
				hay.append(a->text());
		if (!elegir.isEmpty()) {
			QMenu *donde = m;
			if (!dentro.isEmpty())
				for (QAction *a : m->actions())
					if (a->text() == dentro)
						donde = a->menu();
			bool hallado = false;
			for (QAction *a : donde->actions())
				if (a->text() == elegir) {
					hallado = true;
					a->trigger();
					break;
				}
			COMPROBAR(hallado);
		}
		m->close();
		esperar(60);
		return hay;
	}

	// Cuando aparezca un diálogo propio, hace «con» con él.
	void alDialogo(std::function<void(QDialog *)> con)
	{
		auto *vigia = new QTimer(ventana.get());
		QObject::connect(vigia, &QTimer::timeout, vigia, [vigia, con] {
			auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
			if (!d)
				return;
			vigia->stop();
			vigia->deleteLater();
			con(d);
			if (d->isVisible())
				d->reject();
		});
		vigia->start(20);
	}

	void ajustes(const QString &nombre, std::function<void(QDialog *)> con)
	{
		bool visto = false;
		alDialogo([&visto, con](QDialog *d) {
			visto = true;
			con(d);
		});
		boton(recuadro(nombre), u"Ajustes y volumen"_s)->click();
		COMPROBAR(visto);
		esperar(30);
	}

	void soltar(const QList<QUrl> &urls, const QByteArray &entradaArrastrada = {}, QPoint punto = {20, 60})
	{
		QWidget *boveda = nullptr;
		for (QFrame *f : ventana->findChildren<QFrame *>())
			if (dynamic_cast<Boveda *>(f))
				boveda = f;
		QMimeData datos;
		if (!urls.isEmpty())
			datos.setUrls(urls);
		if (!entradaArrastrada.isEmpty())
			datos.setData(u"application/x-transmision-entrada"_s, entradaArrastrada);
		QDragEnterEvent entra(punto, Qt::CopyAction | Qt::MoveAction, &datos, Qt::LeftButton, Qt::NoModifier);
		QApplication::sendEvent(boveda, &entra);
		COMPROBAR(entra.isAccepted());
		QDropEvent suelta(punto, Qt::CopyAction | Qt::MoveAction, &datos, Qt::LeftButton, Qt::NoModifier);
		QApplication::sendEvent(boveda, &suelta);
		esperar(80);
	}

	void deshacer()
	{
		boton(ventana.get(), QString(QChar(Estilo::Icono::deshacer)))->click();
		esperar(30);
	}
	QUuid alAire(const QUuid &salida = YT) const { return ventana->sesion().alAire(salida); }
};

// Elige una opción del menú que abre el botón «Grabando».
void enGrabando(Programa &p, const char *opcion)
{
	QPushButton *boton = nullptr;
	for (QPushButton *b : p.ventana->findChildren<QPushButton *>())
		if (b->text() == u"Grabando"_s || b->text() == u"En pausa"_s)
			boton = b;
	COMPROBAR(boton);
	if (!boton)
		return;
	boton->click();
	// El menú anterior puede seguir pendiente de borrarse: vale el último.
	const QList<QMenu *> menus = p.ventana->findChildren<QMenu *>(u"menuGrabar"_s);
	COMPROBAR(!menus.isEmpty());
	if (menus.isEmpty())
		return;
	for (QAction *a : menus.last()->actions())
		if (a->objectName() == QString::fromLatin1(opcion))
			a->trigger();
	menus.last()->close();
	esperar(60);
}

bool hecho(const QString &programa, const QStringList &argumentos)
{
	QProcess p;
	sinVentana(p);
	p.start(programa, argumentos);
	return p.waitForFinished(30000) && p.exitCode() == 0;
}

QString pintar(const QString &ruta, const QColor &color)
{
	QImage imagen(320, 180, QImage::Format_RGB32);
	imagen.fill(color);
	COMPROBAR(imagen.save(ruta));
	return ruta;
}

bool centro(const QImage &imagen, const QColor &color)
{
	if (imagen.isNull())
		return false;
	const QColor c = imagen.pixelColor(imagen.width() / 2, imagen.height() / 2);
	return std::abs(c.red() - color.red()) < 50 && std::abs(c.green() - color.green()) < 50 &&
		   std::abs(c.blue() - color.blue()) < 50;
}

} // namespace
