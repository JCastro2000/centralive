// Transmisión de verdad contra un receptor local (ffmpeg escuchando en 127.0.0.1),
// configuración, clave, filtros y salidas. No se conecta a ningún servidor externo.

#include "programa.h"

#include "escritorio.h"

#include "captura.h"
#include "clave.h"

#include <util/base.h>

#include <QDirIterator>
#include <QImageReader>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QTcpServer>
#include <QTcpSocket>

namespace {

const QString laClave = u"clave-secreta-Q7z9-x41p"_s;

// Con la variable CAPTURAS puesta, guarda ahí imágenes para revisar el aspecto.
void foto(QWidget *w, const char *nombre)
{
	const QString carpeta = qEnvironmentVariable("CAPTURAS");
	if (carpeta.isEmpty() || !w)
		return;
	if (w->isMinimized())
		w->showNormal();
	// Un segundo y algo, para que la barra de estado esté al día.
	esperar(1200);
	QDir().mkpath(carpeta);
	// Solo cuenta si falla: el total no debe depender de si se piden capturas.
	if (!imagenDeVentana(w).save(carpeta + u'/' + QString::fromUtf8(nombre) + u".png"_s))
		comprobar(false, nombre, __FILE__, __LINE__);
}

int puertoLibre()
{
	QTcpServer s;
	s.listen(QHostAddress::LocalHost);
	return s.serverPort();
}

// ffmpeg haciendo de servidor: guarda tal cual lo que recibe.
struct Receptor {
	QProcess proceso;
	QString archivo;

