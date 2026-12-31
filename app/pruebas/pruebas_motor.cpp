// Pruebas del motor con libobs de verdad: leen los píxeles de cada lienzo y el audio
// mezclado. No abren ventanas ni dispositivos de sonido.

#include "comun.h"
#include "oido.h"
#include "motor.h"
#include "sala_logica.h"

#include <graphics/graphics.h>
#include <util/bmem.h>

#include "proceso.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QMutex>
#include <QPainter>
#include <QProcess>
#include <QThread>

#include <cmath>
#include <deque>

namespace {

void esperar(int ms)
{
	QElapsedTimer t;
	t.start();
	while (t.elapsed() < ms) {
		QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
		QThread::msleep(5);
	}
}

// Espera a que se cumpla, como mucho «ms».
template<class F> bool llega(F condicion, int ms = 2000)
{
	QElapsedTimer t;
	t.start();
	while (!condicion()) {
		if (t.elapsed() > ms)
			return false;
		esperar(30);
	}
	return true;
}

constexpr int W = 480;
constexpr int H = 270;

// Lo que hay ahora mismo en la textura compuesta de un lienzo.
QImage cuadro(const Motor &motor, const QUuid &salida)
{
	obs_canvas_t *canvas = motor.lienzo(salida);
	QImage imagen;
	obs_enter_graphics();
	gs_texrender_t *dibujo = gs_texrender_create(GS_BGRA, GS_ZS_NONE);
	gs_stagesurf_t *copia = gs_stagesurface_create(W, H, GS_BGRA);
	if (gs_texrender_begin(dibujo, W, H)) {
		vec4 negro = {0, 0, 0, 1};
		gs_clear(GS_CLEAR_COLOR, &negro, 0, 0);
		gs_ortho(0.0f, 1920.0f, 0.0f, 1080.0f, -100.0f, 100.0f);
		obs_render_canvas_texture(canvas);
		gs_texrender_end(dibujo);
		gs_stage_texture(copia, gs_texrender_get_texture(dibujo));
		uint8_t *datos = nullptr;
		uint32_t fila = 0;
		if (gs_stagesurface_map(copia, &datos, &fila)) {
			imagen = QImage(datos, W, H, fila, QImage::Format_RGB32).copy();
			gs_stagesurface_unmap(copia);
		}
	}
	gs_stagesurface_destroy(copia);
	gs_texrender_destroy(dibujo);
	obs_leave_graphics();
	obs_canvas_release(canvas);
	return imagen;
}

bool parecido(const QImage &imagen, int x, int y, const QColor &color, int margen = 45)
{
	if (imagen.isNull())
		return false;
	const QColor c = imagen.pixelColor(x, y);
	return std::abs(c.red() - color.red()) <= margen && std::abs(c.green() - color.green()) <= margen &&
		   std::abs(c.blue() - color.blue()) <= margen;
}

QImage miniatura(Motor &motor, const QUuid &id)
{
	motor.miniaturas({id}, {W, H});
	return motor.ultimaMiniatura(id);
}

bool centro(const Motor &motor, const QUuid &salida, const QColor &color)
{
	return parecido(cuadro(motor, salida), W / 2, H / 2, color);
}

const QColor rojo(255, 0, 0), verde(0, 255, 0), azul(0, 0, 255), amarillo(255, 255, 0), magenta(255, 0, 255),
	cian(0, 255, 255), blanco(255, 255, 255), negro(0, 0, 0), naranja(255, 128, 0), morado(128, 0, 255);

bool ejecutar(const QString &programa, const QStringList &argumentos, QByteArray *salida = nullptr)
{
	QProcess p;
	sinVentana(p);
	p.start(programa, argumentos);
	if (!p.waitForFinished(60000) || p.exitCode() != 0) {
		std::printf("%s\n", p.readAllStandardError().constData());
		return false;
	}
	if (salida)
		*salida = p.readAllStandardOutput() + p.readAllStandardError();
	return true;
}

// Un segundo por color, cada uno con su tono.
bool crearVideo(const QString &ruta, const QList<std::pair<QString, int>> &tramos)
{
	QStringList args{u"-v"_s, u"error"_s, u"-y"_s};
	QString filtro;
	for (qsizetype i = 0; i < tramos.size(); ++i) {
		args << u"-f"_s << u"lavfi"_s << u"-i"_s
			 << u"color=c=%1:s=640x360:r=30:d=1"_s.arg(tramos[i].first) << u"-f"_s << u"lavfi"_s << u"-i"_s
			 << u"sine=f=%1:sample_rate=48000:d=1"_s.arg(tramos[i].second);
		filtro += u"[%1:v][%2:a]"_s.arg(2 * i).arg(2 * i + 1);
	}
	filtro += u"concat=n=%1:v=1:a=1[v][a]"_s.arg(tramos.size());
	args << u"-filter_complex"_s << filtro << u"-map"_s << u"[v]"_s << u"-map"_s << u"[a]"_s << u"-c:v"_s
		 << u"libx264"_s << u"-preset"_s << u"ultrafast"_s << u"-g"_s << u"30"_s << u"-pix_fmt"_s << u"yuv420p"_s
		 << u"-colorspace"_s << u"bt709"_s << u"-color_primaries"_s << u"bt709"_s << u"-color_trc"_s << u"bt709"_s
		 << u"-c:a"_s << u"aac"_s << ruta;
	return ejecutar(QStringLiteral(FFMPEG), args);
}

void probarSala()
{
	const QList<PantallaDisponible> dos{{u"A"_s, true}, {u"B"_s, false}};
	COMPROBAR(pantallaDeSala({u"B"_s, false}, dos) == 1);
	COMPROBAR(pantallaDeSala({}, dos) == -1);
	// Se desconecta: no salta a la del operador. Al volver, se recupera.
	COMPROBAR(pantallaDeSala({u"B"_s, false}, {{u"A"_s, true}}) == -1);
	COMPROBAR(pantallaDeSala({u"B"_s, false}, dos) == 1);
	// Si pasa a ser la principal sin haberlo pedido, tampoco.
	COMPROBAR(pantallaDeSala({u"B"_s, false}, {{u"B"_s, true}}) == -1);
	COMPROBAR(pantallaDeSala({u"A"_s, false}, dos) == -1);
	COMPROBAR(pantallaDeSala({u"A"_s, true}, dos) == 0);
}

#define PASO(nombre) std::printf("[%5.1f s] %s\n", total.elapsed() / 1000.0, nombre), std::fflush(stdout)

void probarMotor(const QString &carpeta)
{
	QElapsedTimer total;
	total.start();

	const QString video = carpeta + u"/video.mp4"_s;
	const QString sonido = carpeta + u"/audio.wav"_s;
	const QString vertical = carpeta + u"/vertical.png"_s;
	const QString horizontal = carpeta + u"/horizontal.png"_s;
	COMPROBAR(crearVideo(video, {{u"red"_s, 300},
								 {u"0x00ff00"_s, 500},
								 {u"blue"_s, 700},
								 {u"yellow"_s, 900},
								 {u"magenta"_s, 1100},
								 {u"cyan"_s, 1300}}));
	COMPROBAR(ejecutar(QStringLiteral(FFMPEG), {u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s,
												u"sine=f=2000:sample_rate=48000:d=20"_s, sonido}));
	QImage alta(300, 600, QImage::Format_RGB32);
	alta.fill(blanco);
	COMPROBAR(alta.save(vertical));
	QImage ancha(600, 200, QImage::Format_RGB32);
	ancha.fill(naranja);
	QPainter(&ancha).fillRect(300, 0, 300, 200, morado);
	COMPROBAR(ancha.save(horizontal));

	Proyecto p;
	const QUuid vert = p.agregar(nuevaEntrada(TipoContenido::Imagen, u"Vertical"_s, vertical));
	const QUuid hori = p.agregar(nuevaEntrada(TipoContenido::Imagen, u"Horizontal"_s, horizontal));
	const QUuid fondoRojo = p.agregar(nuevaEntrada(TipoContenido::Color, u"Rojo"_s, u"#ff0000"_s));
	const QUuid fondoVerde = p.agregar(nuevaEntrada(TipoContenido::Color, u"Verde"_s, u"#00ff00"_s));
	const QUuid vid = p.agregar(nuevaEntrada(TipoContenido::Video, u"Video"_s, video));
	const QUuid aud = p.agregar(nuevaEntrada(TipoContenido::Audio, u"Audio"_s, sonido));
	Entrada comp = nuevaEntrada(TipoContenido::Composicion, u"Composición"_s);
	Pieza oculta{{}, u"Oculta"_s, {TipoContenido::Color, u"#ffff00"_s}};
	oculta.visible = false;
	Pieza recortada{{}, u"Recortada"_s, {TipoContenido::Imagen, horizontal}, {0, 0, 960, 540}};
	recortada.recorte = QMargins(300, 0, 0, 0);
	const Pieza debajo{{}, u"Debajo"_s, {TipoContenido::Color, u"#00ff00"_s}};
	comp.piezas = {oculta, recortada, debajo};
	const QUuid compuesta = p.agregar(comp);

	Sesion sesion(p);
	QString motivo;
	auto motor = Motor::iniciar({carpeta + u"/config"_s, false}, &motivo);
	COMPROBAR(motor != nullptr);
	if (!motor) {
		std::printf("%s\n", qPrintable(motivo));
		return;
	}
	motor->usar(&sesion);
	motor->ponerTransicion(YT, Transicion::Corte);
	motor->ponerTransicion(SALA, Transicion::Corte);
	Oido oido;
	const audio_convert_info formato = {48000, AUDIO_FORMAT_FLOAT_PLANAR, SPEAKERS_STEREO, false};
	obs_add_raw_audio_callback(0, &formato, Oido::recibir, &oido);

	PASO("imágenes completas y salidas distintas");
	sesion.lanzar(vert, AMBAS);
	// 300x600 en 1920x1080: 540 de ancho, centrada. En la muestra, de x=172 a x=307.
	COMPROBAR(llega([&] { return centro(*motor, YT, blanco); }));
	QImage yt = cuadro(*motor, YT);
	COMPROBAR(parecido(yt, 165, H / 2, negro));
	COMPROBAR(parecido(yt, 180, H / 2, blanco));
	COMPROBAR(parecido(yt, 300, H / 2, blanco));
	COMPROBAR(parecido(yt, 315, H / 2, negro));
	COMPROBAR(parecido(yt, W / 2, 3, blanco) && parecido(yt, W / 2, H - 4, blanco));
	// Cada salida empieza su cambio por su cuenta: puede ir un cuadro detrás.
	COMPROBAR(llega([&] { return centro(*motor, SALA, blanco); }));

	sesion.lanzar(hori, {SALA});
	// 600x200 en 1920x1080: 640 de alto, centrada. En la muestra, de y=55 a y=215.
	COMPROBAR(llega([&] { return parecido(cuadro(*motor, SALA), 100, H / 2, naranja); }));
	QImage sala = cuadro(*motor, SALA);
	COMPROBAR(parecido(sala, 100, 45, negro) && parecido(sala, 100, 65, naranja));
	COMPROBAR(parecido(sala, 100, 225, negro) && parecido(sala, 100, 205, naranja));
	COMPROBAR(parecido(sala, 5, H / 2, naranja) && parecido(sala, W - 6, H / 2, morado));
	COMPROBAR(centro(*motor, YT, blanco));

	sesion.lanzar(fondoRojo, {YT});
	COMPROBAR(llega([&] { return centro(*motor, YT, rojo); }));
	COMPROBAR(parecido(cuadro(*motor, SALA), 100, H / 2, naranja));
	sesion.lanzar(fondoVerde, {SALA});
	COMPROBAR(llega([&] { return centro(*motor, SALA, verde); }));
	COMPROBAR(centro(*motor, YT, rojo));

	PASO("fundido");
	motor->ponerTransicion(YT, Transicion::Fundido);
	sesion.lanzar(fondoVerde, {YT});
	esperar(250);
	const QColor mitad = cuadro(*motor, YT).pixelColor(W / 2, H / 2);
	COMPROBAR(mitad.red() > 40 && mitad.green() > 40);
	COMPROBAR(llega([&] { return centro(*motor, YT, verde); }));
	motor->ponerTransicion(YT, Transicion::Corte);

	PASO("negro por salida");
	sesion.ponerNegro(YT, true);
	COMPROBAR(llega([&] { return centro(*motor, YT, negro); }));
	COMPROBAR(centro(*motor, SALA, verde));
	sesion.ponerNegro(YT, false);
	COMPROBAR(llega([&] { return centro(*motor, YT, verde); }));

	PASO("el video en previo queda quieto y sin sonar");
	sesion.ponerEnPrevio(vid);
	COMPROBAR(llega([&] { return motor->medio(vid).duracionMs > 5500; }));
	esperar(700);
	COMPROBAR(!motor->medio(vid).reproduciendo);
	COMPROBAR(motor->medio(vid).posicionMs < 100);
	COMPROBAR(llega([&] { return parecido(miniatura(*motor, vid), W / 2, H / 2, rojo); }));
	COMPROBAR(oido.tono(300) < 0.01);
	COMPROBAR(!motor->escuchando(vid));

	PASO("el video empieza al lanzarlo");
	sesion.lanzar(vid, {YT});
	COMPROBAR(centro(*motor, SALA, verde));
	COMPROBAR(llega([&] { return centro(*motor, YT, rojo); }, 500));
	COMPROBAR(llega([&] { return oido.tono(300) > 0.03; }, 1000));
	COMPROBAR(motor->escuchando(vid));
	COMPROBAR(llega([&] { return centro(*motor, YT, verde); }, 2000));
	COMPROBAR(llega([&] { return oido.tono(500) > 0.03; }, 600));

	PASO("pasarlo a la otra salida no lo reinicia");
	const qint64 antes = motor->medio(vid).posicionMs;
	sesion.lanzar(vid, {SALA});
	esperar(200);
	COMPROBAR(antes > 900);
	COMPROBAR(motor->medio(vid).posicionMs >= antes);
	const QImage a = cuadro(*motor, YT), b = cuadro(*motor, SALA);
	COMPROBAR(parecido(b, W / 2, H / 2, a.pixelColor(W / 2, H / 2), 20));
	// Una sola copia en la mezcla aunque esté en las dos.
	const double volumenTono = std::max({oido.tono(500), oido.tono(700)});
	COMPROBAR(volumenTono < 0.2);

	PASO("al quitarlo vuelve al inicio");
	sesion.lanzar(fondoRojo, AMBAS);
	esperar(1100);
	COMPROBAR(!motor->medio(vid).reproduciendo);
	COMPROBAR(motor->medio(vid).posicionMs < 100);
	COMPROBAR(llega([&] { return parecido(miniatura(*motor, vid), W / 2, H / 2, rojo); }));
	COMPROBAR(oido.tono(500) < 0.01 && oido.tono(700) < 0.01);

	PASO("al terminar: último cuadro");
	sesion.lanzar(vid, {YT});
	esperar(300);
	motor->irA(vid, 5200);
	COMPROBAR(llega([&] { return !motor->medio(vid).reproduciendo; }, 3000));
	esperar(400);
	COMPROBAR(sesion.alAire(YT) == vid);
	COMPROBAR(centro(*motor, YT, cian));
	COMPROBAR(motor->medio(vid).posicionMs == motor->medio(vid).duracionMs);
	motor->reproducir(vid, true);
	COMPROBAR(llega([&] { return centro(*motor, YT, rojo); }));

	const auto cambiar = [&](auto modificar) {
		Entrada e = *p.buscar(vid);
		modificar(e);
		COMPROBAR(p.actualizar(e));
		motor->sincronizar();
	};

	PASO("al terminar: negro y volver a lo anterior");
	sesion.lanzar(fondoRojo, AMBAS);
	cambiar([](Entrada &e) { e.reproduccion.alTerminar = AlTerminar::Negro; });
	esperar(900);
	sesion.lanzar(vid, {YT});
	esperar(400);
	motor->irA(vid, 5200);
	COMPROBAR(llega([&] { return sesion.enNegro(YT); }, 3000));
	COMPROBAR(llega([&] { return centro(*motor, YT, negro); }));
	sesion.ponerNegro(YT, false);
	sesion.lanzar(fondoVerde, {YT});
	cambiar([](Entrada &e) { e.reproduccion.alTerminar = AlTerminar::VolverAnterior; });
	esperar(900);
	sesion.lanzar(vid, {YT});
	esperar(400);
	motor->irA(vid, 5200);
	COMPROBAR(llega([&] { return sesion.alAire(YT) == fondoVerde; }, 3000));
	COMPROBAR(llega([&] { return centro(*motor, YT, verde); }));

	PASO("repetir");
	cambiar([](Entrada &e) { e.contenido.repetir = true; });
	esperar(900);
	sesion.lanzar(vid, {YT});
	esperar(400);
	motor->irA(vid, 5200);
	COMPROBAR(llega([&] { return centro(*motor, YT, cian); }));
	COMPROBAR(llega([&] { return centro(*motor, YT, rojo); }, 2000));
	COMPROBAR(motor->medio(vid).reproduciendo && sesion.alAire(YT) == vid);

	PASO("trozo elegido en bucle");
	sesion.lanzar(fondoRojo, AMBAS);
	cambiar([](Entrada &e) {
		e.contenido.inicioMs = 2000;
		e.contenido.finMs = 3000;
	});
	esperar(900);
	sesion.lanzar(vid, {YT});
	COMPROBAR(llega([&] { return centro(*motor, YT, azul); }));
	bool siempreDentro = true;
	for (int i = 0; i < 8; ++i) {
		esperar(250);
		const QImage c = cuadro(*motor, YT);
		siempreDentro &= parecido(c, W / 2, H / 2, azul) && motor->medio(vid).posicionMs <= 1000;
	}
	COMPROBAR(siempreDentro);
	COMPROBAR(motor->medio(vid).duracionMs == 1000);
	sesion.lanzar(fondoRojo, AMBAS);

	PASO("composición: orden, recorte y piezas ocultas");
	sesion.lanzar(fondoRojo, AMBAS);
	sesion.lanzar(compuesta, {YT});
	COMPROBAR(llega([&] { return parecido(cuadro(*motor, YT), 120, 67, morado); }));
	const QImage c = cuadro(*motor, YT);
	// Recortada la mitad naranja, quedan 300x200 que en 960x540 ocupan de x=75 a x=885.
	COMPROBAR(parecido(c, 25, 67, morado) && parecido(c, 215, 67, morado));
	COMPROBAR(parecido(c, 10, 67, verde) && parecido(c, 232, 67, verde));
	COMPROBAR(parecido(c, 360, 200, verde));
	COMPROBAR(centro(*motor, SALA, rojo));

	PASO("composición con video: manda su video y respeta el sonido");
	cambiar([](Entrada &e) {
		e.contenido = {TipoContenido::Video, e.contenido.dato};
		e.reproduccion = {};
	});
	Entrada conVideo = nuevaEntrada(TipoContenido::Composicion, u"Con video"_s);
	conVideo.contenido.audio = false;
	conVideo.reproduccion.alTerminar = AlTerminar::Negro;
	conVideo.piezas = {{{}, u"Video"_s, {TipoContenido::Video, video}}};
	const QUuid cv = p.agregar(conVideo);
	motor->sincronizar();
	COMPROBAR(llega([&] { return motor->medio(cv).duracionMs > 5500; }));
	esperar(500);
	sesion.lanzar(cv, {YT});
	COMPROBAR(llega([&] { return centro(*motor, YT, verde); }, 3000));
	COMPROBAR(oido.tono(500) < 0.005);
	COMPROBAR(!motor->escuchando(cv));
	motor->irA(cv, 5200);
	COMPROBAR(llega([&] { return sesion.enNegro(YT); }, 3000));
	sesion.ponerNegro(YT, false);

	PASO("trozo sin repetir: se detiene en su fin");
	sesion.lanzar(fondoRojo, AMBAS);
	cambiar([](Entrada &e) {
		e.contenido.inicioMs = 1000;
		e.contenido.finMs = 2000;
		e.reproduccion.alTerminar = AlTerminar::UltimoCuadro;
	});
	esperar(900);
	sesion.lanzar(vid, {YT});
	COMPROBAR(llega([&] { return centro(*motor, YT, verde); }));
	COMPROBAR(llega([&] { return !motor->medio(vid).reproduciendo; }, 2500));
	esperar(300);
	COMPROBAR(sesion.alAire(YT) == vid && motor->medio(vid).posicionMs >= 900);
	sesion.lanzar(fondoRojo, AMBAS);

	PASO("un audio suena sin cambiar la imagen");
	COMPROBAR(llega([&] { return centro(*motor, YT, rojo); }));
	// El corte funde durante dos cuadros para no chasquear: se espera a que acabe.
	esperar(150);
	const QImage previoAudio = cuadro(*motor, YT);
	COMPROBAR(sesion.lanzar(aud));
	COMPROBAR(llega([&] { return oido.tono(2000) > 0.03; }));
	COMPROBAR(cuadro(*motor, YT) == previoAudio);
	COMPROBAR(centro(*motor, SALA, rojo));
	COMPROBAR(motor->escuchando(aud));
	sesion.detenerAudio(aud);
	COMPROBAR(llega([&] { return oido.tono(2000) < 0.005; }, 1500));

	PASO("grabación");
	cambiar([](Entrada &e) {
		e.contenido = {TipoContenido::Video, e.contenido.dato};
		e.reproduccion = {};
	});
	const QString motivoGrabar = motor->grabar(carpeta + u"/grabaciones"_s);
	COMPROBAR(motivoGrabar.isEmpty());
	std::printf("      codificador: %s\n", qPrintable(motor->codificadorGrabacion()));
	QElapsedTimer duracion;
	duracion.start();
	sesion.lanzar(vid, {YT});
	esperar(3000);
	const int enviados = motor->cuadrosGrabados();
	const QString archivo = motor->archivoGrabacion();
	const double segundos = duracion.elapsed() / 1000.0;
	motor->detenerGrabacion();
	QByteArray informe;
	COMPROBAR(ejecutar(QStringLiteral(FFPROBE),
					   {u"-v"_s, u"error"_s, u"-count_frames"_s, u"-show_entries"_s,
						u"stream=codec_type,nb_read_frames,width,height"_s, u"-of"_s, u"json"_s, archivo},
					   &informe));
	int cuadros = 0;
	bool hayAudio = false;
	for (const QJsonValue &v : QJsonDocument::fromJson(informe).object().value(u"streams"_s).toArray()) {
		const QJsonObject s = v.toObject();
		if (s.value(u"codec_type"_s) == u"video"_s) {
			cuadros = s.value(u"nb_read_frames"_s).toString().toInt();
			COMPROBAR(s.value(u"width"_s).toInt() == 1920 && s.value(u"height"_s).toInt() == 1080);
		} else {
			hayAudio = true;
		}
	}
	std::printf("      %d cuadros en %.2f s (%d enviados)\n", cuadros, segundos, enviados);
	COMPROBAR(hayAudio);
	COMPROBAR(std::abs(cuadros - segundos * 30) <= 12);
	QByteArray volumen;
	COMPROBAR(ejecutar(QStringLiteral(FFMPEG), {u"-v"_s, u"info"_s, u"-i"_s, archivo, u"-af"_s,
												u"volumedetect"_s, u"-f"_s, u"null"_s, u"-"_s},
					   &volumen));
	const qsizetype marca = volumen.indexOf("max_volume:");
	COMPROBAR(marca >= 0 && volumen.mid(marca + 11, 8).trimmed().split(' ').first().toDouble() > -30);

	PASO("cierre");
	obs_remove_raw_audio_callback(0, Oido::recibir, &oido);
	motor->usar(nullptr);
	motor.reset();
}

} // namespace

int main(int argc, char **argv)
{
	QCoreApplication aplicacion(argc, argv);
	QTemporaryDir carpeta;
	const QStringList argumentos = aplicacion.arguments();

	// Arranque y cierre sin nada: lo que queda sin liberar es de libobs y sus módulos.
	if (argumentos.contains(u"--vacio"_s)) {
		QString motivo;
		auto motor = Motor::iniciar({carpeta.path(), false}, &motivo);
		if (!motor)
			return 1;
		esperar(300);
		motor.reset();
		std::printf("restos=%ld\n", bnum_allocs());
		return 0;
	}

	probarSala();
	probarMotor(carpeta.path());
	const long restos = bnum_allocs();

	QByteArray salida;
	COMPROBAR(ejecutar(QCoreApplication::applicationFilePath(), {u"--vacio"_s}, &salida));
	const qsizetype marca = salida.indexOf("restos=");
	const long vacio = marca < 0 ? -1 : salida.mid(marca + 7).trimmed().toLong();
	std::printf("asignaciones sin liberar: %ld (arranque vacío: %ld)\n", restos, vacio);
	COMPROBAR(restos <= vacio);

	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
