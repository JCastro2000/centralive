#pragma once

#include "imagen_camara.h"

#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QTimer>
#include <QUuid>

struct gs_stage_surface;
struct gs_texture_render;
class Motor;
struct obs_source;

// Mira de vez en cuando qué dibuja cada cámara, muy achicada, para saber si llegan
// cuadros nuevos y no solo si la fuente existe. No espera a la tarjeta gráfica.
class VigiaImagen : public QObject {
public:
	VigiaImagen(Motor &motor, std::function<QList<QUuid>()> camaras, QObject *parent = nullptr);
	~VigiaImagen() override;

	// De dónde sale la imagen de cada cámara: una referencia nueva o nulo. Las pruebas
	// ponen fuentes inventadas.
	std::function<obs_source *(const QUuid &)> fuente;

	// Sin valor si todavía no se ha mirado.
	std::optional<ImagenCamara::Estado> estado(const QUuid &entrada) const;
	void mirar(); // Una pasada; se hace sola.
	int cadaMs() const { return reloj_.interval(); }
	void ponerCada(int ms) { reloj_.setInterval(ms); }

private:
	struct Camara {
		gs_texture_render *lienzo = nullptr;
		gs_stage_surface *copia = nullptr;
		bool pendiente = false;
		ImagenCamara imagen;
	};
	static void soltar(Camara &c);

	Motor &motor_;
	std::function<QList<QUuid>()> camaras_;
	QHash<QUuid, Camara> vistas_;
	QElapsedTimer desde_;
	QTimer reloj_;
};
