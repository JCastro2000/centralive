// Los himnos con la ventana de verdad: el panel, las pantallas por píxeles, la grabación,
// la edición y el estilo. Todas las letras son inventadas. Abre ventanas: con
// lanzador.exe. Con una carpeta, guarda capturas.

#include "tipos_comun.h"

#include "biblia_panel.h"
#include "configurar.h"
#include "letra_panel.h"
#include "patente.h"
#include "rotulo.h"

#include <QDirIterator>
#include <QKeyEvent>
#include <QLayout>
#include <QListWidget>
#include <QPointer>

#include <windows.h>
#include <psapi.h>

namespace {

const QColor fondoSala(0x1a, 0x33, 0x50);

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

qint64 memoria()
{
	PROCESS_MEMORY_COUNTERS_EX datos{};
	GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&datos), sizeof(datos));
	return qint64(datos.PrivateUsage);
}

bool casi(const QImage &imagen, int x, int y, const QColor &quiero, int margen = 12)
{
	const QColor c = imagen.pixelColor(x, y);
	return std::abs(c.red() - quiero.red()) <= margen && std::abs(c.green() - quiero.green()) <= margen &&
		   std::abs(c.blue() - quiero.blue()) <= margen;
}

// La franja de fábrica sobre el fondo azul: el azul queda muy apagado abajo.
bool hayFranja(const QImage &i)
{
	return !i.isNull() && i.pixelColor(10, 990).blue() < 150;
}

// Puntos casi blancos en la mitad de abajo y en el centro.
int blancos(const QImage &i, int desde, int hasta)
{
	int n = 0;
	for (int y = desde; y < hasta; y += 2)
		for (int x = 0; x < i.width(); x += 2) {
			const QColor c = i.pixelColor(x, y);
			n += c.red() > 200 && c.green() > 200 && c.blue() > 200;
		}
	return n;
}

void escribirEn(Programa &p, const QString &texto)
{
	auto *campo = en<QLineEdit>(p.ventana.get(), u"himnosCampo"_s);
	campo->setText(texto);
	emit campo->returnPressed();
}

void pulsa(Programa &p, const QString &nombre)
{
	en<QPushButton>(p.ventana.get(), nombre)->click();
	esperar(40);
}

// Una opción del menú del engranaje.
QAction *opcion(Programa &p, const QString &nombre)
{
	return en<QAction>(p.ventana.get(), nombre);
}

void elige(Programa &p, const QString &nombre)
{
	opcion(p, nombre)->trigger();
	esperar(40);
}

// Las filas que se ven enteras.
int seVen(QListWidget *lista)
{
	const QRect visible = lista->viewport()->visibleRegion().boundingRect();
	int n = 0;
	for (int i = 0; i < lista->count(); ++i)
		n += visible.contains(lista->visualItemRect(lista->item(i)));
	return n;
}

QCheckBox *destino(Programa &p, const QUuid &salida)
{
	return en<QCheckBox>(p.ventana.get(), u"destino:"_s + salida.toString(QUuid::WithoutBraces));
}

QDialog *editor(Programa &p)
{
	for (QDialog *d : p.ventana->findChildren<QDialog *>(u"editorHimno"_s))
		if (d->isVisible())
			return d;
	COMPROBAR(false);
	std::fflush(stdout);
	std::_Exit(1);
}

struct Entradas {
	QUuid fondo, otra, pieza, composicion;
};

