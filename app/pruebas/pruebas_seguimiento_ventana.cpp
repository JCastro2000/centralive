// El bloque «Seguimiento», su capa y la captura de cuadros, con un ayudante sin detector.
// Abre ventanas: con lanzador.exe. Con una carpeta, guarda capturas.

#include "comun.h"
#include "escritorio.h"
#include "estilo.h"
#include "motor.h"
#include "seguimiento_panel.h"

#include <graphics/vec4.h>
#include <obs.h>

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QThread>
#include <QVBoxLayout>

#define NOMINMAX
#include <windows.h>

using namespace Seguimiento;

namespace {

bool llega(const std::function<bool()> &que, int ms = 3000)
{
	QElapsedTimer t;
	t.start();
	do {
		QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
		if (que())
			return true;
		QThread::msleep(5);
	} while (t.elapsed() < ms);
	return false;
}

template<class T> T *en(QWidget *w, const char16_t *nombre)
{
	T *t = w->findChild<T *>(QString::fromUtf16(nombre));
	if (!t) {
		std::printf("No hay «%s»\n", qPrintable(QString::fromUtf16(nombre)));
		std::fflush(stdout);
		std::_Exit(1);
	}
	return t;
}

// La imagen de la cámara dibujada, con la capa encima: como la página de la cámara.
class Imagen : public QWidget {
public:
	Vista vista;

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		const double escala = std::min(width() / 1920.0, height() / 1080.0);
		const QRectF r((width() - 1920 * escala) / 2, (height() - 1080 * escala) / 2, 1920 * escala, 1080 * escala);
		p.fillRect(r, QColor(0x5a, 0x3f, 0x34));
		p.setPen(Qt::NoPen);
		for (const Persona &persona : vista.personas) {
			const QRectF c(r.x() + persona.caja.x() * r.width(), r.y() + persona.caja.y() * r.height(),
						   persona.caja.width() * r.width(), persona.caja.height() * r.height());
			p.setBrush(QColor(0x26, 0x34, 0x4a));
			p.drawRoundedRect(c.adjusted(c.width() * 0.08, c.height() * 0.4, -c.width() * 0.08, 0), 40, 40);
			p.setBrush(QColor(0xc8, 0x96, 0x74));
			p.drawEllipse(QPointF(c.center().x(), c.top() + c.height() * 0.22), c.width() * 0.2, c.width() * 0.22);
		}
		pintarSeguimiento(p, r, vista);
	}
};

void guardar(QWidget *w, const QString &carpeta, const QString &nombre)
{
	if (!carpeta.isEmpty())
		COMPROBAR(w->grab().save(carpeta + u'/' + nombre));
}

