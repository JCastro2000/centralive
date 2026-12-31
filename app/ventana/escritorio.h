#pragma once

// Las pruebas y las capturas abren ventanas: no pueden hacerlo en el escritorio que
// ve el usuario. Se lanzan en uno aparte con pruebas/lanzador.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cwchar>

// Verdadero si es el escritorio de siempre, o si no se puede saber cuál es.
inline bool enEscritorioVisible()
{
	wchar_t nombre[256] = {};
	DWORD largo = 0;
	if (!GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, nombre, sizeof(nombre),
								   &largo))
		return true;
	return _wcsicmp(nombre, L"Default") == 0;
}