void probarSalidas(Motor &motor, Programa &p, const QString &base, const Entradas &e)
{
	Sesion &sesion = p.ventana->sesion();
	sesion.lanzar(e.fondo, AMBAS);
	COMPROBAR(sale(motor, azul));
	esperar(900);
	const QImage ytSin = motor.capturar(YT);
	const QImage salaSin = motor.capturarPantalla(SALA);
	const QImage grabadoSin = cuadroGrabado(motor, base, u"sin"_s);

	// En la pantalla pequeña, el botón y su explicación se ven enteros.
	const QSize antes = p.ventana->size();
	p.ventana->resize(1366, 768);
	esperar(200);
	const auto entero = [&p](const QString &nombre) {
		auto *boton = en<QPushButton>(p.ventana.get(), nombre);
		auto *texto = boton->parentWidget()->findChild<QLabel *>();
		return boton->height() >= boton->sizeHint().height() &&
			   texto->height() >= texto->heightForWidth(texto->width()) &&
			   boton->visibleRegion().boundingRect() == boton->rect() &&
			   texto->visibleRegion().boundingRect() == texto->rect();
	};
	COMPROBAR(entero(u"elegirHimnario"_s));
	pulsa(p, u"pestanaBiblia"_s);
	esperar(200);
	COMPROBAR(entero(u"elegirBiblia"_s));
	pulsa(p, u"pestanaHimnos"_s);
	p.ventana->resize(antes);
	// Sin himnario se dice y se puede elegir.
	auto *aviso = en<QLabel>(p.ventana.get(), u"himnosAviso"_s);
	COMPROBAR(en<QPushButton>(p.ventana.get(), u"elegirHimnario"_s)->isVisibleTo(p.ventana.get()));
	p.r.archivo = base + u"/no-es.json"_s;
	escribir(p.r.archivo, "{\"roto\": ");
	pulsa(p, u"elegirHimnario"_s);
	COMPROBAR(aviso->isVisibleTo(p.ventana.get()) && aviso->text().contains(u"no es un himnario"_s));
	p.r.archivo = himnarioInventado(base, 5);
	pulsa(p, u"elegirHimnario"_s);
	COMPROBAR(p.ventana->lateral().himnos().himnario().cuantos() == 5);
	COMPROBAR(!en<QPushButton>(p.ventana.get(), u"elegirHimnario"_s)->isVisibleTo(p.ventana.get()));
	QFile::remove(p.r.archivo); // Se trabaja sobre la copia.

	// Número y Enter: la primera estrofa.
	escribirEn(p, u"1"_s);
	COMPROBAR(motor.letra().texto == u"Primera línea de ensayo 1,\ny su compañera."_s);
	COMPROBAR(motor.letra().pie == u"Himno 1 · 1 de 4"_s);
	auto *partes = en<QListWidget>(p.ventana.get(), u"himnosPartes"_s);
	COMPROBAR(partes->count() == 4 && partes->item(0)->text() == u"Estrofa 1"_s &&
			  partes->item(1)->text() == u"Coro"_s && partes->currentRow() == 0);
	esperar(700);
	const QImage yt = motor.capturar(YT), sala = motor.capturarPantalla(SALA);
	// YouTube: la imagen sigue y abajo hay una franja con texto.
	COMPROBAR(casi(yt, 10, 100, azul, 40) && hayFranja(yt) && blancos(yt, 870, 1020) > 200);
	COMPROBAR(distinto(ytSin, yt).top() > 700);
	// La sala: pantalla completa con su fondo, el texto en el centro y la referencia abajo.
	COMPROBAR(casi(sala, 10, 10, fondoSala) && casi(sala, 10, 1070, fondoSala));
	COMPROBAR(blancos(sala, 440, 640) > 500 && blancos(sala, 960, 1070) > 30);
	COMPROBAR(motor.letraVisible(YT) && motor.letraVisible(SALA));
	// La grabación lleva la franja.
	const QImage grabado = cuadroGrabado(motor, base, u"con"_s);
	COMPROBAR(hayFranja(grabado) && desvio(grabado, grabadoSin) > 60);

	// Saltar con un clic, avanzar, y quedarse en los extremos.
	emit partes->itemClicked(partes->item(2));
	COMPROBAR(motor.letra().pie.endsWith(u"3 de 4"_s));
	pulsa(p, u"himnosSiguiente"_s);
	pulsa(p, u"himnosSiguiente"_s);
	COMPROBAR(motor.letra().pie.endsWith(u"4 de 4"_s));
	COMPROBAR(!en<QPushButton>(p.ventana.get(), u"himnosSiguiente"_s)->isEnabled());
	pulsa(p, u"himnosAnterior"_s);
	COMPROBAR(motor.letra().pie.endsWith(u"3 de 4"_s));

	// Cambiar de cámara no la quita.
	sesion.lanzar(e.otra);
	COMPROBAR(sale(motor, verde, 3000, 10, 100));
	esperar(700);
	COMPROBAR(motor.hayLetra() && casi(motor.capturar(YT), 10, 100, verde, 40) &&
			  motor.capturar(YT).pixelColor(10, 990).green() < 150);
	sesion.lanzar(e.fondo);
	COMPROBAR(sale(motor, azul, 3000, 10, 100));
	esperar(700);

	// Negro y logo la tapan, y al quitarlos vuelve.
	sesion.ponerNegro(YT, true);
	esperar(900);
	COMPROBAR(claros(motor.capturar(YT)) == 0 && casi(motor.capturar(YT), 10, 990, negro, 3));
	COMPROBAR(!motor.letraVisible(YT) && motor.letraVisible(SALA));
	sesion.ponerNegro(YT, false);
	motor.ponerTapa(SALA, Tapa::Prueba);
	esperar(900);
	const QImage tapada = motor.capturar(SALA);
	motor.quitarLetra();
	esperar(600);
	COMPROBAR(distinto(tapada, motor.capturar(SALA)).isEmpty());
	motor.ponerTapa(SALA, Tapa::Ninguna);
	esperar(900);

	// Quitarla deja la imagen idéntica a la de antes.
	sesion.lanzar(e.fondo, AMBAS);
	escribirEn(p, u"2"_s);
	esperar(700);
	COMPROBAR(hayFranja(motor.capturar(YT)));
	pulsa(p, u"himnosQuitar"_s);
	esperar(700);
	COMPROBAR(!motor.hayLetra() && partes->selectedItems().isEmpty());
	COMPROBAR(distinto(ytSin, motor.capturar(YT)).isEmpty());
	COMPROBAR(distinto(salaSin, motor.capturarPantalla(SALA)).isEmpty());

	// Sigue a YouTube: lo de YouTube con la capa de la sala, nunca las dos.
	sesion.lanzar(e.otra, {YT});
	sesion.seguirYouTube(SALA, true);
	escribirEn(p, u"1"_s);
	esperar(900);
	COMPROBAR(casi(motor.capturar(SALA), 10, 990, fondoSala) && casi(motor.capturar(SALA), 10, 10, fondoSala));
	destino(p, SALA)->setChecked(false);
	esperar(900);
	// Sin la sala marcada se ve la cámara, sin franja.
	COMPROBAR(casi(motor.capturar(SALA), 10, 100, verde, 40) && casi(motor.capturar(SALA), 10, 990, verde, 40));
	COMPROBAR(motor.capturar(YT).pixelColor(10, 990).green() < 150);
	destino(p, SALA)->setChecked(true);
	sesion.seguirYouTube(SALA, false);

	// Ningún destino: se avisa y no se pone nada.
	motor.quitarLetra();
	destino(p, SALA)->setChecked(false);
	destino(p, YT)->setChecked(false);
	escribirEn(p, u"1"_s);
	COMPROBAR(!motor.hayLetra() && aviso->isVisibleTo(p.ventana.get()));
	destino(p, SALA)->setChecked(true);
	destino(p, YT)->setChecked(true);

	// Una salida agregada, si se marca, lleva la pantalla completa.
	p.ventana->agregarSalida(u"Hall"_s);
	const QUuid hall = p.proyecto().salidas().last().id;
	COMPROBAR(!destino(p, hall)->isChecked());
	destino(p, hall)->setChecked(true);
	escribirEn(p, u"1"_s);
	esperar(700);
	COMPROBAR(casi(motor.capturar(hall), 10, 10, fondoSala));
	destino(p, hall)->setChecked(false);
	motor.quitarLetra();
	esperar(400);
}

