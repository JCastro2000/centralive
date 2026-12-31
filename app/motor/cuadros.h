#pragma once

#include <obs.h>

#include <QImage>
#include <QMutex>

// Cuadros reducidos de una fuente, para analizarlos fuera del programa. Se dibujan en el
// hilo de gráficos y se recogen un cuadro después: nadie espera a la tarjeta gráfica.
class CapturaCuadros {
public:
	static constexpr int ancho = 416;
	static constexpr int alto = 234;

	CapturaCuadros();
	~CapturaCuadros();
	CapturaCuadros(const CapturaCuadros &) = delete;
	CapturaCuadros &operator=(const CapturaCuadros &) = delete;

	// Nulo para soltarla. Toma su propia referencia.
	void ponerFuente(obs_source_t *fuente);
	// Que se capture un cuadro en cuanto se dibuje el siguiente.
	void pedir();
	// El último capturado, si no se ha recogido ya (BGRA).
	bool tomar(QImage &imagen);

private:
	static void dibujar(void *param, uint32_t cx, uint32_t cy);
	void capturar();

	QMutex mutex_;
	obs_source_t *fuente_ = nullptr;
	bool pedido_ = false;
	bool listo_ = false;
	QImage imagen_;
	// Solo del hilo de gráficos.
	gs_texrender_t *lienzo_ = nullptr;
	gs_stagesurf_t *copia_ = nullptr;
	bool pendiente_ = false;
};
