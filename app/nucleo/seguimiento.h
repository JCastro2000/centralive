#pragma once

#include <QJsonObject>
#include <QList>
#include <QPoint>
#include <QPointF>
#include <QRectF>

#include <array>
#include <optional>

// El seguimiento de una persona con la cámara PTZ, sin red ni pantalla: a quién seguir y
// cómo mover la cámara. Todo va por tiempo (milisegundos de un reloj que solo avanza), no
// por cuadro, para que se comporte igual en cualquier PC. Las posiciones en la imagen van
// de 0 a 1, con el origen arriba a la izquierda.
namespace Seguimiento {

// El color de la ropa: ocho tonos para lo que tiene color y cuatro claridades para lo
// gris. Suma 1; todo ceros si no se pudo medir.
using Firma = std::array<float, 12>;
// De 0 (nada en común) a 1 (igual).
double parecido(const Firma &a, const Firma &b);

struct Persona {
	int id = 0; // El mismo mientras no se la pierda de vista.
	QRectF caja;
	float confianza = 0;
	Firma firma{};
};

enum class Perfil { Rostro, Cuerpo };
enum class AlPerder { Quieta, Volver };

struct Ajustes {
	Perfil perfil = Perfil::Rostro;
	double movimiento = 0.7; // 0: rápido; 1: suave.
	double zonaQuieta = 0.45; // 0: angosta; 1: ancha.
	int velocidadMaxima = 12; // De 1 a 24.
	double altura = 0;        // Sube (positivo) o baja dónde queda la persona; hasta ±0,2.
	bool zoomAutomatico = true;
	double esperaPerdidaS = 1.5; // Cuánto se espera antes de darla por perdida.
	AlPerder alPerder = AlPerder::Quieta;
	int posicionAlPerder = -1; // La memoria a la que volver.
	double limiteCaptacion = 0.75; // No se elige sola a nadie con la cabeza más abajo.
	// Hasta dónde puede girar, en las unidades de la cámara. Sin valor: sin límite.
	std::optional<int> limiteIzquierdo, limiteDerecho, limiteArriba, limiteAbajo;
	// Hacia dónde crece la posición que informa la cámara (1 o -1; 0: sin aprender): a la
	// derecha y hacia arriba. Se aprende al moverla y vale para la cámara de «signoIp».
	int signoPan = 0, signoTilt = 0;
	QString signoIp;
	bool usarTarjeta = true; // Analizar con la tarjeta gráfica si se puede.

	bool operator==(const Ajustes &) const = default;
	// La mitad del ancho de la zona quieta, en fracción de la imagen.
	double mediaZona() const;
	QJsonObject aJson() const;
	static Ajustes deJson(const QJsonObject &objeto);
};

// A quién se sigue. Nunca pasa a otra persona por estar cerca: para volver a encontrar a
// la suya se miran la posición, el tamaño, la trayectoria y el color de la ropa.
class Objetivo {
public:
	// El operador elige a quien haya en ese punto de la imagen. Falso si no hay nadie.
	bool elegir(const QPointF &punto, const QList<Persona> &personas, qint64 ahora);
	// La más centrada y grande de las que se pueden captar.
	bool elegirSola(const QList<Persona> &personas, double limiteCaptacion, qint64 ahora);
	void soltar() { *this = Objetivo(); }
	bool hay() const { return hay_; }
	// El número de la elegida; 0 si ahora no se la ve.
	int id() const { return id_; }
	// Los números han vuelto a empezar (el ayudante se reinició).
	void idsReiniciados() { id_ = 0; }
	// La elegida entre lo que se acaba de ver.
	std::optional<Persona> actualizar(const QList<Persona> &personas, qint64 ahora);

private:
	void tomar(const Persona &persona, qint64 ahora);
	double nota(const Persona &persona, qint64 ahora) const;

	bool hay_ = false;
	int id_ = 0;
	Firma firma_{};
	QRectF caja_;
	QPointF velocidad_; // Por segundo.
	qint64 visto_ = 0;
};

// Lo que se le pide a la cámara. «pan»: positivo a la derecha. «tilt»: positivo arriba.
// «zoom»: 1 acercar, -1 alejar.
struct Mando {
	int pan = 0; // De -24 a 24.
	int tilt = 0; // De -20 a 20.
	int zoom = 0;
	int volverA = -1; // Ir a esa posición; se pide una sola vez.
	bool quieta() const { return !pan && !tilt && !zoom; }
	bool operator==(const Mando &) const = default;
};

// Lo que se sabe de la cámara.
struct Camara {
	bool responde = true;
	std::optional<double> zoom; // De 0 (abierto) a 1 (todo acercado).
	std::optional<QPoint> posicion; // Giro e inclinación, en sus unidades.
};

// De dónde está la persona a las velocidades de la cámara.
class Conductor {
public:
	static constexpr int margenMs = 350; // Sin verla, se sigue igual durante esto.

	// «persona» sin valor: no se la ve ahora. Hay que llamarla a menudo (cada 30 a 100 ms).
	Mando avanzar(const std::optional<Persona> &persona, const Ajustes &ajustes, const Camara &camara, qint64 ahora);
	// Parada en seco (pausa, sin video, sin análisis) y se olvida lo que se venía haciendo.
	void detener();
	bool perdida() const { return perdida_; }

private:
	struct Eje {
		bool moviendo = false;
		double velocidad = 0;
		double avanzar(double error, double media, double maxima, double ganancia, double aceleracion, double dt,
					   bool frenar);
	};
	Eje x_, y_;
	std::optional<QPointF> punto_; // Suavizado.
	qint64 antes_ = -1;
	qint64 vista_ = -1;
	bool perdida_ = false;
	bool vuelta_ = false;
	int zoom_ = 0;
	qint64 zoomDesde_ = -1;
};

} // namespace Seguimiento