void probarPiezas(Motor &motor, Programa &p, const Entradas &e)
{
	Sesion &sesion = p.ventana->sesion();
	sesion.lanzar(e.pieza, {SALA});
	sesion.lanzar(e.composicion, {YT});
	esperar(900);
	// Sin letra puesta, la pieza no enseña nada.
	COMPROBAR(claros(motor.capturar(SALA)) == 0);
	COMPROBAR(casi(motor.capturar(YT), 10, 990, verde, 40));
	escribirEn(p, u"3"_s);
	esperar(900);
	// La enseña la pieza y la capa no se dibuja encima.
	COMPROBAR(!motor.letraVisible(SALA) && !motor.letraVisible(YT));
	COMPROBAR(casi(motor.capturar(SALA), 10, 10, fondoSala) && blancos(motor.capturar(SALA), 440, 640) > 500);
	const QImage yt = motor.capturar(YT);
	// Franja una sola vez: si saliera dos, el verde quedaría más apagado.
	const int verdeFranja = yt.pixelColor(10, 990).green();
	COMPROBAR(verdeFranja > 60 && verdeFranja < 120 && blancos(yt, 870, 1020) > 200);
	pulsa(p, u"himnosSiguiente"_s);
	esperar(700);
	COMPROBAR(distinto(yt, motor.capturar(YT)).top() > 700);
	motor.quitarLetra();
	esperar(700);
	COMPROBAR(claros(motor.capturar(SALA)) == 0);
	// También se agrega desde «Agregar», eligiendo cómo se ve.
	const auto cuantas = p.proyecto().entradas().size();
	p.r.botones = {u"Franja inferior"_s};
	p.accion(p.ventana.get(), u"Letra de himnos…"_s)->trigger();
	esperar(100);
	COMPROBAR(p.proyecto().entradas().size() == cuantas + 1 &&
			  p.proyecto().entradas().last().contenido.ajustes[u"estilo"_s].toString() == u"franja"_s);
}

void probarMuchosCambios(Motor &motor, Programa &p, const Entradas &e)
{
	p.ventana->sesion().lanzar(e.fondo, AMBAS);
	esperar(900);
	escribirEn(p, u"1"_s);
	esperar(600);
	int sentido = 1, vacios = 0;
	auto *siguiente = en<QPushButton>(p.ventana.get(), u"himnosSiguiente"_s);
	auto *anterior = en<QPushButton>(p.ventana.get(), u"himnosAnterior"_s);
	const auto cambiar = [&] {
		if (!(sentido > 0 ? siguiente : anterior)->isEnabled())
			sentido = -sentido;
		(sentido > 0 ? siguiente : anterior)->click();
		esperar(25);
	};
	const auto medir = [] {
		esperar(700);
		obs_wait_for_destroy_queue();
		return memoria();
	};
	// Dos tandas: una fuga crece en las dos; lo que reparte el sistema, no.
	double crecio[2];
	for (int i = 0; i < 40; ++i)
		cambiar();
	for (double &tanda : crecio) {
		const qint64 antes = medir();
		for (int i = 0; i < 200; ++i) {
			cambiar();
			// En mitad de cada fundido siguen el fondo de la sala y la franja.
			vacios += !casi(motor.capturar(SALA), 10, 10, fondoSala) || !hayFranja(motor.capturar(YT));
		}
		tanda = (medir() - antes) / 1048576.0;
	}
	obs_wait_for_destroy_queue();
	std::printf("2 x 200 cambios: %d cuadros vacíos, memoria %+.1f y %+.1f MB, %d imágenes vivas\n", vacios,
				crecio[0], crecio[1], imagenesDeLetraVivas());
	COMPROBAR(vacios == 0);
	// Las dos que se ven, alguna saliendo y las de las miniaturas y piezas: no 400. Cada
	// una son 8 MB; la memoria del proceso sola oscila decenas.
	COMPROBAR(imagenesDeLetraVivas() <= 10);
	COMPROBAR(std::min(crecio[0], crecio[1]) < 100);
	motor.quitarLetra();
	esperar(900);
	obs_wait_for_destroy_queue();
	std::printf("sin letra quedan %d imágenes\n", imagenesDeLetraVivas());
	// Quedan, como mucho, las de salidas que no se dibujan y no acaban su fundido.
	COMPROBAR(imagenesDeLetraVivas() <= 4);
}

// Si no se puede guardar, el cambio no se queda en memoria.
void probarFalloAlGuardar(const QString &base)
{
	const QString carpeta = base + u"/sin guardar"_s;
	Himnario himnario(carpeta);
	COMPROBAR(himnario.importar(himnarioInventado(base, 3)).isEmpty());
	const Himno original = *himnario.buscar(2);
	// Una carpeta donde va el archivo: no se puede escribir.
	COMPROBAR(QDir().mkpath(carpeta + u"/himnos/cambios.json"_s));
	Himno otro = original;
	otro.titulo = u"Corregido de prueba"_s;
	COMPROBAR(!himnario.guardar(otro).isEmpty());
	COMPROBAR(*himnario.buscar(2) == original && !himnario.cambiado(2));
	COMPROBAR(!himnario.quitar(2).isEmpty());
	COMPROBAR(himnario.buscar(2) && !himnario.quitado(2) && himnario.cuantos() == 3);
	otro.numero = 9;
	COMPROBAR(!himnario.guardar(otro).isEmpty() && !himnario.buscar(9));
}

