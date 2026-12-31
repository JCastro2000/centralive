#include "cuadros.h"

#include <graphics/graphics.h>
#include <graphics/vec4.h>

#include <algorithm>
#include <cstring>
#include <utility>

CapturaCuadros::CapturaCuadros()
{
	// Sin motor (en pruebas de la ventana) no hay nada que capturar.
	if (obs_initialized())
		obs_add_main_render_callback(dibujar, this);
}

CapturaCuadros::~CapturaCuadros()
{
	if (!obs_initialized())
		return;
	obs_remove_main_render_callback(dibujar, this);
	ponerFuente(nullptr);
	obs_enter_graphics();
	gs_texrender_destroy(lienzo_);
	gs_stagesurface_destroy(copia_);
	obs_leave_graphics();
}

void CapturaCuadros::ponerFuente(obs_source_t *fuente)
{
	{
		QMutexLocker bloqueo(&mutex_);
		if (fuente == fuente_)
			return;
	}
	fuente = fuente ? obs_source_get_ref(fuente) : nullptr;
	if (fuente)
		obs_source_inc_showing(fuente);
	obs_source_t *antes;
	{
		QMutexLocker bloqueo(&mutex_);
		antes = std::exchange(fuente_, fuente);
		listo_ = false;
	}
	if (antes) {
		obs_source_dec_showing(antes);
		obs_source_release(antes);
	}
}

void CapturaCuadros::pedir()
{
	QMutexLocker bloqueo(&mutex_);
	pedido_ = true;
}

bool CapturaCuadros::tomar(QImage &imagen)
{
	QMutexLocker bloqueo(&mutex_);
	if (!listo_)
		return false;
	listo_ = false;
	imagen = imagen_;
	return true;
}

void CapturaCuadros::dibujar(void *param, uint32_t, uint32_t)
{
	static_cast<CapturaCuadros *>(param)->capturar();
}

void CapturaCuadros::capturar()
{
	QMutexLocker bloqueo(&mutex_);
	if (pendiente_) {
		pendiente_ = false;
		uint8_t *datos = nullptr;
		uint32_t paso = 0;
		if (gs_stagesurface_map(copia_, &datos, &paso)) {
			QImage imagen(ancho, alto, QImage::Format_ARGB32);
			for (int y = 0; y < alto; ++y)
				std::memcpy(imagen.scanLine(y), datos + size_t(y) * paso, ancho * 4);
			gs_stagesurface_unmap(copia_);
			imagen_ = std::move(imagen);
			listo_ = fuente_ != nullptr;
		}
	}
	if (!pedido_ || !fuente_)
		return;
	// Sin imagen (la cámara se desconectó) no se entrega nada.
	const float w = float(obs_source_get_width(fuente_)), h = float(obs_source_get_height(fuente_));
	if (w <= 0 || h <= 0)
		return;
	if (!lienzo_) {
		lienzo_ = gs_texrender_create(GS_BGRA, GS_ZS_NONE);
		copia_ = gs_stagesurface_create(ancho, alto, GS_BGRA);
	}
	gs_texrender_reset(lienzo_);
	if (!gs_texrender_begin(lienzo_, ancho, alto))
		return;
	vec4 negro;
	vec4_zero(&negro);
	gs_clear(GS_CLEAR_COLOR, &negro, 0, 0);
	gs_ortho(0, float(ancho), 0, float(alto), -100, 100);
	const float escala = std::min(ancho / w, alto / h);
	gs_matrix_push();
	gs_matrix_identity();
	gs_matrix_translate3f((ancho - w * escala) / 2, (alto - h * escala) / 2, 0);
	gs_matrix_scale3f(escala, escala, 1);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	obs_source_video_render(fuente_);
	gs_blend_state_pop();
	gs_matrix_pop();
	gs_texrender_end(lienzo_);
	gs_stage_texture(copia_, gs_texrender_get_texture(lienzo_));
	pendiente_ = true;
	pedido_ = false;
}
