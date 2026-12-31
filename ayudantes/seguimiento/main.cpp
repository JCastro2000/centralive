// El ayudante del seguimiento: analiza los cuadros que deja el programa en memoria
// compartida. No abre la cámara ni habla con la red.
//   seguimiento <canal> <proceso del programa> [--sin-tarjeta] [--modelo <archivo>]

#include "detector.h"
#include "enlace.h"
#include "rastreador.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>

#define NOMINMAX
#include <windows.h>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
	QCoreApplication app(argc, argv);
	const QStringList args = app.arguments();
	if (args.size() < 3)
		return 2;
	const auto canal = Enlace::Canal::abrir(args[1]);
	const HANDLE padre = OpenProcess(SYNCHRONIZE, FALSE, args[2].toUInt());
	if (!canal || !padre)
		return 2;
	// Siempre por detrás de la transmisión.
	SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);

	const int cual = args.indexOf(u"--modelo"_s);
	QString modelo = cual > 0 ? args.value(cual + 1) : app.applicationDirPath() + u"/seguimiento_tiny.onnx"_s;
	if (!QFile::exists(modelo)) {
		canal->ponerEstado(Enlace::Estado::SinModelo);
		// Que el programa alcance a leerlo.
		WaitForSingleObject(padre, 5000);
		return 3;
	}
	canal->latir();
	const auto detector = Detector::cargar(modelo, !args.contains(u"--sin-tarjeta"_s));
	if (!detector) {
		canal->ponerEstado(Enlace::Estado::Fallo);
		return 3;
	}
	canal->ponerEstado(Enlace::Estado::Listo, detector->usaTarjeta());

	Seguimiento::Rastreador rastreador;
	Enlace::Resultado resultado;
	while (canal->esperar(200, padre)) {
		canal->latir();
		Enlace::Cuadro cuadro;
		if (!canal->tomar(cuadro))
			continue;
		QElapsedTimer tarda;
		tarda.start();
		QList<Seguimiento::Persona> personas;
		try {
			personas = detector->buscar(cuadro.datos, cuadro.ancho, cuadro.alto, cuadro.ancho * 4);
		} catch (const std::exception &) {
			canal->ponerEstado(Enlace::Estado::Fallo);
			return 3;
		}
		for (Seguimiento::Persona &p : personas)
			p.firma = Seguimiento::firmaDe(cuadro.datos, cuadro.ancho, cuadro.alto, cuadro.ancho * 4, p.caja);
		resultado.personas = rastreador.actualizar(personas, cuadro.marca);
		resultado.marca = cuadro.marca;
		resultado.msAnalisis = float(tarda.nsecsElapsed()) / 1e6f;
		++resultado.numero;
		canal->publicar(resultado);
	}
	return 0;
}