void probarEdicion(Motor &motor, Programa &p, const QString &base)
{
	auto *aviso = en<QLabel>(p.ventana.get(), u"himnosAviso"_s);
	escribirEn(p, u"2"_s);
	const QString original = motor.letra().texto;
	elige(p, u"editarHimno"_s);
	QDialog *d = editor(p);
	auto *letra = d->findChild<QPlainTextEdit *>(u"letraDeHimno"_s);
	letra->setPlainText(u"1. Línea corregida,\nsegunda corregida."_s + u"\n\n\n"_s + letra->toPlainText());
	// Hasta aplicar, al aire sigue lo de antes.
	COMPROBAR(motor.letra().texto == original);
	d->findChild<QPushButton *>(u"guardarHimno"_s)->click();
	esperar(100);
	COMPROBAR(motor.letra().texto == u"Línea corregida,\nsegunda corregida."_s && motor.letra().pie.endsWith(u"de 5"_s));
	const QString datos = base + u"/configuracion/himnos"_s;
	COMPROBAR(QFile::exists(datos + u"/cambios.json"_s) && leer(datos + u"/himnario.json"_s).contains("ensayo 2"));
	COMPROBAR(!leer(datos + u"/himnario.json"_s).contains("corregida"));

	elige(p, u"editarHimno"_s);
	editor(p)->findChild<QPushButton *>(u"volverOriginal"_s)->click();
	esperar(100);
	COMPROBAR(motor.letra().texto == original);
	COMPROBAR(QFile::exists(datos + u"/cambios.json.bak"_s));

	// Uno nuevo, y uno con un número que ya está.
	elige(p, u"nuevoHimno"_s);
	d = editor(p);
	auto *numero = d->findChild<QSpinBox *>(u"numeroDeHimno"_s);
	COMPROBAR(numero->value() == 6);
	d->findChild<QLineEdit *>(u"tituloDeHimno"_s)->setText(u"Añadido de prueba"_s);
	d->findChild<QPlainTextEdit *>(u"letraDeHimno"_s)->setPlainText(u"Renglón agregado."_s);
	numero->setValue(3);
	d->findChild<QPushButton *>(u"guardarHimno"_s)->click();
	COMPROBAR(d->isVisible() && !d->findChild<QLabel *>(u"errorHimno"_s)->text().isEmpty());
	numero->setValue(6);
	d->findChild<QPushButton *>(u"guardarHimno"_s)->click();
	esperar(100);
	escribirEn(p, u"anadido"_s);
	COMPROBAR(motor.letra().pie == u"Himno 6 · 1 de 1"_s);

	// Quitar, el aviso de que no está, y recuperarlo.
	escribirEn(p, u"2"_s);
	elige(p, u"editarHimno"_s);
	p.r.botones = {u"Quitar"_s};
	editor(p)->findChild<QPushButton *>(u"quitarHimno"_s)->click();
	esperar(100);
	COMPROBAR(!motor.hayLetra() && p.ventana->lateral().himnos().himnario().cuantos() == 5);
	auto *campo = en<QLineEdit>(p.ventana.get(), u"himnosCampo"_s);
	campo->setText(u"2"_s);
	COMPROBAR(aviso->isVisibleTo(p.ventana.get()) && aviso->text().contains(u"quitado"_s));
	pulsa(p, u"recuperarHimno"_s);
	COMPROBAR(p.ventana->lateral().himnos().himnario().cuantos() == 6);
	campo->setText(u"414"_s);
	COMPROBAR(aviso->isVisibleTo(p.ventana.get()) && aviso->text() == u"El himno 414 no está en el himnario."_s);
	emit campo->returnPressed();
	COMPROBAR(!motor.hayLetra());
}

void probarEstilo(Motor &motor, Programa &p, const QString &base, const Entradas &e)
{
	p.ventana->sesion().lanzar(e.fondo, AMBAS);
	escribirEn(p, u"1"_s);
	esperar(900);
	const QImage ytAntes = motor.capturar(YT);
	p.ventana->abrirConfiguracion(u"himnos"_s);
	esperar(200);
	// La sala, con un video de fondo que trae sonido: no se oye.
	const QString video = base + u"/fondo.mp4"_s;
	COMPROBAR(hecho(QString::fromUtf8(FFMPEG),
					{u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s, u"color=0x800000:s=320x180:r=30:d=2"_s,
					 u"-f"_s, u"lavfi"_s, u"-i"_s, u"sine=f=440:d=2"_s, u"-pix_fmt"_s, u"yuv420p"_s, u"-shortest"_s,
					 video}));
	en<QComboBox>(p.ventana.get(), u"fondoLetra1"_s)
		->setCurrentIndex(en<QComboBox>(p.ventana.get(), u"fondoLetra1"_s)->findData(u"video"_s));
	en<QLineEdit>(p.ventana.get(), u"archivoFondoLetra1"_s)->setText(video);
	en<QSpinBox>(p.ventana.get(), u"tamanoLetra0"_s)->setValue(90);
	// Hasta aplicar no cambia lo que está al aire.
	esperar(400);
	COMPROBAR(distinto(ytAntes, motor.capturar(YT)).isEmpty());
	foto(p.ventana.get(), "estilo de la letra");
	pulsa(p, u"aplicar"_s);
	p.ventana->cerrarConfiguracion();
	esperar(200);
	COMPROBAR(llega([&] { return casi(motor.capturar(SALA), 10, 10, QColor(0x80, 0, 0), 30); }, 5000));
	COMPROBAR(blancos(motor.capturar(SALA), 440, 640) > 500);
	esperar(3500); // Vuelve a empezar solo.
	COMPROBAR(casi(motor.capturar(SALA), 10, 10, QColor(0x80, 0, 0), 30));
	COMPROBAR(motor.picoRecienteDb() < -60);
	const QRect cambio = distinto(ytAntes, motor.capturar(YT));
	COMPROBAR(!cambio.isEmpty() && cambio.top() > 600);
	// Un texto que no cabe se achica: no se sale de la pantalla.
	const Letra larga{u"Una línea inventada muy larga que se repite para llenar la pantalla "_s.repeated(8), u""_s};
	const QImage pintada = pintarLetra(EstiloLetra::deFabrica(false), larga, {1920, 1080});
	COMPROBAR(blancos(pintada, 0, 60) == 0 && blancos(pintada, 1020, 1080) == 0 && blancos(pintada, 100, 980) > 2000);
	motor.quitarLetra();
}

