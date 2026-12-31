#pragma once

#include <QList>
#include <QMargins>
#include <QPointF>
#include <QRect>
#include <QSize>

// Las cuentas del editor de composiciones, en píxeles del lienzo de 1920x1080.
// El giro va en grados, en el sentido del reloj, alrededor del centro.

// Los lados que mueve un asa; las esquinas son dos.
enum Lado { Izquierdo = 1, Superior = 2, Derecho = 4, Inferior = 8 };

inline constexpr int ladoMinimo = 16;

// Lo que queda del contenido tras el recorte, nunca menor que 1x1.
QSize trasRecorte(const QSize &fuente, const QMargins &recorte);
// Donde se ve de verdad el contenido dentro de su rectángulo: entero y sin
// deformar, salvo que se pida estirarlo o no se sepa su tamaño.
QRect cajaVisible(const QRect &rectangulo, const QSize &contenido, bool estirar);
// Cubre todo el lienzo sin deformar; sobresale por dos lados.
QRect cubrir(const QSize &contenido, const QSize &lienzo = {1920, 1080});

// El punto visto desde el centro de la caja y sin su giro, y al revés.
QPointF aLocal(const QRect &caja, int giro, const QPointF &punto);
QPointF aLienzo(const QRect &caja, int giro, const QPointF &local);
bool contiene(const QRect &caja, int giro, const QPointF &punto);
// El rectángulo derecho más pequeño que envuelve a la caja girada.
QRect envolvente(const QRect &caja, int giro);

// Arrastra un asa «delta». Lo de enfrente no se mueve. Sin «libre» conserva la
// proporción.
QRect escalar(const QRect &caja, int giro, int lados, const QPointF &delta, bool libre);

struct Recortado {
	QRect caja;
	QMargins recorte;
};
// Arrastra un borde tapando o destapando contenido: lo que queda no cambia de
// tamaño ni de sitio. «fuente» es el tamaño sin recortar y «recorte» va en sus
// píxeles.
Recortado recortar(const QRect &caja, const QMargins &recorte, const QSize &fuente, int giro,
				   bool volteoHorizontal, bool volteoVertical, int lados, const QPointF &delta);

// Las líneas a las que se pega lo que se arrastra: bordes y centros del lienzo y
// de las otras piezas.
struct Guias {
	QList<int> verticales;
	QList<int> horizontales;
};
Guias guiasDe(const QList<QRect> &otras, const QSize &lienzo = {1920, 1080});

// Cuánto hay que correr «movida» para pegarla a las guías más cercanas, y cuáles
// son. Con «tolerancia» cero o nada cerca no se corre.
struct Iman {
	QPoint correccion;
	Guias pegadas;
};
Iman imanar(const QRect &movida, const Guias &guias, int tolerancia);
// Lo mismo para los bordes que mueve un asa de una caja sin girar.
QPointF imanarAsa(const QRect &caja, int lados, const QPointF &delta, const Guias &guias, int tolerancia,
				  Guias *pegadas = nullptr);
