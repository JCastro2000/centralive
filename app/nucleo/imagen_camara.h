#pragma once

#include <QtGlobal>

// Si de una cámara llega imagen de verdad: cuadros que cambian y que no son negros.
// Se le dan muestras de vez en cuando; una cámara real nunca repite dos cuadros iguales
// durante segundos, por el ruido del sensor.
class ImagenCamara {
public:
	enum class Estado { Comprobando, Bien, Sin, Congelada, Negro };
	static constexpr int congeladaMs = 6000;

	// «hay» es falso si la fuente no tiene ni tamaño. «huella» identifica el cuadro.
	void muestra(qint64 ms, bool hay, quint64 huella, int lumaMedia, int lumaMaxima);
	Estado estado() const { return estado_; }

private:
	Estado estado_ = Estado::Comprobando;
	quint64 huella_ = 0;
	qint64 desde_ = -1;     // Desde cuándo se ve lo mismo.
	qint64 primera_ = -1;
	bool cambio_ = false;   // Se ha visto moverse alguna vez.
};
