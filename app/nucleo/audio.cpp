#include "audio.h"

#include <algorithm>
#include <cmath>

double aDb(double amplitud)
{
	return amplitud <= 0 ? silencioDb : std::max(silencioDb, 20.0 * std::log10(amplitud));
}

double deDb(double db)
{
	return db <= silencioDb ? 0.0 : std::pow(10.0, db / 20.0);
}

void Vigilancia::reiniciar(qint64 ahora)
{
	ultima_ = ahora;
	reiniciada_ = -1;
	llegada_ = ahora;
	conAlgo_ = ahora;
	visto_ = false;
	avisar_ = false;
	motivo_ = Motivo::Bien;
}

bool Vigilancia::mirar(qint64 ahora, const Muestra &m)
{
	if (m.presente && m.llego && aDb(m.pico) >= umbralDb_) {
		reiniciar(ahora);
		visto_ = true;
		return false;
	}
	if (m.llego) {
		llegada_ = ahora;
		if (m.pico > 0)
			conAlgo_ = ahora;
	}
	if (ahora - ultima_ < tiempos_.sinSenalMs)
		return false;
	motivo_ = !m.presente                             ? Motivo::Ausente
			  : ahora - llegada_ >= tiempos_.sinSenalMs ? Motivo::Muda
			  : ahora - conAlgo_ >= tiempos_.sinSenalMs ? Motivo::Ceros
														: Motivo::Baja;
	const bool primera = reiniciada_ < 0;
	if (!primera && !avisar_ && ahora - reiniciada_ >= tiempos_.esperaAvisoMs)
		avisar_ = true;
	// Si el audio llega, solo que muy bajo, reabrir otra vez no ayuda y puede cortar el
	// comienzo de una frase.
	if (primera || (avisar_ && motivo_ != Motivo::Baja && ahora - reiniciada_ >= tiempos_.reintentoMs)) {
		reiniciada_ = ahora;
		return true;
	}
	return false;
}
