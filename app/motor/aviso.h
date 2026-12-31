#pragma once

#include <QImage>
#include <QMutex>
#include <QPoint>

#include <graphics/graphics.h>

#include <cstdint>

// Una imagen que se dibuja encima de lo que se ve en las pantallas de la sala, con
// entrada y salida suaves. No es una fuente ni entra en ningún lienzo: por eso no puede
// llegar a YouTube, a la grabación ni a las capturas.
class AvisoEnSala {
public:
	static constexpr int suaveMs = 350;

	// «donde» en coordenadas de 1920x1080. Si ya estaba puesto, solo cambia la imagen.
	void poner(const QImage &imagen, const QPoint &donde);
	void quitar();
	bool puesto() const;
	// En el hilo de gráficos, con la proyección de 1920x1080.
	void dibujar();
	// Con el contexto de gráficos, antes de apagar.
	void soltar();

private:
	double opacidad() const; // Con «mutex_» tomado.

	mutable QMutex mutex_;
	QImage imagen_;
	QPoint donde_;
	bool puesto_ = false;
	uint64_t cambio_ = 0; // Cuándo empezó a entrar o a salir.
	double desde_ = 0;    // La opacidad que tenía entonces.
	bool nueva_ = false;
	// Solo del hilo de gráficos.
	gs_texture_t *textura_ = nullptr;
	int pintada_ = -1; // La opacidad que lleva la textura, de 0 a 255.
};
