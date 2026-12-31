#pragma once

// Escucha la mezcla que sale del motor, sin que suene en ningún parlante.

#include <obs.h>

#include <QMutex>

#include <algorithm>
#include <cmath>
#include <deque>

struct Oido {
	QMutex mutex;
	std::deque<float> muestras;

	static void recibir(void *param, size_t, struct audio_data *datos)
	{
		auto *oido = static_cast<Oido *>(param);
		const float *canal = reinterpret_cast<const float *>(datos->data[0]);
		QMutexLocker bloqueo(&oido->mutex);
		oido->muestras.insert(oido->muestras.end(), canal, canal + datos->frames);
		while (oido->muestras.size() > 48000)
			oido->muestras.pop_front();
	}

	// Amplitud de una frecuencia en el último cuarto de segundo (Goertzel).
	double tono(double frecuencia)
	{
		QMutexLocker bloqueo(&mutex);
		constexpr size_t n = 12000;
		if (muestras.size() < n)
			return 0;
		const double k = 2.0 * std::cos(2.0 * 3.14159265358979 * frecuencia / 48000.0);
		double s1 = 0, s2 = 0;
		for (size_t i = muestras.size() - n; i < muestras.size(); ++i) {
			const double s = muestras[i] + k * s1 - s2;
			s2 = s1;
			s1 = s;
		}
		return 2.0 * std::sqrt(std::max(0.0, s1 * s1 + s2 * s2 - k * s1 * s2)) / n;
	}
};