// Con una foto grande de fondo, pasar de parte no se traba.
void probarFondoGrande(Motor &motor, Programa &p, const QString &base)
{
	const QString foto = base + u"/grande.jpg"_s;
	{
		QImage i(6000, 4000, QImage::Format_RGB32);
		i.fill(QColor(0, 0x60, 0x60));
		COMPROBAR(i.save(foto, "JPG", 90));
	}
	const auto fondo = [&](const QString &cual, const QString &archivo) {
		p.ventana->abrirConfiguracion(u"himnos"_s);
		esperar(200);
		auto *c = en<QComboBox>(p.ventana.get(), u"fondoLetra1"_s);
		c->setCurrentIndex(c->findData(cual));
		en<QLineEdit>(p.ventana.get(), u"archivoFondoLetra1"_s)->setText(archivo);
		pulsa(p, u"aplicar"_s);
		p.ventana->cerrarConfiguracion();
		esperar(200);
	};
	escribirEn(p, u"1"_s);
	fondo(u"imagen"_s, foto);
	COMPROBAR(llega([&] { return casi(motor.capturar(SALA), 10, 10, QColor(0, 0x60, 0x60), 30); }, 5000));
	auto *siguiente = en<QPushButton>(p.ventana.get(), u"himnosSiguiente"_s);
	auto *anterior = en<QPushButton>(p.ventana.get(), u"himnosAnterior"_s);
	siguiente->click();
	esperar(300);
	double peor = 0;
	for (QPushButton *b : {siguiente, anterior, siguiente}) {
		QElapsedTimer t;
		t.start();
		b->click();
		peor = std::max(peor, t.nsecsElapsed() / 1e6);
		esperar(300);
	}
	std::printf("cambio de parte con fondo de 6000x4000: %.1f ms el peor\n", peor);
	COMPROBAR(peor < 40);
	fondo(u"color"_s, {});
	motor.quitarLetra();
}

// Una Biblia inventada en Zefania: Génesis con dos capítulos, Éxodo y Juan 3.
QString bibliaInventada(const QString &base, const QString &nombre, const QString &marca)
{
	const QString largo = u"frase inventada larga de %1, "_s.arg(marca).repeated(14) + u"fin."_s;
	const QString xml = u"<?xml version=\"1.0\" encoding=\"utf-8\"?><XMLBIBLE biblename=\"%1\">"
						"<BIBLEBOOK bnumber=\"1\"><CHAPTER cnumber=\"1\"><VERS vnumber=\"1\">Versículo ficticio uno de "
						"%2.</VERS><VERS vnumber=\"2\">Versículo ficticio dos de %2, con una piedra azul.</VERS></CHAPTER>"
						"<CHAPTER cnumber=\"2\"><VERS vnumber=\"1\">Versículo ficticio tres de %2.</VERS></CHAPTER>"
						"</BIBLEBOOK><BIBLEBOOK bnumber=\"19\"><CHAPTER cnumber=\"23\"><VERS vnumber=\"1\">Salmo uno de %2."
						"</VERS><VERS vnumber=\"2\">Salmo dos de %2.</VERS><VERS vnumber=\"3-4\">Salmo junto de %2.</VERS>"
						"<VERS vnumber=\"5\">Salmo cinco de %2.</VERS><VERS vnumber=\"6\">Salmo seis de %2.</VERS></CHAPTER>"
						"</BIBLEBOOK><BIBLEBOOK bnumber=\"2\"><CHAPTER cnumber=\"1\"><VERS vnumber=\"1\">Versículo "
						"ficticio cuatro de %2.</VERS></CHAPTER></BIBLEBOOK><BIBLEBOOK bnumber=\"43\"><CHAPTER cnumber=\"3\">"
						"<VERS vnumber=\"16\">%3</VERS></CHAPTER></BIBLEBOOK></XMLBIBLE>"_s.arg(nombre, marca, largo);
	const QString ruta = base + u'/' + nombre + u".xml"_s;
	escribir(ruta, xml.toUtf8());
	return ruta;
}

