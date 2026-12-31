#pragma once

// Lo que comparten el programa y «guardian_ptz.exe»: en memoria, nunca en disco.

#include <atomic>

struct MemoriaGuardian {
	struct Ranura {
		char ip[16] = {};
		int puerto = 0;
		int tipo = 0; // EnlacePtz.
	};
	std::atomic<int> peligro = 0; // Se está moviendo o en viaje: hay que parar.
	std::atomic<int> vigente = 0; // Se escribe en la otra y luego se cambia: nunca a medias.
	Ranura ranuras[2];
};