void probarPanel(const QString &capturas)
{
	const QString falso = QCoreApplication::applicationDirPath() + u"/seguimiento_falso.exe"_s;
	ControlSeguimiento control(falso);
	std::vector<Mando> ordenes;
	control.alOrdenar = [&](const Mando &o) { ordenes.push_back(o); };
	Camara camara;
	camara.posicion = QPoint(120, 30);
	control.camara = [&] { return camara; };

	QWidget pagina;
	pagina.setObjectName(u"fondo"_s);
	pagina.setAttribute(Qt::WA_StyledBackground);
	auto *fila = new QHBoxLayout(&pagina);
	fila->setContentsMargins(12, 12, 12, 12);
	fila->setSpacing(12);
	auto *imagen = new Imagen;
	fila->addWidget(imagen, 1);
	auto *panel = new PanelSeguimiento(control);
	panel->setFixedWidth(400);
	fila->addWidget(panel, 0, Qt::AlignTop);
	int guardados = 0;
	Ajustes guardado;
	panel->alCambiarAjustes = [&](const Ajustes &a) {
		guardado = a;
		++guardados;
	};
	panel->posiciones = [] { return QList<std::pair<int, QString>>{{0, u"Púlpito"_s}, {2, u"Centro"_s}}; };
	pagina.resize(1366, 768);
	pagina.show();

	en<QPushButton>(panel, u"perfilCuerpo")->click();
	COMPROBAR(control.ajustes().perfil == Perfil::Cuerpo && guardado.perfil == Perfil::Cuerpo);
	en<QPushButton>(panel, u"perfilRostro")->click();
	en<QSlider>(panel, u"movimiento")->setValue(20);
	en<QSlider>(panel, u"zonaQuieta")->setValue(80);
	COMPROBAR(guardado.movimiento == 0.2 && guardado.zonaQuieta == 0.8 && guardados == 4);
	Ajustes a = control.ajustes();
	a.movimiento = 0.7;
	a.zonaQuieta = 0.45;
	control.ponerAjustes(a);

	en<QPushButton>(panel, u"seguimientoSiguiendo")->click();
	COMPROBAR(control.seguidor().siguiendo());
	en<QPushButton>(panel, u"seguimientoPausado")->click();
	COMPROBAR(!control.seguidor().siguiendo());

	// Un ayudante que muere al abrir la tarjeta: la página dice que usa el procesador.
	auto *procesador = en<QLabel>(panel, u"seguimientoProcesador");
	COMPROBAR(procesador->isHidden());
	control.seguidor().ayudante().ponerArgumentos({u"--morir-con-tarjeta"_s});
	control.seguidor().mirar(true);
	COMPROBAR(llega([&] { return !procesador->isHidden(); }, 5000));
	guardar(&pagina, capturas, u"seguimiento-procesador.png"_s);
	control.seguidor().mirar(false);

	// El diálogo de ajustes avanzados.
	QTimer::singleShot(200, [&] {
		auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
		COMPROBAR(d != nullptr);
		if (!d)
			return;
		en<QSpinBox>(d, u"velocidadMaxima")->setValue(8);
		en<QComboBox>(d, u"alPerder")->setCurrentIndex(2);
		en<QPushButton>(d, u"limiteDerecho")->click();
		guardar(d, capturas, u"seguimiento-ajustes.png"_s);
		d->accept();
	});
	en<QPushButton>(panel, u"seguimientoAjustes")->click();
	COMPROBAR(guardado.velocidadMaxima == 8 && guardado.limiteDerecho == 120);
	COMPROBAR(guardado.alPerder == AlPerder::Volver && guardado.posicionAlPerder == 2);
	COMPROBAR(!guardado.limiteIzquierdo);

	// Clic en la imagen: las bandas negras no cuentan.
	COMPROBAR(!puntoDeImagen({500, 10}, {1000, 1000}));
	const auto centro = puntoDeImagen({500, 500}, {1000, 1000});
	COMPROBAR(centro && std::abs(centro->x() - 0.5) < 0.001 && std::abs(centro->y() - 0.5) < 0.001);

	Vista vista{{{1, {0.36, 0.18, 0.28, 0.82}, 0.9f, {}}, {2, {0.74, 0.34, 0.16, 0.6}, 0.8f, {}}}, 1,
				control.ajustes().mediaZona(), true};
	imagen->vista = vista;
	llega([] { return false; }, 300);
	const QImage con = pagina.grab().toImage();
	// El recuadro verde de la persona seguida.
	const QPoint borde = imagen->mapTo(&pagina, QPoint(0, 0));
	const double escala = std::min(imagen->width() / 1920.0, imagen->height() / 1080.0);
	const int x = borde.x() + int((imagen->width() - 1920 * escala) / 2 + 0.36 * 1920 * escala) + 1;
	const int y = borde.y() + int((imagen->height() - 1080 * escala) / 2 + 0.5 * 1080 * escala);
	COMPROBAR(con.pixelColor(x, y) == QColor(0x5f, 0xc0, 0x8a));
	guardar(&pagina, capturas, u"seguimiento-1366.png"_s);
	pagina.resize(1440, 900);
	llega([] { return false; }, 200);
	guardar(&pagina, capturas, u"seguimiento-1440.png"_s);
}

