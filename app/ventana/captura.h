#pragma once

// Imagen de una ventana propia, incluido lo que dibuja Direct3D. No mira el resto de
// la pantalla. Solo la usan la opción --captura y las pruebas.

#include <QImage>
#include <QWidget>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

inline QImage imagenDeVentana(QWidget *ventana)
{
	const HWND hwnd = reinterpret_cast<HWND>(ventana->winId());
	RECT todo = {};
	GetWindowRect(hwnd, &todo);
	const int ancho = todo.right - todo.left;
	const int alto = todo.bottom - todo.top;
	const HDC pantalla = GetDC(nullptr);
	const HDC memoria = CreateCompatibleDC(pantalla);
	const HBITMAP mapa = CreateCompatibleBitmap(pantalla, ancho, alto);
	const HGDIOBJ antes = SelectObject(memoria, mapa);
	const bool bien = PrintWindow(hwnd, memoria, 2 /* PW_RENDERFULLCONTENT */);
	SelectObject(memoria, antes);
	const QImage imagen = QImage::fromHBITMAP(mapa);
	DeleteObject(mapa);
	DeleteDC(memoria);
	ReleaseDC(nullptr, pantalla);
	if (!bien)
		return {};

	POINT origen = {0, 0};
	ClientToScreen(hwnd, &origen);
	RECT cliente = {};
	GetClientRect(hwnd, &cliente);
	return imagen.copy(origen.x - todo.left, origen.y - todo.top, cliente.right, cliente.bottom);
}
