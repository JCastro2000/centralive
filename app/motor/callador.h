#pragma once

#include <obs.h>
#include <util/platform.h>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

// Deja en cero una fuente que sale del aire justo al acabar su rampa, desde un hilo propio.
// OBS aplica el volumen al audio que se oirá a partir del momento en que se pide, también al
// que ya estaba guardado. Si se pide tarde (la ventana ocupada) y la imagen va atrasada,
// OBS vuelve a sacar la fuente entera al terminar el sonido del cambio.
class Callador {
public:
	~Callador()
	{
		{
			std::lock_guard<std::mutex> l(mutex_);
			cerrar_ = true;
		}
		aviso_.notify_all();
		if (hilo_.joinable())
			hilo_.join();
	}

	void callar(obs_source_t *fuente, int enMs)
	{
		{
			std::lock_guard<std::mutex> l(mutex_);
			borrar(fuente);
			pendientes_.push_back({fuente, os_gettime_ns() + uint64_t(enMs) * 1000000, false});
			if (!hilo_.joinable())
				hilo_ = std::thread([this] { atender(); });
		}
		aviso_.notify_all();
	}

	// Vuelve al aire, o ya se pausó: se olvida. Hay que llamarlo antes de soltar la fuente.
	void olvidar(obs_source_t *fuente)
	{
		std::lock_guard<std::mutex> l(mutex_);
		borrar(fuente);
	}

	// El volumen que pide el programa, que no puede deshacer un silencio ya puesto.
	void poner(obs_source_t *fuente, float volumen)
	{
		std::lock_guard<std::mutex> l(mutex_);
		for (const Pendiente &p : pendientes_)
			if (p.fuente == fuente && p.hecho)
				return;
		obs_source_set_volume(fuente, volumen);
	}

private:
	struct Pendiente {
		obs_source_t *fuente;
		uint64_t cuando;
		bool hecho;
	};

	void borrar(obs_source_t *fuente)
	{
		std::erase_if(pendientes_, [fuente](const Pendiente &p) { return p.fuente == fuente; });
	}

	void atender()
	{
		std::unique_lock<std::mutex> l(mutex_);
		while (!cerrar_) {
			const uint64_t ahora = os_gettime_ns();
			uint64_t siguiente = 0;
			for (Pendiente &p : pendientes_) {
				if (p.hecho)
					continue;
				if (p.cuando <= ahora) {
					obs_source_set_volume(p.fuente, 0);
					p.hecho = true;
				} else if (!siguiente || p.cuando < siguiente) {
					siguiente = p.cuando;
				}
			}
			if (siguiente)
				aviso_.wait_for(l, std::chrono::nanoseconds(siguiente - ahora));
			else
				aviso_.wait(l);
		}
	}

	std::mutex mutex_;
	std::condition_variable aviso_;
	std::vector<Pendiente> pendientes_;
	std::thread hilo_;
	bool cerrar_ = false;
};