void probarBiblia(Motor &motor, Programa &p, const QString &base, const Entradas &e)
{
	p.ventana->sesion().lanzar(e.fondo, AMBAS);
	pulsa(p, u"pestanaBiblia"_s);
	// La pestaña elegida se distingue.
	const auto clase = [&](const QString &n) { return en<QPushButton>(p.ventana.get(), n)->property("clase"); };
	COMPROBAR(clase(u"pestanaBiblia"_s) == u"claro"_s && clase(u"pestanaHimnos"_s) != u"claro"_s);
	auto *aviso = en<QLabel>(p.ventana.get(), u"bibliaAviso"_s);
	auto *campo = en<QLineEdit>(p.ventana.get(), u"bibliaCampo"_s);
	const auto citar = [&](const QString &texto) {
		campo->setText(texto);
		emit campo->returnPressed();
		esperar(40);
	};
	const auto vista = [&]() -> QDialog * {
		for (QDialog *d : p.ventana->findChildren<QDialog *>(u"vistaBiblia"_s))
			if (d->isVisible())
				return d;
		return nullptr;
	};
	// Un archivo roto da un mensaje y nada más.
	escribir(base + u"/rota.xml"_s, "<XMLBIBLE><BIBLEBOOK");
	p.r.archivos = {base + u"/rota.xml"_s};
	elige(p, u"importarBiblia"_s);
	COMPROBAR(!vista() && aviso->isVisibleTo(p.ventana.get()) && aviso->text().contains(u"roto"_s));
	// La vista previa: nombre, qué trae, versículos y lo que falta.
	p.r.archivos = {bibliaInventada(base, u"Ensayo A"_s, u"marfil"_s)};
	elige(p, u"importarBiblia"_s);
	COMPROBAR(vista() != nullptr);
	if (!vista())
		return;
	const QString resumen = vista()->findChild<QPlainTextEdit *>(u"resumenBiblia"_s)->toPlainText();
	COMPROBAR(resumen.contains(u"4 libros"_s) && resumen.contains(u"Génesis 1:1"_s) &&
			  resumen.contains(u"Faltan 62 libros"_s));
	COMPROBAR(p.ventana->lateral().biblia().cuantas() == 0);
	foto(vista(), "importar Biblia");
	vista()->findChild<QPushButton *>(u"agregarBiblia"_s)->click();
	esperar(100);
	COMPROBAR(p.ventana->lateral().biblia().cuantas() == 1);
	p.r.archivos = {bibliaInventada(base, u"Ensayo B"_s, u"ébano"_s)};
	elige(p, u"importarBiblia"_s);
	vista()->findChild<QPushButton *>(u"agregarBiblia"_s)->click();
	esperar(100);
	auto *version = en<QComboBox>(p.ventana.get(), u"versionBiblia"_s);
	COMPROBAR(version->count() == 2);
	version->setCurrentText(u"Ensayo A"_s);

	// Cita y Enter: el texto con su referencia, en las dos salidas.
	citar(u"gn 1 1"_s);
	COMPROBAR(motor.letra().texto == u"Versículo ficticio uno de marfil."_s && motor.letra().pie == u"Génesis 1:1"_s);
	esperar(700);
	COMPROBAR(hayFranja(motor.capturar(YT)) && casi(motor.capturarPantalla(SALA), 10, 10, fondoSala));
	// Avanza cruzando capítulo y libro, y vuelve.
	const auto siguiente = [&] { pulsa(p, u"bibliaSiguiente"_s); return motor.letra().pie; };
	const auto anterior = [&] { pulsa(p, u"bibliaAnterior"_s); return motor.letra().pie; };
	const auto encendido = [&](const QString &n) { return en<QPushButton>(p.ventana.get(), n)->isEnabled(); };
	COMPROBAR(!encendido(u"bibliaAnterior"_s) && encendido(u"bibliaSiguiente"_s));
	COMPROBAR(siguiente() == u"Génesis 1:2"_s);
	// En el último del capítulo sigue encendido, y en el primero del siguiente, el de atrás.
	COMPROBAR(encendido(u"bibliaSiguiente"_s));
	COMPROBAR(siguiente() == u"Génesis 2:1"_s);
	COMPROBAR(encendido(u"bibliaSiguiente"_s) && encendido(u"bibliaAnterior"_s));
	COMPROBAR(siguiente() == u"Éxodo 1:1"_s);
	COMPROBAR(anterior() == u"Génesis 2:1"_s);
	COMPROBAR(anterior() == u"Génesis 1:2"_s);
	COMPROBAR(siguiente() == u"Génesis 2:1"_s);
	// Cambiar de versión conserva la cita.
	version->setCurrentText(u"Ensayo B"_s);
	COMPROBAR(motor.letra().pie == u"Génesis 2:1"_s && motor.letra().texto.contains(u"ébano"_s));
	QAction *conVersion = opcion(p, u"conVersion"_s);
	conVersion->setChecked(true);
	COMPROBAR(motor.letra().pie == u"Génesis 2:1 · Ensayo B"_s);
	conVersion->setChecked(false);
	// Un texto largo se divide solo y la tecla recorre sus trozos.
	citar(u"jn 3:16"_s);
	COMPROBAR(motor.letra().pie.startsWith(u"Juan 3:16 · 1 de "_s) && motor.letra().texto.size() <= 190);
	COMPROBAR(siguiente().startsWith(u"Juan 3:16 · 2 de "_s));
	COMPROBAR(anterior().startsWith(u"Juan 3:16 · 1 de "_s));
	// Las teclas del mando van ahora a la Biblia.
	QKeyEvent avanza(QEvent::KeyPress, Qt::Key_PageDown, Qt::NoModifier);
	QApplication::sendEvent(p.ventana.get(), &avanza);
	esperar(40);
	COMPROBAR(motor.letra().pie.startsWith(u"Juan 3:16 · 2 de "_s));
	// Por palabras, sin tildes.
	citar(u"PIEDRA azul"_s);
	COMPROBAR(motor.letra().pie == u"Génesis 1:2"_s);
	// Tras Enter se ve el capítulo, no los resultados.
	COMPROBAR(en<QListWidget>(p.ventana.get(), u"bibliaPartes"_s)->isVisibleTo(p.ventana.get()) &&
			  !en<QListWidget>(p.ventana.get(), u"bibliaResultados"_s)->isVisibleTo(p.ventana.get()));
	// Un rango: solo esos versículos, y Siguiente se detiene en el último.
	auto *lista = en<QListWidget>(p.ventana.get(), u"bibliaPartes"_s);
	auto *capitulo = en<QPushButton>(p.ventana.get(), u"bibliaCapitulo"_s);
	version->setCurrentText(u"Ensayo A"_s);
	citar(u"Sal 23:1-4"_s);
	COMPROBAR(motor.letra().pie == u"Salmo 23:1"_s && lista->count() == 3 && capitulo->isVisibleTo(p.ventana.get()));
	foto(p.ventana.get(), "panel Biblia con rango");
	COMPROBAR(siguiente() == u"Salmo 23:2"_s);
	COMPROBAR(siguiente() == u"Salmo 23:3-4"_s);
	COMPROBAR(!encendido(u"bibliaSiguiente"_s));
	QKeyEvent mas(QEvent::KeyPress, Qt::Key_PageDown, Qt::NoModifier);
	QApplication::sendEvent(p.ventana.get(), &mas);
	esperar(40);
	COMPROBAR(motor.letra().pie == u"Salmo 23:3-4"_s);
	version->setCurrentText(u"Ensayo B"_s);
	COMPROBAR(lista->count() == 3 && motor.letra().pie == u"Salmo 23:3-4"_s && motor.letra().texto.contains(u"ébano"_s) &&
			  !encendido(u"bibliaSiguiente"_s));
	pulsa(p, u"bibliaCapitulo"_s);
	COMPROBAR(lista->count() == 5 && !capitulo->isVisibleTo(p.ventana.get()) && encendido(u"bibliaSiguiente"_s));
	COMPROBAR(siguiente() == u"Salmo 23:5"_s);
	// Citar el segundo de los unidos enseña los dos.
	citar(u"Sal 23:4"_s);
	COMPROBAR(motor.letra().pie == u"Salmo 23:3-4"_s && motor.letra().texto.contains(u"junto"_s) && lista->count() == 5);
	citar(u"Sal 23:4-1"_s);
	COMPROBAR(aviso->text().contains(u"al revés"_s) && motor.letra().pie == u"Salmo 23:3-4"_s);
	citar(u"Sal 23:2-40"_s);
	COMPROBAR(aviso->text().contains(u"llega hasta el versículo 6"_s) && motor.letra().pie == u"Salmo 23:3-4"_s);
	version->setCurrentText(u"Ensayo A"_s);
	citar(u"PIEDRA azul"_s);
	version->setCurrentText(u"Ensayo B"_s);
	citar(u"Salmo 3:1"_s);
	COMPROBAR(aviso->text().contains(u"no está en esta versión"_s) && motor.letra().pie == u"Génesis 1:2"_s);
	campo->setText(u""_s);
	esperar(1100);
	foto(p.ventana.get(), "panel Biblia");
	pulsa(p, u"bibliaQuitar"_s);
	COMPROBAR(!motor.hayLetra());
	p.r.botones = {u"Quitar"_s};
	elige(p, u"quitarBiblia"_s);
	COMPROBAR(version->count() == 1);
	// Importar con un nombre escrito a mano que ya existe: se avisa y se pide confirmación.
	p.r.archivos = {bibliaInventada(base, u"Ensayo C"_s, u"cobre"_s)};
	elige(p, u"importarBiblia"_s);
	// Si no preguntara, la ventana se cerraría y se destruiría al agregar.
	const QPointer<QDialog> d(vista());
	COMPROBAR(d != nullptr);
	if (d) {
		auto *repetido = d->findChild<QLabel *>(u"nombreRepetido"_s);
		COMPROBAR(repetido->isHidden());
		d->findChild<QLineEdit *>(u"nombreBiblia"_s)->setText(u"ensayo a"_s);
		COMPROBAR(!repetido->isHidden());
		p.r.botones = {u"Cancelar"_s};
		d->findChild<QPushButton *>(u"agregarBiblia"_s)->click();
		esperar(100);
		COMPROBAR(d && d->isVisible() && version->count() == 1);
		if (d)
			d->close();
		esperar(40);
	}
	citar(u"gn 1 1"_s);
	COMPROBAR(motor.letra().texto.contains(u"marfil"_s));
	motor.quitarLetra();
	pulsa(p, u"pestanaHimnos"_s);
}

