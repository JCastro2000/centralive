// guardian_ptz <proceso> <memoria> <aviso de cierre>
//
// Espera a que termine el programa. Si termina sin haber dejado la cámara parada (se
// cerró de golpe mientras la movía), le manda la parada y se va. No tiene ventana. La
// dirección de la cámara le llega por memoria compartida, no por la línea de órdenes.

#include "enlace_ptz.h"
#include "guardian_ptz.h"

#include <windows.h>

#include <QCoreApplication>
#include <QElapsedTimer>

#include <cstdlib>

int main(int argc, char *argv[])
{
	QCoreApplication aplicacion(argc, argv);
	if (argc != 4)
		return 2;
	const DWORD pid = DWORD(std::strtoul(argv[1], nullptr, 10));
	const HANDLE memoria = reinterpret_cast<HANDLE>(quintptr(std::strtoull(argv[2], nullptr, 10)));
	const HANDLE cierre = reinterpret_cast<HANDLE>(quintptr(std::strtoull(argv[3], nullptr, 10)));
	const auto *datos = static_cast<const MemoriaGuardian *>(MapViewOfFile(memoria, FILE_MAP_READ, 0, 0, 0));
	if (!datos)
		return 2;
	if (const HANDLE programa = OpenProcess(SYNCHRONIZE, FALSE, pid)) {
		const HANDLE esperas[] = {programa, cierre};
		WaitForMultipleObjects(2, esperas, FALSE, INFINITE);
	}
	if (!datos->peligro)
		return 0;
	const MemoriaGuardian::Ranura &r = datos->ranuras[datos->vigente];
	const DestinoPtz destino{QString::fromLatin1(r.ip), quint16(r.puerto), EnlacePtz(r.tipo)};
	if (destino.ip.isEmpty())
		return 0;

	Enlace enlace(destino);
	QElapsedTimer reloj;
	reloj.start();
	// Con TCP, una conexión propia: la cámara puede tardar en soltar la del programa.
	while (!enlace.conectar()) {
		if (reloj.elapsed() > 10000)
			return 1;
		QThread::msleep(100);
	}
	// Dos tandas, cada una de varias paradas, por si se pierde algo.
	for (int tanda = 0; tanda < 2; ++tanda) {
		enlace.reiniciarSecuencia();
		Visca::Ordenes ordenes;
		ordenes.detener();
		while (ordenes.parando()) {
			if (const auto m = ordenes.siguiente(reloj.elapsed()))
				enlace.enviar(*m);
			else
				QThread::msleep(5);
		}
		enlace.terminarDeEnviar();
		QThread::msleep(150);
	}
	return 0;
}