// Lo que queda de la capa dibujada con libobs, en un punto de 1920x1080.
QImage dibujarCapa(const Vista &vista)
{
	QImage salida(1920, 1080, QImage::Format_ARGB32);
	obs_enter_graphics();
	gs_texrender_t *lienzo = gs_texrender_create(GS_BGRA, GS_ZS_NONE);
	gs_stagesurf_t *copia = gs_stagesurface_create(1920, 1080, GS_BGRA);
	if (gs_texrender_begin(lienzo, 1920, 1080)) {
		vec4 negro;
		vec4_zero(&negro);
		gs_clear(GS_CLEAR_COLOR, &negro, 0, 0);
		gs_ortho(0, 1920, 0, 1080, -100, 100);
		dibujarSeguimiento(vista);
		gs_texrender_end(lienzo);
		gs_stage_texture(copia, gs_texrender_get_texture(lienzo));
		uint8_t *datos;
		uint32_t paso;
		if (gs_stagesurface_map(copia, &datos, &paso)) {
			for (int y = 0; y < 1080; ++y)
				std::memcpy(salida.scanLine(y), datos + size_t(y) * paso, 1920 * 4);
			gs_stagesurface_unmap(copia);
		}
	}
	gs_stagesurface_destroy(copia);
	gs_texrender_destroy(lienzo);
	obs_leave_graphics();
	return salida;
}

void probarCaptura()
{
	QTemporaryDir carpeta;
	QString motivo;
	auto motor = Motor::iniciar({carpeta.path(), false}, &motivo);
	COMPROBAR(motor != nullptr);
	if (!motor)
		return;
	obs_data_t *datos = obs_data_create();
	obs_data_set_int(datos, "color", 0xFF2040E0); // ABGR: casi todo rojo.
	obs_data_set_int(datos, "width", 1280);
	obs_data_set_int(datos, "height", 720);
	obs_source_t *color = obs_source_create_private("color_source", "color", datos);
	obs_data_release(datos);
	COMPROBAR(color != nullptr);
	{
		CapturaCuadros captura;
		QImage imagen;
		captura.pedir();
		llega([] { return false; }, 200);
		COMPROBAR(!captura.tomar(imagen)); // Sin fuente no hay cuadro.
		captura.ponerFuente(color);
		captura.pedir();
		COMPROBAR(llega([&] { return captura.tomar(imagen); }));
		COMPROBAR(imagen.size() == QSize(CapturaCuadros::ancho, CapturaCuadros::alto));
		const QColor c = imagen.isNull() ? QColor() : imagen.pixelColor(200, 100);
		COMPROBAR(c.red() > 200 && c.green() < 90 && c.blue() < 60);
		// No se entrega dos veces.
		COMPROBAR(!captura.tomar(imagen));
		captura.ponerFuente(nullptr);
	}
	obs_source_release(color);

	const QImage capa = dibujarCapa({{{1, {0.25, 0.25, 0.5, 0.5}, 0.9f, {}}}, 1, 0.105, true});
	COMPROBAR(capa.pixelColor(482, 540) == QColor(0x5f, 0xc0, 0x8a));
	COMPROBAR(capa.pixelColor(int(1920 * 0.395), 10) == QColor(0x6d, 0xb3, 0xf2));
	COMPROBAR((capa.pixel(960, 540) & 0xffffff) == 0);
}

} // namespace

int main(int argc, char **argv)
{
	if (enEscritorioVisible()) {
		std::fputs("Solo con lanzador.exe.\n", stderr);
		return 3;
	}
	QApplication aplicacion(argc, argv);
	aplicacion.setPalette(Estilo::paleta());
	aplicacion.setStyleSheet(Estilo::hoja());
	const QString capturas = aplicacion.arguments().value(1, qEnvironmentVariable("CAPTURAS"));
	probarPanel(capturas);
	probarCaptura();
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