	Receptor(const QString &ruta, int puerto, bool srt = false) : archivo(ruta)
	{
		sinVentana(proceso);
		proceso.setProcessChannelMode(QProcess::MergedChannels);
		const QStringList entrada =
			srt ? QStringList{u"-i"_s, u"srt://127.0.0.1:%1?mode=listener"_s.arg(puerto)}
				: QStringList{u"-f"_s,      u"flv"_s, u"-listen"_s,
							  u"1"_s,       u"-i"_s,  u"rtmp://127.0.0.1:%1/vivo"_s.arg(puerto)};
		// Sin analizar mucho antes de escribir, para medir cuándo llega el video.
		proceso.start(QString::fromUtf8(FFMPEG), QStringList{u"-v"_s, u"error"_s, u"-y"_s, u"-analyzeduration"_s,
															 u"500000"_s, u"-probesize"_s, u"200000"_s} +
													 entrada +
													 QStringList{u"-c"_s, u"copy"_s, u"-flush_packets"_s, u"1"_s, ruta});
		COMPROBAR(proceso.waitForStarted(5000));
		esperar(300);
	}
	~Receptor() { cortar(); }
	void cortar()
	{
		if (proceso.state() == QProcess::NotRunning)
			return;
		proceso.kill();
		proceso.waitForFinished(5000);
	}
	// Al dejar de enviar, ffmpeg cierra el archivo solo.
	void terminar()
	{
		if (!proceso.waitForFinished(5000))
			cortar();
	}
};

QByteArray sondear(const QString &archivo, const QStringList &pedir)
{
	QProcess p;
	sinVentana(p);
	p.start(QString::fromUtf8(FFPROBE),
			QStringList{u"-v"_s, u"error"_s} + pedir + QStringList{u"-of"_s, u"json"_s, archivo});
	p.waitForFinished(30000);
	return p.readAllStandardOutput();
}

QJsonObject pista(const QString &archivo, const QString &tipo)
{
	const QJsonDocument d = QJsonDocument::fromJson(sondear(archivo, {u"-show_streams"_s}));
	for (const QJsonValue &s : d.object()[u"streams"_s].toArray())
		if (s[u"codec_type"_s].toString() == tipo)
			return s.toObject();
	return {};
}

double duracion(const QString &archivo)
{
	const QJsonDocument d = QJsonDocument::fromJson(sondear(archivo, {u"-show_format"_s}));
	return d.object()[u"format"_s][u"duration"_s].toString().toDouble();
}

struct Recibido {
	double segundos = 0;
	double kbps = 0;
	// Entre fotogramas clave.
	double claveCada = 0;
	int cuadros = 0;
};

Recibido medir(const QString &archivo)
{
	const QJsonDocument d = QJsonDocument::fromJson(
		sondear(archivo, {u"-select_streams"_s, u"v:0"_s, u"-show_entries"_s, u"packet=pts_time,size,flags"_s}));
	Recibido r;
	double primero = -1, ultimo = 0, bytes = 0;
	QList<double> claves;
	for (const QJsonValue &p : d.object()[u"packets"_s].toArray()) {
		const double t = p[u"pts_time"_s].toString().toDouble();
		if (primero < 0)
			primero = t;
		ultimo = std::max(ultimo, t);
		bytes += p[u"size"_s].toString().toDouble();
		if (p[u"flags"_s].toString().startsWith(u'K'))
			claves.append(t);
		++r.cuadros;
	}
	r.segundos = ultimo - primero;
	if (r.segundos > 0)
		r.kbps = bytes * 8 / r.segundos / 1000;
	if (claves.size() > 1)
		// El mayor hueco: el codificador puede poner alguno de más, pero no de menos.
		for (int i = 1; i < claves.size(); ++i)
			r.claveCada = std::max(r.claveCada, claves.at(i) - claves.at(i - 1));
	return r;
}

// Escribe en un campo de la pantalla de configuración.
template<class T> T *campo(Programa &p, const QString &nombre)
{
	auto *pantalla = p.ventana->findChild<QWidget *>(u"configuracion"_s);
	T *w = pantalla ? pantalla->findChild<T *>(nombre) : nullptr;
	if (!w) {
		std::printf("No hay campo «%s»\n", qPrintable(nombre));
		COMPROBAR(false);
		std::_Exit(1);
	}
	return w;
}
void elegir(Programa &p, const QString &nombre, const QVariant &valor)
{
	auto *c = campo<QComboBox>(p, nombre);
	const int i = c->findData(valor);
	if (i < 0 && c->isEditable()) {
		c->setCurrentText(valor.toString());
	} else {
		COMPROBAR(i >= 0);
		c->setCurrentIndex(i);
	}
	esperar(10);
}
void numero(Programa &p, const QString &nombre, int v)
{
	campo<QSpinBox>(p, nombre)->setValue(v);
}
void escribirEn(Programa &p, const QString &nombre, const QString &v)
{
	campo<QLineEdit>(p, nombre)->setText(v);
}
void marcar(Programa &p, const QString &nombre, bool v)
{
	campo<QCheckBox>(p, nombre)->setChecked(v);
	esperar(10);
}
void pulsar(Programa &p, const QString &nombre)
{
	campo<QPushButton>(p, nombre)->click();
	esperar(30);
}
bool aplicar(Programa &p)
{
	pulsar(p, u"aplicar"_s);
	const QString error = campo<QLabel>(p, u"error"_s)->text();
	if (!error.isEmpty())
		std::printf("Al aplicar: %s\n", qPrintable(error));
	return error.isEmpty();
}

QColor pixel(const Programa &p, const QUuid &salida = YT)
{
	const QImage i = p.motor.capturar(salida);
	return i.isNull() ? QColor() : i.pixelColor(i.width() / 2, i.height() / 2);
}
bool cerca(const QColor &a, const QColor &b, int margen = 50)
{
	return a.isValid() && std::abs(a.red() - b.red()) < margen && std::abs(a.green() - b.green()) < margen &&
		   std::abs(a.blue() - b.blue()) < margen;
}

QJsonObject ajustesDelCodificador(const char *nombre)
{
	obs_encoder_t *e = obs_get_encoder_by_name(nombre);
	if (!e)
		return {};
	obs_data_t *d = obs_encoder_get_settings(e);
	QJsonObject o = QJsonDocument::fromJson(obs_data_get_json(d)).object();
	o.insert(u"id"_s, QString::fromUtf8(obs_encoder_get_id(e)));
	obs_data_release(d);
	obs_encoder_release(e);
	return o;
}

struct Medios {
	QString carpeta, rojo, verde, ruido;
};

// Comprobación previa, transmisión, reconexión, cierre de golpe y fallo del codificador.
void probarTransmision(Motor &motor, const Medios &m, const QString &base)
{
	Programa p(motor, base + u"/transmision"_s);
	bool conexion = false;
	qint64 libres = 500000000000LL;
	const auto inyectar = [&] {
		p.ventana->dialogos.probarConexion = [&](const QString &, int, std::function<void(bool)> listo) {
			listo(conexion);
		};
		p.ventana->dialogos.discoLibre = [&](const QString &) { return libres; };
	};
	inyectar();
	p.soltar({QUrl::fromLocalFile(m.ruido)});
	p.boton(p.recuadro(u"ruido"_s), u"Repetir en bucle"_s)->click();
	esperar(30);

	// Sin clave no se puede, y el botón lleva a donde se pone.
	QStringList malas;
	bool puede = true;
	p.alDialogo([&](QDialog *d) {
		for (QFrame *f : d->findChildren<QFrame *>(u"comprobacion"_s))
			if (!f->property("bien").toBool())
				malas.append(f->property("titulo").toString());
		puede = d->findChild<QPushButton *>(u"empezar"_s)->isEnabled();
		foto(d, "antes-de-transmitir");
		d->findChild<QPushButton *>(u"YouTube"_s)->click();
	});
	p.ventana->findChild<QPushButton *>(u"transmitir"_s)->click();
	esperar(30);
	COMPROBAR(!puede && malas.contains(u"YouTube"_s) && malas.contains(u"Internet"_s) &&
			  malas.contains(u"Sala"_s) && malas.contains(u"Imagen en YouTube"_s));
	COMPROBAR(p.ventana->findChild<QWidget *>(u"configuracion"_s) != nullptr && !motor.transmitiendo());

	// La clave, oculta; se guarda cifrada.
	const int puerto = puertoLibre();
	COMPROBAR(campo<QLineEdit>(p, u"clave"_s)->echoMode() == QLineEdit::Password);
	pulsar(p, u"mostrarClave"_s);
	COMPROBAR(campo<QLineEdit>(p, u"clave"_s)->echoMode() == QLineEdit::Normal);
	pulsar(p, u"mostrarClave"_s);
	elegir(p, u"servicio"_s, u"personalizado"_s);
	escribirEn(p, u"servidor"_s, u"rtmp://127.0.0.1:%1/vivo"_s.arg(puerto));
	escribirEn(p, u"clave"_s, laClave);
	numero(p, u"esperaReintentoS"_s, 2);
	COMPROBAR(campo<QSpinBox>(p, u"reintentos"_s)->value() == 0 &&
			  campo<QSpinBox>(p, u"reintentos"_s)->text() == u"Sin límite"_s);
	p.ventana->abrirConfiguracion(u"codificacion"_s);
	auto *tasa = campo<QWidget>(p, u"opcionesCodificador"_s)->findChild<QSpinBox *>(u"bitrate"_s);
	COMPROBAR(tasa && tasa->value() == 6000);
	tasa->setValue(3000);
	p.ventana->abrirConfiguracion(u"general"_s);
	marcar(p, u"grabarAlTransmitir"_s, true);
	COMPROBAR(aplicar(p));
	COMPROBAR(p.ventana->clave() == laClave);
	pulsar(p, u"volver"_s);

	auto *receptor = new Receptor(p.configuracion + u"/recibido1.flv"_s, puerto);
	p.clic(u"ruido"_s);
	p.dobleClic(u"ruido"_s);
	// Sin internet y sin disco se avisa, pero se deja.
	libres = 2000000000;
	malas.clear();
	p.alDialogo([&](QDialog *d) {
		for (QFrame *f : d->findChildren<QFrame *>(u"comprobacion"_s))
			if (!f->property("bien").toBool())
				malas.append(f->property("titulo").toString());
		COMPROBAR(d->findChild<QCheckBox *>(u"grabarTambien"_s)->isChecked());
		d->findChild<QPushButton *>(u"empezar"_s)->click();
	});
	p.ventana->findChild<QPushButton *>(u"transmitir"_s)->click();
	COMPROBAR(malas.contains(u"Disco"_s) && malas.contains(u"Internet"_s) && !malas.contains(u"YouTube"_s));
	libres = 500000000000LL;
	conexion = true;
	COMPROBAR(llega([&] { return motor.estadoTransmision().conectada; }, 6000));
	COMPROBAR(motor.grabando());
	const QString grabacion = motor.archivoGrabacion();
	COMPROBAR(p.ventana->sinSuspension());
	COMPROBAR(ajustesDelCodificador("video de la transmisión")[u"bitrate"_s].toInt() == 3000);
	COMPROBAR(ajustesDelCodificador("audio de la transmisión")[u"bitrate"_s].toInt() == 160);
	COMPROBAR(ajustesDelCodificador("video de la grabación")[u"bitrate"_s].toInt() != 3000);

	foto(p.ventana.get(), "transmitiendo");
	// Al aire solo cambia la tasa de bits.
	p.ventana->abrirConfiguracion(u"codificacion"_s);
	COMPROBAR(!campo<QComboBox>(p, u"codificador"_s)->isEnabled());
	auto *opciones = campo<QWidget>(p, u"opcionesCodificador"_s);
	COMPROBAR(opciones->findChild<QSpinBox *>(u"bitrate"_s)->isEnabled());
	COMPROBAR(!opciones->findChild<QSpinBox *>(u"keyint_sec"_s)->isEnabled());
	p.ventana->abrirConfiguracion(u"video"_s);
	COMPROBAR(!campo<QComboBox>(p, u"base"_s)->isEnabled());
	COMPROBAR(campo<QLabel>(p, u"bloqueo"_s)->isVisibleTo(p.ventana.get()));
	Configuracion otra = p.ventana->configuracion();
	otra.cuadros = 60;
	COMPROBAR(!p.ventana->aplicarConfiguracion(otra, std::nullopt).isEmpty());
	pulsar(p, u"volver"_s);

	esperar(4800);
	COMPROBAR(motor.estadoTransmision().kbps > 1000 && motor.estadoTransmision().cuadros > 90);

	// No se cambia de proyecto ni se cierra sin confirmar.
	p.r.titulos.clear();
	p.r.botones = {u"Cancelar"_s};
	p.ventana->close();
	COMPROBAR(p.ventana->isVisible() && motor.transmitiendo() && p.r.textos.last().contains(u"transmitiendo"_s));
	const QString ajeno = p.configuracion + u"/ajeno.json"_s;
	COMPROBAR(Almacen::guardar(Proyecto(), ajeno).correcto);
	p.r.botones = {u"Cancelar"_s};
	p.ventana->abrirRuta(ajeno);
	COMPROBAR(p.r.titulos.last() == u"Cambiar de proyecto"_s && p.proyecto().entradas().size() == 1);

	// Se corta la red: aviso, reintentos a ritmo constante y la grabación sigue.
	Configuracion rapida = p.ventana->configuracion();
	rapida.esperaReintentoS = 1;
	COMPROBAR(p.ventana->aplicarConfiguracion(rapida, std::nullopt).isEmpty());
	const int cuadrosAntes = motor.estadoTransmision().cuadros;
	receptor->cortar();
	delete receptor;
	QElapsedTimer corte;
	corte.start();
	COMPROBAR(llega([&] { return motor.estadoTransmision().reconectando; }, 8000));
	COMPROBAR(llega([&] { return p.ventana->alerta() == u"Se cortó la conexión"_s; }, 3000));
	COMPROBAR(motor.grabando());
	auto *boton = p.ventana->findChild<QPushButton *>(u"transmitir"_s);
	COMPROBAR(boton->text() == u"Reconectando"_s);
	COMPROBAR(motor.estadoTransmision().kbps == 0);
	esperar(1200);
	const auto enLaBarra = [&](const QString &texto) {
		for (QLabel *l : p.ventana->findChildren<QLabel *>())
			if (l->text().contains(texto))
				return true;
		return false;
	};
	COMPROBAR(enLaBarra(u"Reconectando 00:"_s) && enLaBarra(u"      0 kbps"_s));
	foto(p.ventana.get(), "aviso-reconexion");
	// Lo bastante largo para que una espera que creciera ya fuera de muchos segundos.
	// El hueco entre un intento y el siguiente no crece.
	int ultimo = motor.estadoTransmision().reintento;
	qint64 desde = -1, mayor = 0;
	while (corte.elapsed() < 22000) {
		esperar(100);
		if (const int n = motor.estadoTransmision().reintento; n != ultimo) {
			if (desde >= 0)
				mayor = std::max(mayor, corte.elapsed() - desde);
			desde = corte.elapsed();
			ultimo = n;
		}
	}
	mayor = std::max(mayor, corte.elapsed() - desde);
	std::printf("mayor hueco entre intentos: %.1f s\n", mayor / 1000.0);
	COMPROBAR(desde >= 0 && mayor < 4500);
	const int intentos = motor.estadoTransmision().reintento;
	COMPROBAR(intentos >= 8);
	QElapsedTimer vuelta;
	vuelta.start();
	receptor = new Receptor(p.configuracion + u"/recibido2.flv"_s, puerto);
	const bool llegaVideo = llega([&] { return QFileInfo(receptor->archivo).size() > 0; }, 20000);
	std::printf("corte de %.0f s: video otra vez a los %.1f s de volver el receptor (intento %d)\n",
				(corte.elapsed() - vuelta.elapsed()) / 1000.0, vuelta.elapsed() / 1000.0,
				intentos);
	COMPROBAR(llegaVideo && vuelta.elapsed() < 4500);
	COMPROBAR(llega([&] { return motor.estadoTransmision().conectada; }, 3000));
	esperar(1500);
	COMPROBAR(llega([&] { return p.ventana->alerta().isEmpty(); }, 3000));
	// Los cuadros se cuentan desde que empezó, sumando las conexiones.
	COMPROBAR(motor.estadoTransmision().cuadros > cuadrosAntes);
	COMPROBAR(boton->text() == u"Transmitiendo"_s);

	// «Reintentar ahora» no espera.
	rapida.esperaReintentoS = 10;
	COMPROBAR(p.ventana->aplicarConfiguracion(rapida, std::nullopt).isEmpty());
	receptor->cortar();
	delete receptor;
	COMPROBAR(llega([&] { return p.ventana->alerta() == u"Se cortó la conexión"_s; }, 8000));
	receptor = new Receptor(p.configuracion + u"/recibido2c.flv"_s, puerto);
	QElapsedTimer pulsado;
	pulsado.start();
	p.ventana->findChild<QPushButton *>(u"reintentar"_s)->click();
	COMPROBAR(llega([&] { return motor.estadoTransmision().conectada; }, 5000) && pulsado.elapsed() < 5000);
	const double grabados = motor.tiempoGrabacionMs() / 1000.0;

	// Detener pide confirmación y no detiene la grabación.
	p.r.botones = {u"Cancelar"_s};
	p.ventana->findChild<QPushButton *>(u"transmitir"_s)->click();
	COMPROBAR(motor.transmitiendo());
	p.r.botones = {u"Detener"_s};
	p.ventana->findChild<QPushButton *>(u"transmitir"_s)->click();
	COMPROBAR(!motor.transmitiendo() && motor.grabando());
	receptor->terminar();
	delete receptor;
	motor.detenerGrabacion();

	const QString uno = p.configuracion + u"/recibido1.flv"_s;
	const QJsonObject video = pista(uno, u"video"_s);
	const QJsonObject audio = pista(uno, u"audio"_s);
	COMPROBAR(video[u"codec_name"_s].toString() == u"h264"_s);
	COMPROBAR(video[u"width"_s].toInt() == 1920 && video[u"height"_s].toInt() == 1080);
	COMPROBAR(video[u"r_frame_rate"_s].toString() == u"30/1"_s);
	COMPROBAR(audio[u"codec_name"_s].toString() == u"aac"_s && audio[u"sample_rate"_s].toString() == u"48000"_s &&
			  audio[u"channels"_s].toInt() == 2);
	const Recibido r = medir(uno);
	std::printf("recibido: %.1f s, %d cuadros, %.0f kbps, clave cada %.2f s; grabados %.1f s\n", r.segundos,
				r.cuadros, r.kbps, r.claveCada, grabados);
	COMPROBAR(r.segundos > 4 && std::abs(r.claveCada - 2.0) < 0.1);
	COMPROBAR(r.kbps > 2200 && r.kbps < 3900);
	COMPROBAR(medir(p.configuracion + u"/recibido2.flv"_s).cuadros > 20);
	COMPROBAR(duracion(grabacion) > grabados - 1.5);

	// El programa se cerró transmitiendo: se ofrece seguir y nunca empieza solo.
	const auto marcaDeCorte = [&] {
		p.ventana.reset();
		QSettings s(p.configuracion + u"/ajustes.ini"_s, QSettings::IniFormat);
		s.setValue(u"transmitiendo"_s, true);
	};
	marcaDeCorte();
	p.r.titulos.clear();
	p.r.botones = {u"Cancelar"_s};
	p.abrir();
	inyectar();
	COMPROBAR(p.r.titulos.contains(u"El programa se cerró transmitiendo"_s) && !motor.transmitiendo());
	marcaDeCorte();
	receptor = new Receptor(p.configuracion + u"/recibido3.flv"_s, puerto);
	p.r.botones = {u"Seguir transmitiendo"_s};
	p.abrir();
	inyectar();
	COMPROBAR(llega([&] { return motor.estadoTransmision().conectada; }, 6000));
	p.r.botones = {u"Detener"_s};
	p.ventana->findChild<QPushButton *>(u"transmitir"_s)->click();
	motor.detenerGrabacion();
	delete receptor;

	// Si no arranca el codificador de la tarjeta, se ofrece x264.
	Configuracion mala = p.ventana->configuracion();
	mala.codificador = u"obs_nvenc_que_no_existe"_s;
	mala.grabarAlTransmitir = false;
	COMPROBAR(p.ventana->aplicarConfiguracion(mala, std::nullopt).isEmpty());
	receptor = new Receptor(p.configuracion + u"/recibido4.flv"_s, puerto);
	p.r.titulos.clear();
	p.r.botones = {u"Usar x264"_s};
	p.ventana->iniciarTransmision();
	COMPROBAR(p.r.titulos.value(0) == u"No arrancó el codificador"_s);
	COMPROBAR(llega([&] { return motor.estadoTransmision().conectada; }, 6000));
	COMPROBAR(ajustesDelCodificador("video de la transmisión")[u"id"_s].toString() == u"obs_x264"_s);
	esperar(800);
	p.ventana->detenerTransmision();
	receptor->terminar();
	delete receptor;
	COMPROBAR(pista(p.configuracion + u"/recibido4.flv"_s, u"video"_s)[u"codec_name"_s].toString() == u"h264"_s);

	// SRT contra el mismo receptor.
	const int puertoSrt = puertoLibre();
	Configuracion porSrt = p.ventana->configuracion();
	porSrt.servidor = u"srt://127.0.0.1:%1"_s.arg(puertoSrt);
	COMPROBAR(p.ventana->aplicarConfiguracion(porSrt, std::nullopt).isEmpty());
	receptor = new Receptor(p.configuracion + u"/recibido5.ts"_s, puertoSrt, true);
	p.r.titulos.clear();
	p.ventana->iniciarTransmision();
	COMPROBAR(p.r.titulos.isEmpty());
	COMPROBAR(llega([&] { return motor.estadoTransmision().conectada; }, 6000));
	COMPROBAR(llega([&] { return QFileInfo(receptor->archivo).size() > 1600000; }, 8000));
	p.ventana->detenerTransmision();
	receptor->terminar();
	delete receptor;
	COMPROBAR(medir(p.configuracion + u"/recibido5.ts"_s).cuadros > 30);
	COMPROBAR(pista(p.configuracion + u"/recibido5.ts"_s, u"video"_s)[u"width"_s].toInt() == 1920);

	// El registro tapa la clave aunque algo la escriba.
	blog(LOG_INFO, "prueba: %s", laClave.toUtf8().constData());
}

// Cada campo se cambia, se guarda, se reabre y llega al motor.
void probarConfiguracion(Motor &motor, const Medios &m, const QString &base)
{
	Programa p(motor, base + u"/configuracion"_s);
	const int puerto = puertoLibre();
	const QString carpeta = p.configuracion + u"/otra carpeta"_s;
	p.soltar({QUrl::fromLocalFile(m.ruido)});
	p.ventana->abrirConfiguracion();

	p.ventana->abrirConfiguracion(u"general"_s);
	marcar(p, u"grabarAlTransmitir"_s, true);
	marcar(p, u"confirmarDetener"_s, false);
	marcar(p, u"avisarDisco"_s, false);
	marcar(p, u"salaAlIniciar"_s, true);
	marcar(p, u"confirmarDetenerGrabacion"_s, false);
	elegir(p, u"prioridad"_s, u"debajo"_s);
	marcar(p, u"navegadorAcelerado"_s, false);
	p.ventana->abrirConfiguracion(u"emision"_s);
	marcar(p, u"tasaDinamica"_s, true);
	marcar(p, u"optimizarRed"_s, true);
	elegir(p, u"servicio"_s, u"personalizado"_s);
	escribirEn(p, u"servidor"_s, u"rtmp://127.0.0.1:%1/vivo"_s.arg(puerto));
	escribirEn(p, u"usuario"_s, u"alguien"_s);
	marcar(p, u"reconectar"_s, false);
	numero(p, u"reintentos"_s, 7);
	numero(p, u"esperaReintentoS"_s, 3);
	escribirEn(p, u"clave"_s, laClave);
	p.ventana->abrirConfiguracion(u"codificacion"_s);
	elegir(p, u"codificador"_s, u"obs_x264"_s);
	elegir(p, u"escala"_s, u"640x360"_s);
	elegir(p, u"audioKbps"_s, 128);
	campo<QWidget>(p, u"opcionesCodificador"_s)->findChild<QSpinBox *>(u"bitrate"_s)->setValue(1500);
	campo<QWidget>(p, u"opcionesCodificador"_s)->findChild<QSpinBox *>(u"keyint_sec"_s)->setValue(1);
	p.ventana->abrirConfiguracion(u"grabacion"_s);
	escribirEn(p, u"carpeta"_s, carpeta);
	elegir(p, u"formato"_s, u"mp4"_s);
	numero(p, u"dividirMinutos"_s, 0);
	numero(p, u"dividirMB"_s, 1);
	escribirEn(p, u"nombreArchivo"_s, u"%CCYY-%MM-%DD %hh-%mm-%ss prueba"_s);
	marcar(p, u"convertirAMp4"_s, true);
	numero(p, u"repeticionSegundos"_s, 30);
	numero(p, u"repeticionMB"_s, 256);
	marcar(p, u"repeticionABoveda"_s, true);
	marcar(p, u"grabacionSimple"_s, false);
	elegir(p, u"codificadorGrabacion"_s, u"obs_x264"_s);
	campo<QWidget>(p, u"opcionesCodificador"_s);
	auto *grabacion = p.ventana->findChild<QWidget *>(u"pagina_grabacion"_s);
	grabacion->findChild<QSpinBox *>(u"bitrate"_s)->setValue(8000);
	grabacion->findChild<QSpinBox *>(u"keyint_sec"_s)->setValue(1);
	elegir(p, u"audioKbpsGrabacion"_s, 256);
	p.ventana->abrirConfiguracion(u"video"_s);
	elegir(p, u"base"_s, u"1280x720"_s);
	elegir(p, u"salida"_s, u"854x480"_s);
	elegir(p, u"cuadros"_s, 25);
	elegir(p, u"escalado"_s, u"lanczos"_s);
	elegir(p, u"formatoColor"_s, u"I420"_s);
	elegir(p, u"espacioColor"_s, u"601"_s);
	elegir(p, u"rangoColor"_s, u"full"_s);
	p.ventana->abrirConfiguracion(u"audio"_s);
	elegir(p, u"frecuencia"_s, 44100);
	elegir(p, u"canales"_s, u"mono"_s);
	numero(p, u"umbralMesaDb"_s, -70);
	elegir(p, u"escucha"_s, u"default"_s);
	p.ventana->abrirConfiguracion(u"transiciones"_s);
	elegir(p, u"tipo0"_s, u"slide_transition"_s);
	numero(p, u"ms0"_s, 1800);
	elegir(p, u"tipo1"_s, u"cut_transition"_s);
	p.ventana->abrirConfiguracion(u"salidas"_s);
	escribirEn(p, u"logo0"_s, m.verde);

	// El buscador encuentra opciones de otras secciones.
	campo<QLineEdit>(p, u"buscar"_s)->setText(u"cuadros por"_s);
	esperar(30);
	COMPROBAR(campo<QPushButton>(p, u"seccion_video"_s)->isChecked());
	COMPROBAR(!campo<QPushButton>(p, u"seccion_audio"_s)->isVisibleTo(p.ventana.get()));
	foto(p.ventana.get(), "configuracion-buscar");
	campo<QLineEdit>(p, u"buscar"_s)->clear();
	for (const char *seccion : {"general", "emision", "codificacion", "grabacion", "video", "audio", "salidas",
								"transiciones", "himnos", "atajos"}) {
		p.ventana->abrirConfiguracion(QString::fromLatin1(seccion));
		foto(p.ventana.get(), (std::string("configuracion-") + seccion).c_str());
	}

	COMPROBAR(aplicar(p));
	const Configuracion puesta = p.ventana->configuracion();
	const Configuracion d;
	const QJsonObject antes = d.aJson(), ahora = puesta.aJson();
	// Todos los campos cambiaron (menos los que aquí no tienen otro valor posible).
	const QStringList iguales{u"calidad"_s, u"dividirMinutos"_s, u"ajustesCodificador"_s, u"escucha"_s,
							  u"salidaMesa"_s, u"atajos"_s, u"letras"_s,
							  // Sin control aquí, o cambiarían lo que se transmite más abajo.
							  u"camaraSalida"_s, u"retrasoS"_s, u"ipLocal"_s, u"repeticionSola"_s,
							  // Los suyos se prueban en pruebas_inicio.
							  u"ambiente"_s, u"midi"_s, u"actualizaciones"_s,
							  // Los de la cámara se ponen en su página, no aquí.
							  u"ptzIp"_s, u"ptzPuerto"_s, u"ptzTipo"_s, u"ptzVelocidad"_s, u"ptzWebcam"_s,
							  u"ptzEsperaS"_s, u"ptzPosiciones"_s, u"seguimiento"_s,
							  u"ptzAlternarGeneral"_s, u"ptzAlternarPtz"_s,
							  // El control de juego se prueba en pruebas_mando.
							  u"mando"_s};
	for (auto it = antes.begin(); it != antes.end(); ++it)
		if (!iguales.contains(it.key())) {
			if (ahora.value(it.key()) == it.value())
				std::printf("No cambió «%s»\n", qPrintable(it.key()));
			COMPROBAR(ahora.value(it.key()) != it.value());
		}
	COMPROBAR(p.ventana->close());
	p.reabrir();
	COMPROBAR(p.ventana->configuracion() == puesta && motor.configuracion() == puesta);
	COMPROBAR(p.ventana->sala().abrirAlIniciar() && p.ventana->clave() == laClave);

	obs_video_info v = {};
	obs_get_video_info(&v);
	COMPROBAR(v.base_width == 1280 && v.base_height == 720 && v.output_width == 852 && v.output_height == 480);
	COMPROBAR(v.fps_num == 25 && v.scale_type == OBS_SCALE_LANCZOS && v.output_format == VIDEO_FORMAT_I420);
	COMPROBAR(v.colorspace == VIDEO_CS_601 && v.range == VIDEO_RANGE_FULL);
	obs_audio_info a = {};
	obs_get_audio_info(&a);
	COMPROBAR(a.samples_per_sec == 44100 && a.speakers == SPEAKERS_MONO);

	// Transiciones: la de YouTube dura y desliza; la de la sala es al instante.
	const auto tipoDe = [&](const QUuid &id) {
		obs_canvas_t *c = motor.lienzo(id);
		obs_source_t *t = obs_canvas_get_channel(c, 0);
		const QString tipo = QString::fromUtf8(obs_source_get_unversioned_id(t));
		obs_source_release(t);
		obs_canvas_release(c);
		return tipo;
	};
	COMPROBAR(tipoDe(YT) == u"slide_transition"_s);
	p.dobleClic(u"ruido"_s);
	COMPROBAR(motor.ultimaTransicion(YT) == Transicion::Fundido && motor.ultimaTransicion(SALA) == Transicion::Corte);

	// Emisión y codificación: lo que se recibe.
	auto *receptor = new Receptor(p.configuracion + u"/recibido.flv"_s, puerto);
	p.r.titulos.clear();
	p.ventana->iniciarTransmision();
	COMPROBAR(p.r.titulos.isEmpty());
	COMPROBAR(llega([&] { return motor.estadoTransmision().conectada; }, 6000));
	const QJsonObject emision = ajustesDelCodificador("video de la transmisión");
	COMPROBAR(emision[u"id"_s].toString() == u"obs_x264"_s && emision[u"bitrate"_s].toInt() == 1500 &&
			  emision[u"keyint_sec"_s].toInt() == 1);
	COMPROBAR(ajustesDelCodificador("audio de la transmisión")[u"bitrate"_s].toInt() == 128);
	const QJsonObject graba = ajustesDelCodificador("video de la grabación");
	COMPROBAR(graba[u"id"_s].toString() == u"obs_x264"_s && graba[u"bitrate"_s].toInt() == 8000);
	COMPROBAR(ajustesDelCodificador("audio de la grabación")[u"bitrate"_s].toInt() == 256);
	esperar(3500);

	// Pausar la grabación no cuenta el tiempo.
	enGrabando(p, "pausarGrabacion");
	// Desde que está en pausa: abrir el menú lleva su tiempo.
	const qint64 t0 = motor.tiempoGrabacionMs();
	esperar(600);
	COMPROBAR(motor.grabacionPausada() && motor.tiempoGrabacionMs() - t0 < 100);
	enGrabando(p, "pausarGrabacion");
	COMPROBAR(!motor.grabacionPausada());
	// Sin preguntar, porque así se eligió.
	p.r.titulos.clear();
	p.ventana->findChild<QPushButton *>(u"transmitir"_s)->click();
	COMPROBAR(!motor.transmitiendo() && p.r.titulos.isEmpty());
	motor.detenerGrabacion();
	receptor->terminar();
	delete receptor;
	const QJsonObject video = pista(p.configuracion + u"/recibido.flv"_s, u"video"_s);
	const QJsonObject audio = pista(p.configuracion + u"/recibido.flv"_s, u"audio"_s);
	COMPROBAR(video[u"width"_s].toInt() == 640 && video[u"height"_s].toInt() == 360);
	COMPROBAR(video[u"r_frame_rate"_s].toString() == u"25/1"_s);
	COMPROBAR(audio[u"sample_rate"_s].toString() == u"44100"_s && audio[u"channels"_s].toInt() == 1);
	const Recibido r = medir(p.configuracion + u"/recibido.flv"_s);
	std::printf("recibido con otros ajustes: %d cuadros, %.0f kbps, clave cada %.2f s\n", r.cuadros, r.kbps,
				r.claveCada);
	COMPROBAR(std::abs(r.claveCada - 1.0) < 0.1 && r.kbps > 900 && r.kbps < 2200);
	const QStringList partes = QDir(carpeta).entryList({u"*.mp4"_s}, QDir::Files);
	COMPROBAR(partes.size() >= 2);
	COMPROBAR(!partes.isEmpty() && pista(carpeta + u'/' + partes.first(), u"video"_s)[u"width"_s].toInt() == 852);

	// Restablecer una sección no toca las demás. Rehacer el video se confirma si hay algo puesto.
	p.ventana->abrirConfiguracion(u"video"_s);
	pulsar(p, u"restablecer"_s);
	p.r.botones = {u"Cambiar"_s};
	COMPROBAR(aplicar(p));
	COMPROBAR(p.ventana->configuracion().cuadros == 30 && p.ventana->configuracion().baseAncho == 1920);
	COMPROBAR(p.ventana->configuracion().frecuencia == 44100);
	// Cancelar descarta.
	p.ventana->abrirConfiguracion(u"audio"_s);
	elegir(p, u"frecuencia"_s, 48000);
	pulsar(p, u"cancelar"_s);
	COMPROBAR(campo<QComboBox>(p, u"frecuencia"_s)->currentData().toInt() == 44100);

	// Perfiles.
	const Configuracion primero = p.ventana->configuracion();
	COMPROBAR(p.ventana->crearPerfil(u"Otro PC"_s, {}).isEmpty());
	COMPROBAR(p.ventana->configuracion() == Configuracion() && p.ventana->clave().isEmpty());
	COMPROBAR(!p.ventana->crearPerfil(u"otro pc"_s, {}).isEmpty());
	COMPROBAR(!p.ventana->crearPerfil(u"a/b"_s, {}).isEmpty());
	COMPROBAR(p.ventana->cambiarPerfil(u"Predeterminado"_s).isEmpty());
	COMPROBAR(p.ventana->configuracion() == primero && p.ventana->clave() == laClave);
	const QString exportado = p.configuracion + u"/exportado.json"_s;
	COMPROBAR(p.ventana->perfiles().exportar(exportado).isEmpty());
	COMPROBAR(p.ventana->importarPerfil(exportado).isEmpty());
	COMPROBAR(p.ventana->perfiles().activo() == u"exportado"_s && p.ventana->configuracion() == primero);
	COMPROBAR(p.ventana->clave().isEmpty());
	COMPROBAR(p.ventana->quitarPerfil().isEmpty() && p.ventana->perfiles().nombres().size() == 2);

	// Salidas: agregar, renombrar y quitar.
	p.ventana->cambiarPerfil(u"Otro PC"_s);
	p.ventana->abrirConfiguracion(u"salidas"_s);
	p.r.texto = u"Patio"_s;
	pulsar(p, u"agregarSalida"_s);
	COMPROBAR(p.proyecto().salidas().size() == 3);
	escribirEn(p, u"nombreSalida2"_s, u"Cuna"_s);
	emit campo<QLineEdit>(p, u"nombreSalida2"_s)->editingFinished();
	COMPROBAR(p.proyecto().salidas().value(2).nombre == u"Cuna"_s);
	const QUuid cuna = p.proyecto().salidas().value(2).id;
	p.ventana->sesion().lanzar(p.id(u"ruido"_s), {cuna});
	pulsar(p, u"quitarSalida2"_s);
	COMPROBAR(p.proyecto().salidas().size() == 3);
	pulsar(p, u"negroSalida2"_s);
	COMPROBAR(p.ventana->sesion().enNegro(cuna));
	pulsar(p, u"vaciarSalida2"_s);
	pulsar(p, u"quitarSalida2"_s);
	COMPROBAR(p.proyecto().salidas().size() == 2);
}

// Lo que se detiene solo, los avisos, el perfil dañado, la clave ilegible y la espera
// de la comprobación de internet.
void probarAvisos(Motor &motor, const Medios &m, const QString &base)
{
	Programa p(motor, base + u"/avisos"_s);
	const auto banda = [&](const QString &clave) -> QFrame * {
		for (QFrame *f : p.ventana->findChildren<QFrame *>(u"alerta"_s))
			if (f->property("clave").toString() == clave)
				return f;
		return nullptr;
	};
	const auto en = [&](const QString &clave, const QString &boton) {
		QFrame *f = banda(clave);
		return f ? f->findChild<QPushButton *>(boton) : nullptr;
	};
	p.soltar({QUrl::fromLocalFile(m.rojo)});
	p.dobleClic(u"rojo"_s);

	// Un servidor que acepta y no contesta: «Conectando», y al fallar se queda el aviso.
	QTcpServer mudo;
	COMPROBAR(mudo.listen(QHostAddress::LocalHost));
	const int puerto = mudo.serverPort();
	Configuracion c = p.ventana->configuracion();
	c.servicio = u"personalizado"_s;
	c.servidor = u"rtmp://127.0.0.1:%1/vivo"_s.arg(puerto);
	COMPROBAR(p.ventana->aplicarConfiguracion(c, laClave).isEmpty());
	p.ventana->iniciarTransmision();
	auto *boton = p.ventana->findChild<QPushButton *>(u"transmitir"_s);
	COMPROBAR(boton->text() == u"Conectando"_s);
	esperar(300);
	for (QTcpSocket *s : mudo.findChildren<QTcpSocket *>())
		s->abort();
	while (mudo.hasPendingConnections())
		mudo.nextPendingConnection()->abort();
	mudo.close();
	COMPROBAR(llega([&] { return !motor.transmitiendo(); }, 15000));
	esperar(100);
	QFrame *fija = banda(u"transmision"_s);
	COMPROBAR(fija && fija->isVisible() && en(u"transmision"_s, u"volverATransmitir"_s));
	COMPROBAR(!en(u"transmision"_s, u"ocultarAviso"_s));
	COMPROBAR(p.ventana->alerta().startsWith(u"La transmisión se detuvo a las "_s));

	// Lo mismo con la grabación, y los dos a la vez.
	p.ventana->findChild<QPushButton *>(u"transmitir"_s);
	QString motivo = motor.grabar(p.configuracion + u"/grabaciones"_s);
	COMPROBAR(motivo.isEmpty());
	esperar(500);
	obs_output_t *grabacion = obs_get_output_by_name("grabación");
	COMPROBAR(grabacion != nullptr);
	if (grabacion) {
		obs_output_force_stop(grabacion);
		obs_output_release(grabacion);
	}
	COMPROBAR(llega([&] { return banda(u"grabacion"_s) != nullptr; }, 5000));
	COMPROBAR(banda(u"transmision"_s) && p.ventana->alertas().size() == 2);
	// Se ve uno, y con su botón se pasa al otro.
	const auto aLaVista = [&] {
		QStringList claves;
		for (QFrame *f : p.ventana->findChildren<QFrame *>(u"alerta"_s))
			if (f->isVisible())
				claves << f->property("clave").toString();
		return claves;
	};
	const QStringList primero = aLaVista();
	COMPROBAR(primero.size() == 1);
	if (auto *otro = en(primero.value(0), u"otroAviso"_s))
		otro->click();
	COMPROBAR(llega([&] { return aLaVista().size() == 1 && aLaVista() != primero; }));
	foto(p.ventana.get(), "avisos-detenidas");

	en(u"grabacion"_s, u"volverAGrabar"_s)->click();
	esperar(300);
	COMPROBAR(motor.grabando() && !banda(u"grabacion"_s));
	auto *receptor = new Receptor(p.configuracion + u"/recibido.flv"_s, puerto);
	en(u"transmision"_s, u"volverATransmitir"_s)->click();
	COMPROBAR(llega([&] { return motor.estadoTransmision().conectada; }, 8000));
	COMPROBAR(!banda(u"transmision"_s));
	p.ventana->detenerTransmision();
	motor.detenerGrabacion();
	receptor->terminar();
	delete receptor;

	// Disco, conexión y equipo, con el estado inyectado.
	EstadoTransmision e;
	qint64 libres = 500000000000LL;
	p.ventana->estadoTransmision = [&] { return e; };
	p.ventana->dialogos.discoLibre = [&](const QString &) { return libres; };
	e.activa = e.conectada = true;
	const auto medir = [&](int cuadros, int red, int codificacion, int dibujo, float congestion) {
		e.cuadros += cuadros;
		e.perdidosRed += red;
		e.perdidosCodificacion += codificacion;
		e.perdidosDibujo += dibujo;
		e.congestion = congestion;
		p.ventana->vigilar();
	};
	// Se olvidan las medidas anteriores entre un caso y otro.
	const auto deCero = [&] {
		e.activa = false;
		p.ventana->vigilar();
		e = {};
		e.activa = e.conectada = true;
		medir(300, 0, 0, 0, 0);
	};
	deCero();
	medir(300, 0, 0, 0, 0);
	COMPROBAR(p.ventana->alertas().isEmpty());
	libres = 5000000000LL;
	p.ventana->vigilar();
	COMPROBAR(p.ventana->alertas() == QStringList{u"Queda poco disco"_s});
	libres = 500000000000LL;
	p.ventana->vigilar();
	COMPROBAR(p.ventana->alertas().isEmpty());
	deCero();
	medir(300, 30, 0, 0, 0);
	COMPROBAR(p.ventana->alertas() == QStringList{u"Conexión inestable"_s});
	deCero();
	medir(300, 0, 0, 0, 0.9f);
	COMPROBAR(p.ventana->alertas() == QStringList{u"Conexión inestable"_s});
	deCero();
	medir(300, 0, 30, 0, 0);
	COMPROBAR(p.ventana->alertas() == QStringList{u"El equipo está sobrecargado"_s});
	deCero();
	medir(300, 0, 0, 30, 0);
	COMPROBAR(p.ventana->alertas() == QStringList{u"El equipo está sobrecargado"_s});
	// Todos a la vez: ninguno tapa a otro.
	e.reconectando = false;
	libres = 5000000000LL;
	deCero();
	medir(300, 30, 30, 0, 0);
	COMPROBAR(p.ventana->alertas().size() == 3);
	foto(p.ventana.get(), "avisos-varios");
	esperar(10);
	en(u"disco"_s, u"ocultarAviso"_s)->click();
	esperar(50);
	p.ventana->vigilar();
	COMPROBAR(p.ventana->alertas().size() == 2 && !p.ventana->alertas().contains(u"Queda poco disco"_s));
	e.activa = false;
	p.ventana->vigilar();
	p.ventana->estadoTransmision = [&] { return motor.estadoTransmision(); };

	// Mientras se comprueba internet no se puede empezar, y la ventana sigue viva.
	std::function<void(bool)> responder;
	p.ventana->dialogos.discoLibre = [](const QString &) { return qint64(500000000000LL); };
	p.ventana->dialogos.probarConexion = [&](const QString &, int, std::function<void(bool)> listo) {
		responder = listo;
	};
	bool antes = true, despues = false;
	p.alDialogo([&](QDialog *d) {
		auto *empezar = d->findChild<QPushButton *>(u"empezar"_s);
		antes = empezar->isEnabled();
		esperar(100);
		if (responder)
			responder(true);
		despues = empezar->isEnabled();
	});
	p.ventana->findChild<QPushButton *>(u"transmitir"_s)->click();
	COMPROBAR(!antes && despues);
	// La comprobación de verdad responde después, no antes de volver.
	const Dialogos deVerdad;
	QTcpServer abierto;
	COMPROBAR(abierto.listen(QHostAddress::LocalHost));
	int respuestas = 0;
	bool bien = false;
	deVerdad.probarConexion(u"127.0.0.1"_s, abierto.serverPort(), [&](bool b) {
		bien = b;
		++respuestas;
	});
	COMPROBAR(respuestas == 0);
	COMPROBAR(llega([&] { return respuestas == 1; }, 6000) && bien);

	// Perfil dañado: se aparta, se usa la última versión buena y se avisa.
	const QString perfil = p.ventana->perfiles().base(u"Predeterminado"_s) + u".json"_s;
	const Configuracion buena = p.ventana->configuracion();
	const auto danar = [&] {
		p.ventana.reset();
		QFile f(perfil);
		COMPROBAR(f.open(QIODevice::WriteOnly));
		f.write("{ \"cuadros\": 6");
		f.close();
		p.abrir();
	};
	const auto apartados = [&] {
		return QDir(QFileInfo(perfil).path()).entryList({u"*.danado-*"_s}, QDir::Files);
	};
	danar();
	COMPROBAR(p.ventana->configuracion() == buena && banda(u"perfil"_s));
	COMPROBAR(apartados().size() == 1 &&
			  leer(QFileInfo(perfil).path() + u'/' + apartados().value(0)) == "{ \"cuadros\": 6");
	QFile::remove(perfil + u".bueno"_s);
	danar();
	COMPROBAR(p.ventana->configuracion() == Configuracion() && banda(u"perfil"_s) && apartados().size() == 2);
	COMPROBAR(p.ventana->aplicarConfiguracion(buena, std::nullopt).isEmpty() && apartados().size() == 2);

	// Clave que no se puede descifrar.
	const QString clave = p.ventana->perfiles().base(u"Predeterminado"_s) + u".clave"_s;
	p.ventana.reset();
	{
		QFile f(clave);
		COMPROBAR(f.open(QIODevice::WriteOnly));
		f.write("cifrado por otro usuario");
	}
	p.abrir();
	const QString frase = u"La clave guardada no se puede leer en este PC; escríbela de nuevo."_s;
	COMPROBAR(p.ventana->claveIlegible() == frase && banda(u"clave"_s));
	p.ventana->dialogos.probarConexion = [](const QString &, int, std::function<void(bool)> listo) { listo(true); };
	bool dicho = false;
	p.alDialogo([&](QDialog *d) {
		for (QLabel *l : d->findChildren<QLabel *>())
			dicho |= l->text() == frase;
	});
	p.ventana->findChild<QPushButton *>(u"transmitir"_s)->click();
	COMPROBAR(dicho);
	p.ventana->abrirConfiguracion(u"emision"_s);
	COMPROBAR(campo<QLabel>(p, u"claveIlegible"_s)->text() == frase);
	foto(p.ventana.get(), "configuracion-emision");
	escribirEn(p, u"clave"_s, laClave);
	COMPROBAR(aplicar(p) && p.ventana->claveIlegible().isEmpty() && !banda(u"clave"_s));
}

void probarFiltrosYSalidas(Motor &motor, const Medios &m, const QString &base)
{
	Programa p(motor, base + u"/filtros"_s);
	p.soltar({QUrl::fromLocalFile(m.rojo), QUrl::fromLocalFile(m.verde)});
	p.dobleClic(u"rojo"_s);
	const QColor rojo(200, 0, 0), verde(0, 200, 0);
	COMPROBAR(llega([&] { return cerca(pixel(p), rojo); }));

	// Agregar un filtro y cambiarlo se ve al momento; cancelar lo deja como estaba.
	const auto corregir = [&](bool aceptar) {
		p.alDialogo([&, aceptar](QDialog *d) {
			auto *menu = d->findChild<QMenu *>(u"tiposDeFiltro"_s);
			bool hallado = false;
			for (QAction *a : menu->actions())
				if (a->data().toString().startsWith(u"color_filter"_s)) {
					hallado = true;
					a->trigger();
					break;
				}
			COMPROBAR(hallado);
			esperar(30);
			auto *brillo = d->findChild<QDoubleSpinBox *>(u"brightness"_s);
			COMPROBAR(brillo != nullptr);
			if (brillo)
				brillo->setValue(1.0);
			COMPROBAR(llega([&] { return cerca(pixel(p), Qt::white); }));
			foto(d, "filtros");
			if (aceptar)
				d->accept();
			else
				d->reject();
		});
		p.menu(u"rojo"_s, u"Filtros…"_s);
	};
	corregir(false);
	COMPROBAR(p.entrada(u"rojo"_s)->contenido.filtros.isEmpty());
	COMPROBAR(llega([&] { return cerca(pixel(p), rojo); }));
	corregir(true);
	COMPROBAR(p.entrada(u"rojo"_s)->contenido.filtros.size() == 1);
	COMPROBAR(llega([&] { return cerca(pixel(p), Qt::white); }));

	// Copiar y pegar, y deshacer.
	p.menu(u"rojo"_s, u"Copiar filtros"_s);
	p.menu(u"verde"_s, u"Pegar filtros"_s);
	COMPROBAR(p.entrada(u"verde"_s)->contenido.filtros.size() == 1);
	p.deshacer();
	COMPROBAR(p.entrada(u"verde"_s)->contenido.filtros.isEmpty());
	// Desactivarlo lo quita de la imagen.
	p.alDialogo([&](QDialog *d) {
		d->findChild<QListWidget *>(u"lista"_s)->item(0)->setCheckState(Qt::Unchecked);
		d->accept();
	});
	p.menu(u"rojo"_s, u"Filtros…"_s);
	COMPROBAR(llega([&] { return cerca(pixel(p), rojo); }));
	p.deshacer();
	COMPROBAR(llega([&] { return cerca(pixel(p), Qt::white); }));
	p.deshacer();
	COMPROBAR(llega([&] { return cerca(pixel(p), rojo); }));

	// Opciones avanzadas de una imagen.
	bool habia = false;
	p.ajustes(u"rojo"_s, [&](QDialog *d) {
		foto(d, "ajustes-entrada");
		p.alDialogo([&](QDialog *dentro) {
			habia = dentro->findChild<QCheckBox *>(u"unload"_s) != nullptr;
			if (habia)
				dentro->findChild<QCheckBox *>(u"unload"_s)->toggle();
			dentro->accept();
		});
		d->findChild<QPushButton *>(u"avanzadas"_s)->click();
		d->accept();
	});
	COMPROBAR(habia && p.entrada(u"rojo"_s)->contenido.ajustes.contains(u"unload"_s));

	// Logo, imagen de prueba y captura, sin tocar lo que hay puesto.
	Configuracion c = p.ventana->configuracion();
	c.logos[YT.toString(QUuid::WithoutBraces)] = m.verde;
	COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
	p.boton(p.ventana.get(), u"Tapar esta salida con el logo"_s)->click();
	COMPROBAR(llega([&] { return cerca(pixel(p), verde); }));
	COMPROBAR(cerca(pixel(p, SALA), rojo) && p.alAire() == p.id(u"rojo"_s));
	p.boton(p.ventana.get(), u"Tapar esta salida con el logo"_s)->click();
	COMPROBAR(llega([&] { return cerca(pixel(p), rojo); }));
	motor.ponerTapa(SALA, Tapa::Prueba);
	// Una de las barras de la carta.
	COMPROBAR(llega([&] {
		const QImage i = motor.capturar(SALA);
		return cerca(i.pixelColor(i.width() * 3 / 14, i.height() * 2 / 5), Qt::yellow);
	}));
	motor.ponerTapa(SALA, Tapa::Ninguna);
	p.boton(p.ventana.get(), u"Guardar lo que se ve como imagen PNG"_s)->click();
	const QDir grabaciones(p.configuracion + u"/grabaciones"_s);
	const QStringList capturas = grabaciones.entryList({u"captura YouTube*.png"_s});
	COMPROBAR(capturas.size() == 1);
	const QImage captura(grabaciones.filePath(capturas.value(0)));
	COMPROBAR(captura.size() == QSize(1920, 1080) && cerca(captura.pixelColor(960, 540), rojo));
}

// La clave solo está cifrada: en ningún archivo, ni en claro ni en UTF-16.
void buscarClave(const QString &base)
{
	const QByteArray plana = laClave.toUtf8();
	const QByteArray ancha(reinterpret_cast<const char *>(laClave.utf16()), laClave.size() * 2);
	int mirados = 0, cifradas = 0, registros = 0;
	// Cuántos archivos hay varía entre pasadas: se comprueba una vez al final.
	bool limpios = true, descifran = true, enmascaran = true;
	QDirIterator it(base, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString ruta = it.next();
		const QByteArray datos = leer(ruta);
		++mirados;
		if (datos.contains(plana) || datos.contains(ancha)) {
			std::printf("La clave aparece en %s\n", qPrintable(ruta));
			limpios = false;
		}
		if (ruta.endsWith(u".clave"_s)) {
			++cifradas;
			descifran = descifran && leerClave(ruta) == laClave;
		}
		if (ruta.endsWith(u"registro.log"_s)) {
			++registros;
			enmascaran = enmascaran && datos.contains("prueba: ****");
		}
	}
	std::printf("clave buscada en %d archivos\n", mirados);
	COMPROBAR(limpios);
	COMPROBAR(descifran);
	COMPROBAR(enmascaran);
	COMPROBAR(cifradas >= 2 && registros == 1 && mirados > 10);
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
	m.verde = pintar(m.carpeta + u"/verde.png"_s, QColor(0, 200, 0));
	// Con grano, para que el codificador tenga que gastar los bits pedidos.
	m.ruido = m.carpeta + u"/ruido.mp4"_s;
	COMPROBAR(hecho(QString::fromUtf8(FFMPEG),
					{u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s, u"testsrc2=s=640x360:r=30:d=6"_s, u"-f"_s,
					 u"lavfi"_s, u"-i"_s, u"sine=f=300:d=6"_s, u"-vf"_s, u"noise=alls=40:allf=t"_s, u"-pix_fmt"_s,
					 u"yuv420p"_s, u"-shortest"_s, m.ruido}));

	QString motivo;
	const std::unique_ptr<Motor> motor = Motor::iniciar({base + u"/motor"_s, false}, &motivo);
	if (!motor) {
		std::printf("No arranca el motor: %s\n", qPrintable(motivo));
		return 1;
	}
	probarTransmision(*motor, m, base);
	probarConfiguracion(*motor, m, base);
	probarFiltrosYSalidas(*motor, m, base);
	probarAvisos(*motor, m, base);
	buscarClave(base);

	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
