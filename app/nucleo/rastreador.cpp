#include "rastreador.h"

#include <algorithm>
#include <cmath>

namespace Seguimiento {

QList<Persona> Rastreador::actualizar(const QList<Persona> &detectadas, qint64 ahora)
{
	pistas_.removeIf([ahora](const Pista &p) { return ahora - p.visto > olvidoMs; });

	struct Pareja {
		double coste;
		int pista, deteccion;
	};
	QList<Pareja> parejas;
	for (int i = 0; i < pistas_.size(); ++i) {
		const Pista &t = pistas_[i];
		const double s = double(ahora - t.visto) / 1000;
		const QPointF esperado = t.persona.caja.center() + t.velocidad * std::min(s, 0.5);
		for (int j = 0; j < detectadas.size(); ++j) {
			const QRectF &c = detectadas[j].caja;
			const double lejos = std::hypot(esperado.x() - c.center().x(), esperado.y() - c.center().y());
			const double ancho = std::max(c.width(), 1e-3), antes = std::max(t.persona.caja.width(), 1e-3);
			const double tamano = std::min(ancho, antes) / std::max(ancho, antes);
			if (lejos > 0.2 + 0.2 * s || tamano < 0.4)
				continue;
			const double color = parecido(t.persona.firma, detectadas[j].firma);
			parejas.append({lejos * 2 + (1 - tamano) * 0.5 + (1 - color), i, j});
		}
	}
	std::ranges::sort(parejas, {}, &Pareja::coste);

	QList<Persona> salida = detectadas;
	QList<bool> pistaUsada(pistas_.size(), false), hecha(detectadas.size(), false);
	for (const Pareja &p : parejas) {
		if (pistaUsada[p.pista] || hecha[p.deteccion])
			continue;
		pistaUsada[p.pista] = hecha[p.deteccion] = true;
		Pista &t = pistas_[p.pista];
		Persona &d = salida[p.deteccion];
		d.id = t.persona.id;
		const double s = double(ahora - t.visto) / 1000;
		if (s > 0)
			t.velocidad = t.velocidad * 0.6 + (d.caja.center() - t.persona.caja.center()) / s * 0.4;
		// El color se va actualizando despacio para que un cruce no lo cambie de golpe.
		Firma firma = t.persona.firma;
		for (size_t k = 0; k < firma.size(); ++k)
			firma[k] = firma[k] * 0.8f + d.firma[k] * 0.2f;
		t.persona = d;
		t.persona.firma = firma;
		t.visto = ahora;
	}
	for (int j = 0; j < salida.size(); ++j)
		if (!hecha[j]) {
			salida[j].id = ++ultimo_;
			pistas_.append({salida[j], {}, ahora});
		}
	return salida;
}

Firma firmaDe(const uchar *bgra, int ancho, int alto, int paso, const QRectF &caja)
{
	Firma firma{};
	const int x0 = std::clamp(int((caja.left() + caja.width() * 0.3) * ancho), 0, ancho);
	const int x1 = std::clamp(int((caja.left() + caja.width() * 0.7) * ancho), 0, ancho);
	const int y0 = std::clamp(int((caja.top() + caja.height() * 0.25) * alto), 0, alto);
	const int y1 = std::clamp(int((caja.top() + caja.height() * 0.55) * alto), 0, alto);
	int total = 0;
	for (int y = y0; y < y1; y += 2) {
		const uchar *fila = bgra + qsizetype(y) * paso;
		for (int x = x0; x < x1; x += 2) {
			const int b = fila[x * 4], g = fila[x * 4 + 1], r = fila[x * 4 + 2];
			const int alta = std::max({r, g, b}), baja = std::min({r, g, b});
			const int d = alta - baja;
			// Casi sin color: cuenta la claridad.
			if (alta < 40 || d * 4 < alta) {
				firma[8 + std::min(alta / 64, 3)] += 1;
			} else {
				double tono = alta == r ? double(g - b) / d : alta == g ? 2 + double(b - r) / d : 4 + double(r - g) / d;
				if (tono < 0)
					tono += 6;
				// Repartido entre los dos tonos vecinos: un cambio de luz no salta de casilla.
				const double sitio = tono * 8 / 6;
				const int i = int(sitio) % 8;
				const float resto = float(sitio - int(sitio));
				firma[i] += 1 - resto;
				firma[(i + 1) % 8] += resto;
			}
			++total;
		}
	}
	if (total)
		for (float &v : firma)
			v /= float(total);
	return firma;
}

} // namespace Seguimiento
