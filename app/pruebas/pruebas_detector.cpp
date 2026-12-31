// El detector de verdad (YOLOX sobre ONNX Runtime) con la imagen de ejemplo del
// repositorio de YOLOX, que no va en Git: sin ella la prueba se salta (código 4). Mide
// además lo que tarda cada cuadro y cuánto procesador gasta.

#include "comun.h"
#include "detector.h"
#include "rastreador.h"
#include "seguidor.h"

#include <QCoreApplication>
#include <QDir>

#include <QElapsedTimer>
#include <QImage>
#include <QTemporaryDir>

#define NOMINMAX
#include <windows.h>

namespace {

double procesadorMs()
{
	FILETIME creado, terminado, sistema, usuario;
	GetProcessTimes(GetCurrentProcess(), &creado, &terminado, &sistema, &usuario);
	const auto ms = [](const FILETIME &f) {
		return double((quint64(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 1e4;
	};
	return ms(sistema) + ms(usuario);
}

double solape(const QRectF &a, const QRectF &b)
{
	const QRectF c = a.intersected(b);
	const double comun = c.width() * c.height();
	return comun / (a.width() * a.height() + b.width() * b.height() - comun);
}

// El ayudante de verdad junto a un DirectML que no sirve, en una carpeta temporal: tiene
// que arrancar con el procesador sin caerse.
void probarDirectmlInservible()
{
	QTemporaryDir carpeta;
	const QDir origen(QCoreApplication::applicationDirPath());
	for (const char *nombre : {"seguimiento.exe", "onnxruntime.dll", "onnxruntime_providers_shared.dll",
							   "seguimiento_tiny.onnx"})
		COMPROBAR(QFile::copy(origen.filePath(QString::fromLatin1(nombre)), carpeta.filePath(QString::fromLatin1(nombre))));
	COMPROBAR(QFile::copy(QStringLiteral(DIRECTML_VACIO), carpeta.filePath(QStringLiteral("DirectML.dll"))));

	Seguimiento::Ayudante ayudante(carpeta.filePath(QStringLiteral("seguimiento.exe")), {});
	QElapsedTimer reloj;
	reloj.start();
	ayudante.arrancar(0);
	while (ayudante.estado() != Seguimiento::Ayudante::Estado::Listo && reloj.elapsed() < 20000) {
		ayudante.atender(reloj.elapsed());
		Sleep(10);
	}
	COMPROBAR(ayudante.estado() == Seguimiento::Ayudante::Estado::Listo);
	// El mismo proceso, sin haber tenido que relanzarlo.
	COMPROBAR(ayudante.generacion() == 1 && !ayudante.procesadorPorFallo() && !ayudante.usaTarjeta());
	ayudante.parar();
}

} // namespace

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	probarDirectmlInservible();
	const QImage foto(QString::fromUtf8(FOTO));
	if (foto.isNull()) {
		std::printf("Sin la foto de ejemplo: se salta el resto.\n");
		return fallos ? 1 : 4;
	}
	// El trozo con los jugadores, al tamaño de los cuadros que manda el programa.
	const QRect trozo(564, 4, 624, 415);
	const QImage cuadro = foto.copy(trozo).scaledToHeight(234, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32);
	const auto esperada = [&trozo](int x0, int y0, int x1, int y1) {
		return QRectF(double(x0 - trozo.x()) / trozo.width(), double(y0 - trozo.y()) / trozo.height(),
					  double(x1 - x0) / trozo.width(), double(y1 - y0) / trozo.height());
	};
	// Las tres personas grandes, según las marcas de la propia imagen.
	const QRectF personas[] = {esperada(610, 53, 785, 355), esperada(808, 80, 994, 408), esperada(962, 14, 1057, 282)};

	for (const char *nombre : {"yolox_tiny.onnx", "yolox_nano.onnx"}) {
		for (const bool tarjeta : {true, false}) {
			const auto detector = Detector::cargar(QString::fromUtf8(MODELOS) + u'/' + QString::fromLatin1(nombre), tarjeta);
			COMPROBAR(detector != nullptr);
			if (!detector)
				continue;
			const auto buscar = [&] {
				return detector->buscar(cuadro.constBits(), cuadro.width(), cuadro.height(), int(cuadro.bytesPerLine()));
			};
			auto halladas = buscar(); // El primero prepara y tarda más.
			for (const QRectF &p : personas)
				COMPROBAR(std::ranges::any_of(halladas, [&p](const auto &h) { return solape(h.caja, p) > 0.5; }));
			const int vueltas = 60;
			const double antes = procesadorMs();
			QElapsedTimer reloj;
			reloj.start();
			for (int i = 0; i < vueltas; ++i)
				halladas = buscar();
			const double ms = double(reloj.nsecsElapsed()) / 1e6 / vueltas;
			const double cpu = (procesadorMs() - antes) / vueltas;
			SYSTEM_INFO info;
			GetSystemInfo(&info);
			std::printf("%s con %s: %d personas, %.1f ms por cuadro, %.1f ms de procesador por cuadro "
						"(%.2f %% de este PC a 12,5 por segundo)\n",
						nombre, detector->usaTarjeta() ? "la tarjeta" : "el procesador", int(halladas.size()), ms, cpu,
						cpu * 12.5 / 10 / info.dwNumberOfProcessors);
			COMPROBAR(tarjeta == detector->usaTarjeta());
			// Una imagen vacía no tiene personas.
			const QByteArray negro(cuadro.sizeInBytes(), '\0');
			COMPROBAR(detector->buscar(reinterpret_cast<const uchar *>(negro.constData()), cuadro.width(),
									   cuadro.height(), int(cuadro.bytesPerLine())).isEmpty());
		}
	}
	COMPROBAR(Detector::cargar(QStringLiteral("no/existe.onnx"), false) == nullptr);
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
