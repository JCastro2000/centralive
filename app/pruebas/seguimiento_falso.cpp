// Un ayudante sin detector para las pruebas: las personas vienen dibujadas en la primera
// fila del cuadro (guion.h). También se cierra o se cuelga cuando el cuadro lo pide.

#include "enlace.h"
#include "guion.h"
#include "rastreador.h"

#include <QCoreApplication>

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
	if (args.contains(u"--sin-modelo"_s)) {
		canal->ponerEstado(Enlace::Estado::SinModelo);
		WaitForSingleObject(padre, 5000);
		return 3;
	}
	if (args.contains(u"--morir"_s))
		return 1;
	const bool tarjeta = !args.contains(u"--sin-tarjeta"_s);
	// Como un DirectML que tumba al ayudante.
	if (tarjeta && args.contains(u"--morir-con-tarjeta"_s))
		return 1;
	canal->ponerEstado(Enlace::Estado::Listo, tarjeta);
	Seguimiento::Rastreador rastreador;
	Enlace::Resultado resultado;
	while (canal->esperar(50, padre)) {
		canal->latir();
		Enlace::Cuadro cuadro;
		if (!canal->tomar(cuadro))
			continue;
		const Guion guion = leerGuion(cuadro.datos);
		if (guion.orden == Guion::Morir)
			return 1;
		if (guion.orden == Guion::Colgarse)
			Sleep(INFINITE);
		resultado.personas = rastreador.actualizar(guion.personas, cuadro.marca);
		resultado.marca = cuadro.marca;
		++resultado.numero;
		canal->publicar(resultado);
	}
	return 0;
}
