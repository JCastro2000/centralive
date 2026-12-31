#include "lienzo.h"

#include "encajar.h"

#include <QtMath>

#include <algorithm>
#include <cmath>

namespace {

QPointF centroDe(const QRect &r)
{
	return {r.x() + r.width() / 2.0, r.y() + r.height() / 2.0};
}

QPointF girar(const QPointF &p, int grados)
{
	// Los giros rectos, exactos.
	const int g = ((grados % 360) + 360) % 360;
	if (g % 90 == 0) {
		const QPointF rectos[]{p, {-p.y(), p.x()}, -p, {p.y(), -p.x()}};
		return rectos[g / 90];
	}
	const double s = std::sin(qDegreesToRadians(double(g)));
	const double c = std::cos(qDegreesToRadians(double(g)));
	return {p.x() * c - p.y() * s, p.x() * s + p.y() * c};
}

QRect centrada(const QPointF &centro, double ancho, double alto)
{
	const int w = std::max(1, qRound(ancho));
	const int h = std::max(1, qRound(alto));
	return {qRound(centro.x() - w / 2.0), qRound(centro.y() - h / 2.0), w, h};
}

} // namespace

QSize trasRecorte(const QSize &fuente, const QMargins &recorte)
{
	return {std::max(1, fuente.width() - recorte.left() - recorte.right()),
			std::max(1, fuente.height() - recorte.top() - recorte.bottom())};
}

QRect cajaVisible(const QRect &rectangulo, const QSize &contenido, bool estirar)
{
	const QRect dentro = estirar ? QRect() : encajar(contenido, rectangulo.size());
	return dentro.isEmpty() ? rectangulo : dentro.translated(rectangulo.topLeft());
}

QRect cubrir(const QSize &contenido, const QSize &lienzo)
{
	if (contenido.isEmpty() || lienzo.isEmpty())
		return {{0, 0}, lienzo};
	const double escala = std::max(double(lienzo.width()) / contenido.width(),
								   double(lienzo.height()) / contenido.height());
	return centrada({lienzo.width() / 2.0, lienzo.height() / 2.0}, contenido.width() * escala,
					contenido.height() * escala);
}

QPointF aLocal(const QRect &caja, int giro, const QPointF &punto)
{
	return girar(punto - centroDe(caja), -giro);
}

QPointF aLienzo(const QRect &caja, int giro, const QPointF &local)
{
	return centroDe(caja) + girar(local, giro);
}

bool contiene(const QRect &caja, int giro, const QPointF &punto)
{
	const QPointF p = aLocal(caja, giro, punto);
	return std::abs(p.x()) <= caja.width() / 2.0 && std::abs(p.y()) <= caja.height() / 2.0;
}

QRect envolvente(const QRect &caja, int giro)
{
	if (giro % 180 == 0)
		return caja;
	const double seno = std::abs(std::sin(qDegreesToRadians(double(giro))));
	const double coseno = std::abs(std::cos(qDegreesToRadians(double(giro))));
	return centrada(centroDe(caja), caja.width() * coseno + caja.height() * seno,
					caja.width() * seno + caja.height() * coseno);
}

QRect escalar(const QRect &caja, int giro, int lados, const QPointF &delta, bool libre)
{
	const QPointF d = girar(delta, -giro);
	const int sx = lados & Derecho ? 1 : lados & Izquierdo ? -1 : 0;
	const int sy = lados & Inferior ? 1 : lados & Superior ? -1 : 0;
	const double w = caja.width();
	const double h = caja.height();
	double nw = std::max<double>(ladoMinimo, w + sx * d.x());
	double nh = std::max<double>(ladoMinimo, h + sy * d.y());
	if (!libre && (sx || sy)) {
		// En una esquina manda el lado que más se movió.
		const bool porAncho = sx && (!sy || std::abs(nw / w - 1) >= std::abs(nh / h - 1));
		const double factor = std::max(porAncho ? nw / w : nh / h, ladoMinimo / std::min(w, h));
		nw = w * factor;
		nh = h * factor;
	}
	const QPointF corrido(sx * (nw - w) / 2, sy * (nh - h) / 2);
	return centrada(centroDe(caja) + girar(corrido, giro), nw, nh);
}

