// Centralive: programa de transmisión sobre el motor de OBS. GPLv2 o posterior.
//
// Opciones para revisar el aspecto sin nadie delante:
//   --config <carpeta>   configuración en otra carpeta
//   --ejemplo            abre un culto de ejemplo, sin guardar nada
//   --escena <nombre>    «principal» o «video», qué se lanza en el ejemplo
//   --captura <png>      guarda una imagen de la ventana y sale (solo con lanzador.exe)
//   --probar-sala <png>  con --captura: abre la sala dos segundos y guarda su imagen
//   --modulos <txt>      con --captura: anota de dónde se cargó cada biblioteca, para
//                        comprobar el paquete que se reparte

#include "captura.h"
#include "ejemplo.h"
#include "escritorio.h"
#include "espanol.h"
#include "estilo.h"
#include "instancia.h"
#include "midi_entrada.h"
#include "nombre.h"
#include "mando_lector.h"
#include "preparacion.h"
#include "ventana.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QContextMenuEvent>
#include <QFile>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QWindow>
#include <QScreen>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>

#include <cstdio>
#include <string_view>

#include <psapi.h>

using namespace Qt::StringLiterals;

namespace {

// Solo esta ventana, incluido lo que dibuja Direct3D: no se mira el resto de la pantalla.
bool capturar(QWidget *ventana, const QString &ruta)
{
	QImage imagen = imagenDeVentana(ventana);
	// Un menú abierto es otra ventana: se dibuja encima, donde está.
	if (const QWidget *menu = ventana->findChild<QMenu *>(u"menuEntrada"_s); menu && menu->isVisible()) {
		QPixmap dibujo = const_cast<QWidget *>(menu)->grab();
		const qreal dpr = dibujo.devicePixelRatio();
		dibujo.setDevicePixelRatio(1);
		QPainter(&imagen).drawPixmap((menu->mapToGlobal(QPoint()) - ventana->mapToGlobal(QPoint())) * dpr, dibujo);
	}
	return !imagen.isNull() && imagen.save(ruta);
}

// La ruta de cada biblioteca cargada en este momento, una por línea.
bool anotarModulos(const QString &ruta)
{
	HMODULE modulos[1024];
	DWORD bytes = 0;
	QFile salida(ruta);
	if (!EnumProcessModules(GetCurrentProcess(), modulos, sizeof(modulos), &bytes) || !salida.open(QIODevice::WriteOnly))
		return false;
	for (DWORD i = 0; i < std::min<DWORD>(bytes / sizeof(HMODULE), 1024); ++i) {
		wchar_t nombre[MAX_PATH * 4];
		if (const DWORD n = GetModuleFileNameW(modulos[i], nombre, MAX_PATH * 4))
			salida.write(QString::fromWCharArray(nombre, int(n)).toUtf8() + '\n');
	}
	return true;
}

} // namespace