// Con 613 himnos inventados del tamaño de los de verdad.
void probarBusqueda(const QString &base)
{
	QJsonArray himnos;
	const QStringList palabras{u"alma"_s, u"camino"_s, u"mañana"_s, u"río"_s, u"canción"_s, u"estrella"_s, u"monte"_s};
	for (int n = 1; n <= 613; ++n) {
		QJsonArray partes;
		for (int i = 0; i < 12; ++i)
			partes.append(u"%1 %2 de prueba %3 con bastante relleno,\n%4 %5 para que pese como una línea."_s.arg(
				palabras[n % 7], palabras[(n + i) % 7]).arg(i).arg(palabras[(n * 3 + i) % 7], palabras[i % 7]));
		himnos.append(QJsonObject{{u"numero"_s, n}, {u"titulo"_s, u"Título inventado %1"_s.arg(n)},
								  {u"diapositivas"_s, partes}});
	}
	escribir(base + u"/grande.json"_s, QJsonDocument(himnos).toJson());
	Himnario h(base + u"/grande"_s);
	COMPROBAR(h.importar(base + u"/grande.json"_s).isEmpty() && h.cuantos() == 613);
	qint64 peor = 0;
	for (const QString &busca : {u"6"_s, u"61"_s, u"613"_s, u"c"_s, u"cancion"_s, u"rio estrella"_s, u"no esta"_s}) {
		QElapsedTimer t;
		t.start();
		h.buscar(busca);
		peor = std::max(peor, t.nsecsElapsed());
	}
	std::printf("búsqueda entre 613: %.1f ms la peor\n", peor / 1e6);
	COMPROBAR(peor < 30000000);
	COMPROBAR(h.buscar(u"613"_s).first() == 613);
}

// El himnario de verdad, si está: cuántos hay y que ninguno pierda texto. Sin imprimir
// letras.
void probarHimnarioReal()
{
	QFile f(QString::fromUtf8(HIMNARIO));
	if (!f.open(QIODevice::ReadOnly)) {
		std::printf("No está el himnario real: no se comprueba.\n");
		return;
	}
	QString motivo;
	const QList<Himno> himnos = leerHimnario(f.readAll(), &motivo);
	int partes = 0, malos = 0;
	for (const Himno &h : himnos) {
		QString junto, repartido;
		for (const QString &d : h.diapositivas)
			junto += d + u' ';
		const QList<Parte> lista = partesDe(h);
		for (const Parte &p : lista) {
			repartido += p.texto + u' ';
			malos += p.texto.isEmpty() || p.texto.count(u'\n') > 1;
		}
		// Solo se quitan los números de estrofa y la palabra «coro».
		static const QRegularExpression marcas(u"(^|\\s)(\\d{1,2}[\\.\\)]|[Cc][Oo][Rr][Oo][:\\.]?)(?=\\s|\\p{L})"_s);
		malos += sinAdornos(junto.remove(marcas)) != sinAdornos(repartido.remove(marcas));
		partes += int(lista.size());
	}
	std::printf("himnario real: %d himnos, %d partes, %d con problemas\n", int(himnos.size()), partes, malos);
	COMPROBAR(himnos.size() == 613 && malos == 0);
}