Recortado recortar(const QRect &caja, const QMargins &recorte, const QSize &fuente, int giro,
				   bool volteoHorizontal, bool volteoVertical, int lados, const QPointF &delta)
{
	const QSize queda = trasRecorte(fuente, recorte);
	const double escalaX = double(caja.width()) / queda.width();
	const double escalaY = double(caja.height()) / queda.height();
	const QPointF d = girar(delta, -giro);

	// Lado visible y lado de la fuente: con volteo son los contrarios.
	int cortes[4]{recorte.left(), recorte.top(), recorte.right(), recorte.bottom()};
	double corrido[2]{0, 0};
	double tamano[2]{double(caja.width()), double(caja.height())};
	const auto lado = [&](int visible, int eje, int sentido, double movido, double escala, int sobra,
						  bool volteado) {
		if (!(lados & visible))
			return;
		const int i = visible == Izquierdo ? 0 : visible == Superior ? 1 : visible == Derecho ? 2 : 3;
		const int enFuente = volteado ? (i + 2) % 4 : i;
		// Positivo es hacia dentro.
		const int pedido = qRound(-sentido * movido / escala);
		const int minimo = std::max(1, int(std::ceil(ladoMinimo / escala)));
		const int cuanto = std::clamp(pedido, -cortes[enFuente], std::max(0, sobra - minimo));
		cortes[enFuente] += cuanto;
		tamano[eje] -= cuanto * escala;
		corrido[eje] -= sentido * cuanto * escala / 2;
	};
	lado(Izquierdo, 0, -1, d.x(), escalaX, queda.width(), volteoHorizontal);
	lado(Derecho, 0, 1, d.x(), escalaX, queda.width(), volteoHorizontal);
	lado(Superior, 1, -1, d.y(), escalaY, queda.height(), volteoVertical);
	lado(Inferior, 1, 1, d.y(), escalaY, queda.height(), volteoVertical);

	return {centrada(centroDe(caja) + girar({corrido[0], corrido[1]}, giro), tamano[0], tamano[1]),
			QMargins(cortes[0], cortes[1], cortes[2], cortes[3])};
}

Guias guiasDe(const QList<QRect> &otras, const QSize &lienzo)
{
	Guias g{{0, lienzo.width() / 2, lienzo.width()}, {0, lienzo.height() / 2, lienzo.height()}};
	for (const QRect &r : otras) {
		g.verticales << r.x() << r.x() + r.width() / 2 << r.x() + r.width();
		g.horizontales << r.y() << r.y() + r.height() / 2 << r.y() + r.height();
	}
	return g;
}

namespace {

// La menor corrección que lleva alguno de «puntos» a alguna de «lineas».
int cercana(const QList<double> &puntos, const QList<int> &lineas, int tolerancia, QList<int> *pegada)
{
	double mejor = tolerancia + 1;
	int linea = 0;
	for (const double punto : puntos) {
		for (const int l : lineas) {
			if (std::abs(l - punto) < std::abs(mejor)) {
				mejor = l - punto;
				linea = l;
			}
		}
	}
	if (tolerancia <= 0 || std::abs(mejor) > tolerancia)
		return 0;
	if (pegada)
		pegada->append(linea);
	return qRound(mejor);
}

} // namespace

Iman imanar(const QRect &movida, const Guias &guias, int tolerancia)
{
	Iman iman;
	const double x = movida.x(), y = movida.y(), w = movida.width(), h = movida.height();
	iman.correccion.setX(
		cercana({x, x + w / 2, x + w}, guias.verticales, tolerancia, &iman.pegadas.verticales));
	iman.correccion.setY(
		cercana({y, y + h / 2, y + h}, guias.horizontales, tolerancia, &iman.pegadas.horizontales));
	return iman;
}

QPointF imanarAsa(const QRect &caja, int lados, const QPointF &delta, const Guias &guias, int tolerancia,
				  Guias *pegadas)
{
	QPointF d = delta;
	if (lados & (Izquierdo | Derecho)) {
		const double borde = (lados & Izquierdo ? caja.x() : caja.x() + caja.width()) + d.x();
		d.rx() += cercana({borde}, guias.verticales, tolerancia, pegadas ? &pegadas->verticales : nullptr);
	}
	if (lados & (Superior | Inferior)) {
		const double borde = (lados & Superior ? caja.y() : caja.y() + caja.height()) + d.y();
		d.ry() += cercana({borde}, guias.horizontales, tolerancia, pegadas ? &pegadas->horizontales : nullptr);
	}
	return d;
}
