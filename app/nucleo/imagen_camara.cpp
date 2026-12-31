#include "imagen_camara.h"

void ImagenCamara::muestra(qint64 ms, bool hay, quint64 huella, int lumaMedia, int lumaMaxima)
{
	if (primera_ < 0)
		primera_ = ms;
	if (!hay) {
		// Recién abierta, una cámara tarda en dar el primer cuadro.
		estado_ = ms - primera_ < congeladaMs ? Estado::Comprobando : Estado::Sin;
		desde_ = -1;
		cambio_ = false;
		return;
	}
	if (desde_ < 0) {
		huella_ = huella;
		desde_ = ms;
	} else if (huella != huella_) {
		huella_ = huella;
		desde_ = ms;
		cambio_ = true;
	}
	const bool negro = lumaMedia < 8 && lumaMaxima < 48;
	if (negro)
		estado_ = Estado::Negro;
	else if (ms - desde_ >= congeladaMs)
		estado_ = Estado::Congelada;
	else
		estado_ = cambio_ ? Estado::Bien : Estado::Comprobando;
}
