#include "vigia_imagen.h"

#include "motor.h"

#include <obs.h>

#include <algorithm>

namespace {
constexpr int ancho = 160, alto = 90;
}

VigiaImagen::VigiaImagen(Motor &motor, std::function<QList<QUuid>()> camaras, QObject *parent)
	: QObject(parent), motor_(motor), camaras_(std::move(camaras))
{
	fuente = [this](const QUuid &id) { return motor_.fuenteDe(id); };
	desde_.start();
	reloj_.setInterval(1500);
	connect(&reloj_, &QTimer::timeout, this, [this] { mirar(); });
	reloj_.start();
}

VigiaImagen::~VigiaImagen()
{
	for (Camara &c : vistas_)
		soltar(c);
}

void VigiaImagen::soltar(Camara &c)
{
	obs_enter_graphics();
	gs_texrender_destroy(c.lienzo);
	gs_stagesurface_destroy(c.copia);
	obs_leave_graphics();
	c.lienzo = nullptr;
	c.copia = nullptr;
}

std::optional<ImagenCamara::Estado> VigiaImagen::estado(const QUuid &entrada) const
{
	const auto c = vistas_.constFind(entrada);
	if (c == vistas_.constEnd())
		return std::nullopt;
	return c->imagen.estado();
}

void VigiaImagen::mirar()
{
	const QList<QUuid> hay = camaras_();
	for (auto it = vistas_.begin(); it != vistas_.end();) {
		if (hay.contains(it.key())) {
			++it;
		} else {
			soltar(*it);
			it = vistas_.erase(it);
		}
	}
	for (const QUuid &id : hay) {
		Camara &c = vistas_[id];
		obs_source_t *vista = fuente(id);
		const uint32_t w = vista ? obs_source_get_width(vista) : 0;
		const uint32_t h = vista ? obs_source_get_height(vista) : 0;
		if (!w || !h) {
			c.pendiente = false;
			c.imagen.muestra(desde_.elapsed(), false, 0, 0, 0);
			obs_source_release(vista);
			continue;
		}
		obs_enter_graphics();
		// La copia pedida en la pasada anterior ya está en memoria.
		if (c.pendiente) {
			c.pendiente = false;
			uint8_t *datos = nullptr;
			uint32_t fila = 0;
			if (gs_stagesurface_map(c.copia, &datos, &fila)) {
				quint64 huella = 1469598103934665603ull;
				qint64 suma = 0;
				int maxima = 0;
				for (int y = 0; y < alto; ++y) {
					const uint8_t *p = datos + size_t(y) * fila;
					for (int x = 0; x < ancho; ++x, p += 4) {
						const int luma = (p[2] * 54 + p[1] * 183 + p[0] * 19) >> 8;
						suma += luma;
						maxima = std::max(maxima, luma);
						for (int i = 0; i < 3; ++i)
							huella = (huella ^ p[i]) * 1099511628211ull;
					}
				}
				gs_stagesurface_unmap(c.copia);
				c.imagen.muestra(desde_.elapsed(), true, huella, int(suma / (ancho * alto)), maxima);
			}
		}
		if (!c.lienzo)
			c.lienzo = gs_texrender_create(GS_BGRA, GS_ZS_NONE);
		if (!c.copia)
			c.copia = gs_stagesurface_create(ancho, alto, GS_BGRA);
		gs_texrender_reset(c.lienzo);
		if (gs_texrender_begin(c.lienzo, ancho, alto)) {
			vec4 negro = {0, 0, 0, 1};
			gs_clear(GS_CLEAR_COLOR, &negro, 0, 0);
			gs_ortho(0.0f, float(w), 0.0f, float(h), -100.0f, 100.0f);
			gs_blend_state_push();
			gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
			obs_source_video_render(vista);
			gs_blend_state_pop();
			gs_texrender_end(c.lienzo);
			gs_stage_texture(c.copia, gs_texrender_get_texture(c.lienzo));
			c.pendiente = true;
		}
		obs_leave_graphics();
		obs_source_release(vista);
	}
}