void retratar(Motor &motor, Programa &p, const Entradas &e, const QSize &tamano)
{
	const QString marca = u" %1x%2"_s.arg(tamano.width()).arg(tamano.height());
	p.ventana->resize(tamano);
	p.ventana->sesion().lanzar(e.fondo, AMBAS);
	escribirEn(p, u"7"_s);
	esperar(1100);
	auto *lista = en<QListWidget>(p.ventana.get(), u"himnosPartes"_s);
	// La lista entera está a la vista: una sola barra, la suya.
	COMPROBAR(lista->viewport()->visibleRegion().boundingRect().height() == lista->viewport()->height());
	const int partes = seVen(lista);
	std::printf("%dx%d: se ven %d partes\n", tamano.width(), tamano.height(), partes);
	COMPROBAR(partes >= (tamano.height() < 900 ? 3 : 6));
	foto(p.ventana.get(), ("panel de himnos" + marca).toUtf8().constData());
	// A esa altura los monitores se ven enteros: nada los aplasta.
	const QLayoutItem *monitores = en<QFrame>(p.ventana.get(), u"lateral"_s)->parentWidget()->layout()->itemAt(0);
	COMPROBAR(monitores->geometry().height() >= monitores->minimumSize().height());
	COMPROBAR(en<QFrame>(p.ventana.get(), u"lateral"_s)->width() > 200);
	elige(p, u"editarHimno"_s);
	foto(editor(p), ("editar himno" + marca).toUtf8().constData());
	editor(p)->close();
	const QString carpeta = qEnvironmentVariable("CAPTURAS");
	if (!carpeta.isEmpty()) {
		motor.capturar(YT).save(carpeta + u"/youtube con franja.png"_s);
		motor.capturarPantalla(SALA).save(carpeta + u"/sala con letra.png"_s);
	}
	motor.quitarLetra();
	// El panel de la Biblia a esa altura.
	pulsa(p, u"pestanaBiblia"_s);
	auto *campo = en<QLineEdit>(p.ventana.get(), u"bibliaCampo"_s);
	campo->setText(u"gn 1 2"_s);
	emit campo->returnPressed();
	esperar(1100);
	foto(p.ventana.get(), ("panel Biblia" + marca).toUtf8().constData());
	motor.quitarLetra();
	pulsa(p, u"pestanaHimnos"_s);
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
		std::this_thread::sleep_for(std::chrono::seconds(150));
		std::printf("La prueba no termina; la última comprobación fue la de la línea %d\n", ultimaLinea.load());
		std::_Exit(4);
	}).detach();

	QTemporaryDir temporal;
	const QString base = temporal.path();
	const QString imagenAzul = pintar(base + u"/azul.png"_s, azul);
	const QString imagenVerde = pintar(base + u"/verde.png"_s, verde);
	probarBusqueda(base);
	probarHimnarioReal();
	QString motivo;
	std::unique_ptr<Motor> motor = Motor::iniciar({base + u"/motor"_s, false}, &motivo);
	if (!motor) {
		std::printf("No arranca el motor: %s\n", qPrintable(motivo));
		return 1;
	}
	{
		Programa p(*motor, base + u"/configuracion"_s);
		motor->ponerTransicion(YT, Transicion::Corte);
		motor->ponerTransicion(SALA, Transicion::Corte);
		Proyecto proyecto;
		Entradas e;
		e.fondo = proyecto.agregar(entrada(u"Fondo"_s, TipoContenido::Imagen, imagenAzul));
		e.otra = proyecto.agregar(entrada(u"Otra"_s, TipoContenido::Imagen, imagenVerde));
		e.pieza = proyecto.agregar(entrada(u"Himnos"_s, TipoContenido::Himnos));
		Entrada c = entrada(u"Cámara y letra"_s, TipoContenido::Composicion);
		Pieza letra, camara;
		letra.id = QUuid::createUuid();
		letra.nombre = u"Letra"_s;
		letra.contenido = {TipoContenido::Himnos, {}};
		letra.contenido.ajustes = {{u"estilo"_s, u"franja"_s}};
		letra.rectangulo = {0, 0, 1920, 1080};
		camara.id = QUuid::createUuid();
		camara.nombre = u"Cámara"_s;
		camara.contenido = {TipoContenido::Imagen, imagenVerde};
		camara.rectangulo = {0, 0, 1920, 1080};
		c.piezas = {letra, camara};
		e.composicion = proyecto.agregar(c);
		p.ventana->usarSinGuardar(proyecto, u"Himnos"_s);
		p.ventana->resize(1600, 900);
		esperar(300);

		probarSalidas(*motor, p, base, e);
		probarPiezas(*motor, p, e);
		probarMuchosCambios(*motor, p, e);
		probarBiblia(*motor, p, base, e);
		probarEdicion(*motor, p, base);
		probarFalloAlGuardar(base);
		probarFondoGrande(*motor, p, base);
		probarEstilo(*motor, p, base, e);
		// Un himno largo, para ver cuántas partes caben.
		elige(p, u"nuevoHimno"_s);
		QDialog *nuevo = editor(p);
		QStringList estrofas;
		for (int i = 1; i <= 8; ++i)
			estrofas.append(u"%1. Una primera línea inventada bien larga, la número %1,\ny su compañera."_s.arg(i));
		nuevo->findChild<QLineEdit *>(u"tituloDeHimno"_s)->setText(u"Canto largo de prueba"_s);
		nuevo->findChild<QPlainTextEdit *>(u"letraDeHimno"_s)->setPlainText(estrofas.join(u"\n\n"_s));
		nuevo->findChild<QPushButton *>(u"guardarHimno"_s)->click();
		esperar(100);
		retratar(*motor, p, e, {1440, 900});
		retratar(*motor, p, e, {1366, 768});

		// El informe dice cuántos hay, y las letras no quedan en el registro.
		p.r.guardar = base + u"/informe.zip"_s;
		p.r.botones = {u"Guardar…"_s};
		p.ventana->guardarInforme();
		COMPROBAR(QFile::exists(p.r.guardar));
		QDir().mkpath(base + u"/informe"_s);
		COMPROBAR(hecho(qEnvironmentVariable("SystemRoot") + u"/System32/tar.exe"_s,
						{u"-xf"_s, p.r.guardar, u"-C"_s, base + u"/informe"_s}));
		const QByteArray informe = leer(base + u"/informe/informe.txt"_s) + leer(base + u"/informe/registro.log"_s);
		COMPROBAR(informe.contains("Himnos: 7") && !informe.contains("ensayo") && !informe.contains("inventada"));
		// Los destinos y el himnario se recuerdan.
		destino(p, YT)->setChecked(false);
		p.reabrir();
		p.ventana->usarSinGuardar(proyecto, u"Himnos"_s);
		COMPROBAR(!destino(p, YT)->isChecked() && destino(p, SALA)->isChecked());
		COMPROBAR(p.ventana->lateral().himnos().himnario().cuantos() == 7 && !motor->hayLetra());
	}
	int revisados = 0;
	for (QDirIterator it(base + u"/motor"_s, QDir::Files, QDirIterator::Subdirectories); it.hasNext(); ++revisados) {
		const QByteArray dentro = leer(it.next());
		COMPROBAR(!dentro.contains("ensayo") && !dentro.contains("Coro de prueba"));
	}
	COMPROBAR(revisados > 0);
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
