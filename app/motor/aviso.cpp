#include "aviso.h"

#include <obs.h>
#include <util/platform.h>

#include <algorithm>

void AvisoEnSala::poner(const QImage &imagen, const QPoint &donde)
{
	QMutexLocker bloqueo(&mutex_);
	if (!puesto_) {
		desde_ = opacidad();
		cambio_ = os_gettime_ns();
		puesto_ = true;
	}
	imagen_ = imagen.convertToFormat(QImage::Format_ARGB32_Premultiplied);
	donde_ = donde;
	nueva_ = true;
}

void AvisoEnSala::quitar()
{
	QMutexLocker bloqueo(&mutex_);
	if (!puesto_)
		return;
	desde_ = opacidad();
	cambio_ = os_gettime_ns();
	puesto_ = false;
}

bool AvisoEnSala::puesto() const
{
	QMutexLocker bloqueo(&mutex_);
	return puesto_;
}

double AvisoEnSala::opacidad() const
{
	const double paso = double(os_gettime_ns() - cambio_) / (suaveMs * 1e6);
	return std::clamp(puesto_ ? desde_ + paso : desde_ - paso, 0.0, 1.0);
}

void AvisoEnSala::dibujar()
{
	QMutexLocker bloqueo(&mutex_);
	const int ahora = int(opacidad() * 255 + 0.5);
	if (ahora == 0 || imagen_.isNull()) {
		// Fuera de la pantalla no se guarda: es el dato de una persona.
		if (!puesto_ && !imagen_.isNull()) {
			imagen_ = {};
			soltar();
		}
		return;
	}
	if (textura_ && (int(gs_texture_get_width(textura_)) != imagen_.width() ||
					 int(gs_texture_get_height(textura_)) != imagen_.height()))
		soltar();
	if (!textura_)
		textura_ = gs_texture_create(uint32_t(imagen_.width()), uint32_t(imagen_.height()), GS_BGRA, 1, nullptr,
									 GS_DYNAMIC);
	if (!textura_)
		return;
	if (nueva_ || pintada_ != ahora) {
		// Con el alfa ya multiplicado, apagarlo es escalar los cuatro canales.
		QImage apagada = imagen_;
		if (ahora < 255)
			for (int y = 0; y < apagada.height(); ++y) {
				uchar *p = apagada.scanLine(y);
				for (int x = 0; x < apagada.width() * 4; ++x)
					p[x] = uchar(p[x] * ahora / 255);
			}
		gs_texture_set_image(textura_, apagada.constBits(), uint32_t(apagada.bytesPerLine()), false);
		nueva_ = false;
		pintada_ = ahora;
	}
	gs_effect_t *efecto = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	gs_effect_set_texture(gs_effect_get_param_by_name(efecto, "image"), textura_);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	gs_matrix_push();
	gs_matrix_translate3f(float(donde_.x()), float(donde_.y()), 0.0f);
	while (gs_effect_loop(efecto, "Draw"))
		gs_draw_sprite(textura_, 0, 0, 0);
	gs_matrix_pop();
	gs_blend_state_pop();
}

void AvisoEnSala::soltar()
{
	gs_texture_destroy(textura_);
	textura_ = nullptr;
	pintada_ = -1;
}
