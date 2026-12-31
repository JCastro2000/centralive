#pragma once

#include <QProcess>

// Los programas que lanzan las pruebas no abren consola.
inline void sinVentana(QProcess &proceso)
{
	// CREATE_NO_WINDOW
	proceso.setCreateProcessArgumentsModifier(
		[](QProcess::CreateProcessArguments *argumentos) { argumentos->flags |= 0x08000000; });
}
