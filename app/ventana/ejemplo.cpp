#include "ejemplo.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>

using namespace Qt::StringLiterals;

namespace {

// El ffmpeg de las dependencias, que solo está donde se compiló.
QString ffmpegDeEjemplo()
{
	QFile f(QCoreApplication::applicationDirPath() + u"/ffmpeg_ejemplo.txt"_s);
	return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : u"ffmpeg"_s;
}

QImage lienzo(const QColor &fondo)
{
	QImage imagen(1280, 720, QImage::Format_RGB32);
	imagen.fill(fondo);
	return imagen;
}

void montanas(QPainter &p, const QColor &color)
{
	p.setPen(Qt::NoPen);
	p.setBrush(color);
	p.drawPolygon(QPolygon({{0, 500}, {360, 300}, {640, 460}, {880, 320}, {1280, 540}, {1280, 720}, {0, 720}}));
}

void orador(QPainter &p, int x, int y)
{
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(0x25, 0x34, 0x49));
	p.drawEllipse(QRect(x - 190, y + 150, 380, 380));
	p.setBrush(QColor(0xc9, 0x96, 0x75));
	p.drawEllipse(QRect(x - 100, y - 90, 200, 210));
	p.setBrush(QColor(0x8a, 0x5a, 0x34));
	p.drawRect(x - 210, y + 370, 420, 200);
}

QString guardar(const QImage &imagen, const QString &ruta)
{
	imagen.save(ruta);
	return ruta;
}

} // namespace

Proyecto crearEjemplo(const QString &carpeta)
{
	QDir().mkpath(carpeta);
	const auto ruta = [&carpeta](const char *nombre) { return carpeta + u'/' + QLatin1StringView(nombre); };

	QImage general = lienzo(QColor(0x3d, 0x34, 0x32));
	{
		QPainter p(&general);
		p.fillRect(200, 70, 880, 370, QColor(0x6b, 0x4a, 0x37));
		p.fillRect(200, 70, 150, 370, QColor(0x6e, 0x2d, 0x35));
		p.fillRect(930, 70, 150, 370, QColor(0x6e, 0x2d, 0x35));
		p.fillRect(450, 90, 380, 165, QColor(0xdf, 0xe5, 0xea));
		p.fillRect(585, 350, 110, 80, QColor(0x8a, 0x5a, 0x34));
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(0x1f, 0x1a, 0x1a));
		for (int x = 160; x < 1200; x += 180)
			p.drawEllipse(QPoint(x, 580), 52, 56);
		p.drawRect(0, 620, 1280, 100);
	}
	QImage ptz = lienzo(QColor(0x6e, 0x2d, 0x35));
	{
		QPainter p(&ptz);
		p.fillRect(320, 0, 640, 720, QColor(0x5a, 0x3e, 0x32));
		orador(p, 640, 200);
	}
	QImage afiche = lienzo(QColor(0xe8, 0xe4, 0xd8));
	{
		QPainter p(&afiche);
		p.fillRect(390, 50, 500, 620, QColor(0x32, 0x5a, 0x7e));
		p.fillRect(450, 110, 380, 40, Qt::white);
		p.fillRect(450, 170, 260, 24, QColor(0xbf, 0xd2, 0xe0));
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(0xf0, 0xb0, 0x4c));
		p.drawEllipse(QPoint(640, 400), 110, 110);
	}
	QImage espera = lienzo(QColor(0x19, 0x32, 0x4b));
	{
		QPainter p(&espera);
		montanas(p, QColor(0x2e, 0x70, 0x84));
	}
	QImage misionero = lienzo(QColor(0x2a, 0x40, 0x34));
	{
		QPainter p(&misionero);
		montanas(p, QColor(0x3f, 0x6b, 0x50));
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(0xf0, 0xc6, 0x6c));
		p.drawEllipse(QPoint(960, 200), 80, 80);
		p.setBrush(Qt::white);
		p.drawPolygon(QPolygon({{560, 260}, {560, 460}, {740, 360}}));
	}

	const QString imagenVideo = guardar(misionero, ruta("misionero.png"));
	const QString video = ruta("Video misionero.mp4");
	QProcess ffmpeg;
	ffmpeg.start(ffmpegDeEjemplo(),
				 {u"-v"_s, u"error"_s, u"-y"_s, u"-loop"_s, u"1"_s, u"-framerate"_s, u"10"_s, u"-i"_s, imagenVideo,
				  u"-f"_s, u"lavfi"_s, u"-i"_s, u"anullsrc=r=48000:cl=stereo"_s, u"-t"_s, u"252"_s, u"-c:v"_s,
				  u"libx264"_s, u"-preset"_s, u"ultrafast"_s, u"-g"_s, u"10"_s, u"-pix_fmt"_s, u"yuv420p"_s,
				  u"-c:a"_s, u"aac"_s, u"-shortest"_s, video});
	ffmpeg.waitForFinished(60000);

	const QString rutaPtz = guardar(ptz, ruta("ptz.png"));
	const QString rutaEspera = guardar(espera, ruta("espera.png"));
	const QString letra = u"Primera línea de la estrofa,\nsegunda línea de la estrofa."_s;

	Proyecto p;
	p.agregar(nuevaEntrada(TipoContenido::Imagen, u"Webcam general"_s, guardar(general, ruta("general.png"))));
	p.agregar(nuevaEntrada(TipoContenido::Imagen, u"Cámara PTZ"_s, rutaPtz));

	Entrada bienvenida = nuevaEntrada(TipoContenido::Composicion, u"Bienvenida"_s);
	bienvenida.piezas = {
		{{}, u"Orador"_s, {TipoContenido::Imagen, rutaPtz}, {1180, 180, 640, 360}},
		{{}, u"Tema"_s, {TipoContenido::Texto, u"Tema de hoy"_s}, {-420, -160, 1920, 1080}},
		{{}, u"Fondo"_s, {TipoContenido::Imagen, rutaEspera}},
	};
	p.agregar(bienvenida);

	Entrada himno = nuevaEntrada(TipoContenido::Composicion, u"Himno 1"_s);
	himno.piezas = {
		{{}, u"Letra"_s, {TipoContenido::Texto, letra}},
		{{}, u"Fondo"_s, {TipoContenido::Imagen, rutaEspera}},
	};
	himno.destinoHabitual = {Salidas::sala};
	p.agregar(himno);

	p.agregar(nuevaEntrada(TipoContenido::Video, u"Video misionero"_s, video));
	p.agregar(nuevaEntrada(TipoContenido::Imagen, u"Afiche campaña"_s, guardar(afiche, ruta("afiche.png"))));
	p.agregar(nuevaEntrada(TipoContenido::Imagen, u"Fondo de espera"_s, rutaEspera));

	Entrada conLetra = nuevaEntrada(TipoContenido::Composicion, u"Cámara y letra"_s);
	Contenido franja{TipoContenido::Texto, letra};
	franja.ajustes = {{u"bk_color"_s, 0x241a10}, {u"bk_opacity"_s, 90}};
	franja.ajustes.insert(u"extents_cy"_s, 220);
	conLetra.piezas = {
		{{}, u"Letra"_s, franja, {0, 800, 1920, 220}},
		{{}, u"Cámara"_s, {TipoContenido::Imagen, rutaPtz}},
	};
	p.agregar(conLetra);
	return p;
}