int main(int argc, char **argv)
{
	// Las capturas y la prueba de la sala son para revisar sin nadie delante: nunca en el
	// escritorio del usuario. Se comprueba antes de crear ninguna ventana.
	for (int i = 1; i < argc; ++i) {
		const std::string_view opcion = argv[i];
		if ((opcion.starts_with("--captura") || opcion.starts_with("--probar-sala")) && enEscritorioVisible()) {
			std::fputs("--captura y --probar-sala solo funcionan con lanzador.exe.\n", stderr);
			return 3;
		}
	}
	QApplication aplicacion(argc, argv);
	ponerIdentidad();
	aplicacion.setApplicationName(u"Centralive"_s);
	ponerQtEnEspanol(aplicacion);
	aplicacion.setStyle(u"Fusion"_s);
	aplicacion.setPalette(Estilo::paleta());
	aplicacion.setStyleSheet(Estilo::hoja());

	QCommandLineParser opciones;
	const QCommandLineOption config(u"config"_s, u"Carpeta de configuración"_s, u"carpeta"_s);
	const QCommandLineOption ejemplo(u"ejemplo"_s, u"Proyecto de ejemplo"_s);
	const QCommandLineOption escena(u"escena"_s, u"principal o video"_s, u"nombre"_s, u"principal"_s);
	const QCommandLineOption captura(u"captura"_s, u"Guardar la ventana y salir"_s, u"png"_s);
	const QCommandLineOption sala(u"probar-sala"_s, u"Probar la sala y guardar su imagen"_s, u"png"_s);
	const QCommandLineOption modulos(u"modulos"_s, u"Anotar las bibliotecas cargadas"_s, u"txt"_s);
	const QCommandLineOption ayuda = opciones.addHelpOption();
	opciones.addOptions({config, ejemplo, escena, captura, sala, modulos});
	opciones.process(aplicacion);
	Q_UNUSED(ayuda);

	// Las rutas se resuelven ahora: el motor cambia la carpeta actual.
	const auto absoluta = [&](const QCommandLineOption &o) {
		return opciones.isSet(o) ? QFileInfo(opciones.value(o)).absoluteFilePath() : QString();
	};
	const QString rutaCaptura = absoluta(captura);
	const QString rutaSala = absoluta(sala);
	const bool revision = !rutaCaptura.isEmpty();
	const QString rutaModulos = absoluta(modulos);

	QTemporaryDir temporal;
	QString carpeta = absoluta(config);
	if (carpeta.isEmpty())
		carpeta = revision || opciones.isSet(ejemplo)
					  ? temporal.path()
					  : QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

	// El programa se llamaba de otra forma: la primera vez se traen sus ajustes. Con --config o en
	// una revisión no se copia nada.
	if (!opciones.isSet(config) && !revision && !opciones.isSet(ejemplo) && !traerAjustesAnteriores(carpeta))
		return 0;

	// Antes de arrancar el motor, que ya escribe en la carpeta.
	Instancia instancia(carpeta);
	if (!instancia.principal())
		return 0;

	// El instalador mira este nombre: no instala con el programa abierto.
	CreateMutexW(nullptr, FALSE, L"CentraliveAbierta");

	QString motivo;
	const std::unique_ptr<Motor> motor = Motor::iniciar({carpeta, !revision}, &motivo);
	if (!motor) {
		if (revision)
			std::printf("%s\n", qPrintable(motivo));
		else
			QMessageBox::critical(nullptr, u"Centralive"_s, motivo);
		return 1;
	}

	Ventana ventana(*motor, carpeta);
	instancia.alLlamar = [&ventana] {
		if (ventana.isMinimized())
			ventana.setWindowState((ventana.windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
		ventana.raise();
		ventana.activateWindow();
		SetForegroundWindow(reinterpret_cast<HWND>(ventana.winId()));
	};

	const bool deEjemplo = opciones.isSet(ejemplo);
	if (deEjemplo)
		ventana.usarSinGuardar(crearEjemplo(temporal.path() + u"/ejemplo"_s), u"Culto del sábado"_s);

	const QSize disponible = QGuiApplication::primaryScreen()->availableSize();
	if (revision) {
		// Sin quitar el foco a lo que el usuario esté haciendo.
		ventana.setAttribute(Qt::WA_ShowWithoutActivating);
		ventana.resize(1440, 1076);
		ventana.show();
	} else {
		ventana.resize(std::min(1440, disponible.width()), std::min(1110, disponible.height() - 40));
		if (ventana.restaurarGeometria())
			ventana.show();
		else
			ventana.showMaximized();
	}
	// Después de mostrarla, para que las preguntas salgan sobre ella.
	if (!deEjemplo) {
		ventana.abrirInicial();
		if (!revision) {
			ventana.sala().iniciar();
			ventana.iniciarMidi(aparatosWinmm());
			ventana.iniciarMando(std::make_unique<FuenteSdl>());
			ventana.asistenteSiPrimeraVez();
			ventana.actualizador().buscar();
			// Solo el programa de verdad toca el canal de YouTube.
			if (!deEjemplo)
				ventana.preparacion().iniciar();
		}
	}

	bool capturado = !revision;
	if (revision) {
		if (opciones.isSet(ejemplo)) {
			// Con los medios ya abiertos, se pone la misma situación que en los bocetos.
			QTimer::singleShot(1000, &ventana, [&] {
				Sesion &s = ventana.sesion();
				const auto id = [&s](const char *nombre) {
					for (const Entrada &e : s.proyecto().entradas())
						if (e.nombre == QString::fromUtf8(nombre))
							return e.id;
					return QUuid();
				};
				if (opciones.value(escena) == u"video"_s) {
					s.lanzar(id("Video misionero"), {Salidas::youtube, Salidas::sala});
					s.seguirYouTube(Salidas::sala, false);
					s.ponerEnPrevio(id("Webcam general"));
					QTimer::singleShot(700, &ventana,
									   [&motor, video = id("Video misionero")] { motor->irA(video, 243000); });
				} else {
					s.lanzar(id("Cámara y letra"), {Salidas::youtube});
					s.lanzar(id("Himno 1"), {Salidas::sala});
					s.ponerEnPrevio(id("Video misionero"));
				}
			});
		}
		if (opciones.value(escena) == u"menu"_s)
			QTimer::singleShot(2500, &ventana, [&ventana] {
				// El segundo recuadro, un video en el ejemplo.
				const QList<QFrame *> recuadros = ventana.findChildren<QFrame *>(u"recuadro"_s);
				if (QWidget *w = recuadros.value(1)) {
					QContextMenuEvent evento(QContextMenuEvent::Mouse, QPoint(90, 70), w->mapToGlobal(QPoint(90, 70)));
					QApplication::sendEvent(w, &evento);
				}
			});
		QTimer::singleShot(4000, &ventana, [&] {
			capturado = capturar(&ventana, rutaCaptura);
			std::printf("captura %s: %s\n", capturado ? "guardada" : "fallida", qPrintable(rutaCaptura));
			if (!rutaModulos.isEmpty())
				capturado &= anotarModulos(rutaModulos);
			if (rutaSala.isEmpty()) {
				aplicacion.quit();
				return;
			}
			// El último monitor que no sea el principal; si no hay otro, el principal.
			const QScreen *elegida = QGuiApplication::primaryScreen();
			for (const QScreen *p : QGuiApplication::screens())
				if (p != QGuiApplication::primaryScreen())
					elegida = p;
			ventana.sala().abrirEn(SalidaSala::identificador(elegida),
								   elegida == QGuiApplication::primaryScreen());
			QTimer::singleShot(2000, &ventana, [&, elegida] {
				QWidget *w = ventana.sala().ventana();
				const bool bien = w && capturar(w, rutaSala);
				std::printf("sala en %s (%d monitores): %s\n", qPrintable(elegida->name()),
							int(QGuiApplication::screens().size()), bien ? "guardada" : "fallida");
				capturado &= bien;
				ventana.sala().cerrar();
				aplicacion.quit();
			});
		});
	}

	const int resultado = aplicacion.exec();
	return resultado ? resultado : capturado ? 0 : 1;
}
