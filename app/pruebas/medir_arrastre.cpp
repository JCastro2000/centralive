// Arrastra una pieza con 1000 movimientos por segundo durante 5 s mientras se
// graba, y dice cuánto se retienen los gráficos y cuántos cuadros se atrasan.
// No va en CTest; se corre con lanzador.exe.

#include "programa.h"

#include "editor.h"
#include "escritorio.h"

#include <QSpinBox>

namespace {

void raton(Editor &e, QEvent::Type tipo, QPointF punto)
{
	LienzoEditor &l = e.lienzo();
	const QPointF donde = l.aControl(punto);
	QMouseEvent evento(tipo, donde, l.mapToGlobal(donde), tipo == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
					   tipo == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::ControlModifier);
	QApplication::sendEvent(&l, &evento);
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
	const QString imagen = pintar(base + u"/a.png"_s, QColor(200, 0, 0));
	const std::unique_ptr<Motor> motor = Motor::iniciar({base + u"/motor"_s, false}, nullptr);
	if (!motor)
		return 1;
	Programa p(*motor, base + u"/cfg"_s);
	p.r.botones = {u"Vacía"_s};
	p.boton(p.ventana.get(), u"Nueva composición"_s)->click();
	esperar(100);
	Editor &e = *p.ventana->editor();
	e.agregarArchivos({imagen});
	p.r.color = Qt::blue;
	p.accion(&e, u"Color…"_s)->trigger();
	esperar(300);
	const QUuid pieza = e.copia().piezas.at(1).id;
	e.elegir(pieza);
	auto *ancho = e.findChild<QSpinBox *>(u"ancho"_s);
	ancho->setValue(640);
	// Recortada: es cuando libobs pide los gráficos al quitar un elemento.
	e.findChild<QSpinBox *>(u"recorteAbajo"_s)->setValue(20);
	e.elegir(e.copia().piezas.at(0).id);
	e.findChild<QCheckBox *>(u"visible"_s)->setChecked(false);
	e.elegir(pieza);
	e.aplicar();
	p.ventana->sesion().lanzar(e.copia().id, AMBAS);
	COMPROBAR(motor->grabar(base + u"/grabaciones"_s).isEmpty());
	esperar(1500);

	const QPointF centro = QRectF(e.caja(pieza)).center();
	motor->reiniciarMedidaGraficos();
	const uint32_t atrasados = obs_get_lagged_frames();
	const int perdidos = motor->cuadrosPerdidos();
	const int cuadros = motor->cuadrosGrabados();
	raton(e, QEvent::MouseButtonPress, centro);
	QElapsedTimer t;
	t.start();
	int movimientos = 0;
	while (t.elapsed() < 5000) {
		if (movimientos <= t.elapsed()) {
			raton(e, QEvent::MouseMove, centro + QPointF(movimientos % 400, movimientos % 250));
			++movimientos;
		}
		QCoreApplication::processEvents(QEventLoop::AllEvents, 1);
	}
	raton(e, QEvent::MouseButtonRelease, centro + QPointF(100, 100));
	const double segundos = t.elapsed() / 1000.0;
	std::printf("%d movimientos en %.1f s (%.0f/s)\n", movimientos, segundos, movimientos / segundos);
	std::printf("gráficos retenidos: %.1f ms en total, %.2f ms la peor vez\n", motor->graficosRetenidosMs(),
				motor->graficosPeorMs());
	std::printf("cuadros atrasados: %u; perdidos al codificar: %d; grabados: %d\n",
				obs_get_lagged_frames() - atrasados, motor->cuadrosPerdidos() - perdidos,
				motor->cuadrosGrabados() - cuadros);
	motor->detenerGrabacion();
	return fallos ? 1 : 0;
}
