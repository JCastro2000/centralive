#pragma once

// Si se puede cerrar a la fuerza un PowerPoint que arrancó la conversión. PowerPoint
// tiene una sola instancia: la persona puede haber abierto algo suyo en ella.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

inline bool tieneVentanaVisible(DWORD proceso)
{
	struct Busqueda {
		DWORD proceso;
		bool hay;
	} b{proceso, false};
	EnumWindows(
		[](HWND ventana, LPARAM dato) -> BOOL {
			auto *b = reinterpret_cast<Busqueda *>(dato);
			DWORD de = 0;
			GetWindowThreadProcessId(ventana, &de);
			if (de == b->proceso && IsWindowVisible(ventana))
				b->hay = true;
			return !b->hay;
		},
		reinterpret_cast<LPARAM>(&b));
	return b.hay;
}

// «presentaciones» es cuántas dice tener abiertas, o -1 si no contesta.
inline bool sePuedeCerrar(bool ventanaVisible, int presentaciones)
{
	return !ventanaVisible && presentaciones <= 1;
}
