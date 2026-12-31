#pragma once

#include "seguimiento.h"

#include <cstring>

// Lo que el ayudante de pruebas lee de la primera fila de un cuadro inventado.
struct Guion {
	enum Orden : uchar { Ver, Morir, Colgarse };
	Orden orden = Ver;
	// El color de cada una va en «id»: de 0 a 7.
	QList<Seguimiento::Persona> personas;
};

inline Seguimiento::Firma ropa(int color)
{
	Seguimiento::Firma f{};
	f[size_t(color) % 8] = 1;
	return f;
}

inline void escribirGuion(uchar *fila, const Guion &g)
{
	fila[0] = g.orden;
	fila[1] = uchar(g.personas.size());
	uchar *d = fila + 2;
	for (const Seguimiento::Persona &p : g.personas) {
		const float v[] = {float(p.caja.x()), float(p.caja.y()), float(p.caja.width()), float(p.caja.height()),
						   float(p.id)};
		std::memcpy(d, v, sizeof(v));
		d += sizeof(v);
	}
}

inline Guion leerGuion(const uchar *fila)
{
	Guion g;
	g.orden = Guion::Orden(fila[0]);
	const uchar *d = fila + 2;
	for (int i = 0; i < fila[1] && i < 16; ++i) {
		float v[5];
		std::memcpy(v, d, sizeof(v));
		d += sizeof(v);
		g.personas.append({0, QRectF(v[0], v[1], v[2], v[3]), 0.9f, ropa(int(v[4]))});
	}
	return g;
}
