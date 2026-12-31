#pragma once

#include <obs.h>

#include <QColor>
#include <QJsonObject>
#include <QSet>
#include <QWidget>

#include <functional>

class QFormLayout;

// Dibuja las opciones que declara libobs (obs_properties) para fuentes, filtros y
// codificadores. No usa shared/properties-view de OBS: ese depende de la interfaz de
// OBS y de sus traducciones.
class EditorPropiedades : public QWidget {
public:
	// Se queda con «propiedades» (las destruye) y con una referencia propia a «datos».
	EditorPropiedades(obs_properties_t *propiedades, obs_data_t *datos, const QSet<QString> &ocultas = {},
					  QWidget *parent = nullptr);
	~EditorPropiedades() override;

	// Se llama con cada cambio del usuario.
	std::function<void()> alCambiar;
	// Para elegir colores sin diálogo del sistema en las pruebas.
	std::function<QColor(const QColor &)> elegirColor;

	// Solo lo puesto, sin los valores predeterminados.
	QJsonObject ajustes() const;
	// Deja activas únicamente esas opciones.
	void soloActivas(const QSet<QString> &nombres);

private:
	void armar();
	void agregar(QFormLayout *forma, obs_property_t *propiedad);
	void cambiado(obs_property_t *propiedad);

	obs_properties_t *propiedades_;
	obs_data_t *datos_;
	QSet<QString> ocultas_;
	QSet<QString> activas_;
	bool soloAlgunas_ = false;
	QWidget *contenido_ = nullptr;
};

// Los ajustes guardados encima de los predeterminados. Referencia nueva.
obs_data_t *datosDe(obs_data_t *predeterminados, const QJsonObject &guardados);
