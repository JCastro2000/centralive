// Diez minutos transmitiendo en local, grabando y cambiando de entrada. No va en CTest.
// Uso: resistencia [minutos]

#include "programa.h"

#include "escritorio.h"

#include <QTcpServer>

#define NOMINMAX
#include <windows.h>
#include <psapi.h>

namespace {

double memoriaMB()
{
	PROCESS_MEMORY_COUNTERS_EX c = {};
	GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&c), sizeof(c));
	return double(c.PrivateUsage) / 1048576;
}

void informe(Motor &motor, const char *cuando, int cambios)
{
	const EstadoTransmision e = motor.estadoTransmision();
	std::printf("%s: %lld s, %d cambios, memoria %.0f MB, %d cuadros, %d kbps, perdidos red %d, codificacion %d, "
				"dibujo %d\n",
				cuando, e.tiempoMs / 1000, cambios, memoriaMB(), e.cuadros, e.kbps, e.perdidosRed,
				e.perdidosCodificacion, e.perdidosDibujo);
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
	const int minutos = argc > 1 ? std::max(1, std::atoi(argv[1])) : 10;

	QTemporaryDir temporal;
	const QString base = temporal.path();
	const QString ffmpeg = QString::fromUtf8(FFMPEG);
	const QString imagen = pintar(base + u"/imagen.png"_s, QColor(30, 90, 160));
	const QString video = base + u"/video.mp4"_s;
	COMPROBAR(hecho(ffmpeg, {u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s, u"testsrc2=s=1920x1080:r=30:d=20"_s,
							 u"-f"_s, u"lavfi"_s, u"-i"_s, u"sine=f=300:d=20"_s, u"-pix_fmt"_s, u"yuv420p"_s,
							 u"-shortest"_s, video}));

	QString motivo;
	const std::unique_ptr<Motor> motor = Motor::iniciar({base + u"/motor"_s, false}, &motivo);
	if (!motor) {
		std::printf("No arranca el motor: %s\n", qPrintable(motivo));
		return 1;
	}
	{
		Programa p(*motor, base + u"/programa"_s);
		p.soltar({QUrl::fromLocalFile(video), QUrl::fromLocalFile(imagen)});

		QTcpServer libre;
		libre.listen(QHostAddress::LocalHost);
		const int puerto = libre.serverPort();
		libre.close();
		// El receptor no guarda nada: solo recibe.
		QProcess receptor;
		sinVentana(receptor);
		receptor.start(ffmpeg, {u"-v"_s, u"error"_s, u"-f"_s, u"flv"_s, u"-listen"_s, u"1"_s, u"-i"_s,
								u"rtmp://127.0.0.1:%1/vivo"_s.arg(puerto), u"-c"_s, u"copy"_s, u"-f"_s, u"null"_s,
								u"-"_s});
		receptor.waitForStarted();
		esperar(500);
		Configuracion c = p.ventana->configuracion();
		c.servicio = u"personalizado"_s;
		c.servidor = u"rtmp://127.0.0.1:%1/vivo"_s.arg(puerto);
		c.grabarAlTransmitir = true;
		c.confirmarDetener = false;
		COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
		p.ventana->iniciarTransmision();
		COMPROBAR(llega([&] { return motor->estadoTransmision().conectada; }, 6000));

		const QStringList nombres{u"video"_s, u"imagen"_s};
		int cambios = 0;
		QElapsedTimer reloj;
		reloj.start();
		bool primero = false;
		while (reloj.elapsed() < minutos * 60000LL) {
			p.dobleClic(nombres.at(cambios % 2));
			++cambios;
			esperar(4000);
			if (!primero && reloj.elapsed() > 30000) {
				informe(*motor, "principio", cambios);
				primero = true;
			}
		}
		informe(*motor, "final", cambios);
		COMPROBAR(motor->transmitiendo() && motor->grabando() && receptor.state() == QProcess::Running);
		const QString grabacion = motor->archivoGrabacion();
		p.ventana->detenerTransmision();
		motor->detenerGrabacion();
		std::printf("grabacion: %lld MB\n", QFileInfo(grabacion).size() / 1048576);
		if (!receptor.waitForFinished(5000)) {
			receptor.kill();
			receptor.waitForFinished(3000);
		}
	}
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
