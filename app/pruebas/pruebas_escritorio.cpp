// Comprueba, sin crear ventanas, que se distingue el escritorio del usuario de uno
// aparte. «pruebas_escritorio visible» o «pruebas_escritorio aparte».

#include "escritorio.h"

#include <cstdio>
#include <cstring>

int main(int argc, char **argv)
{
	const bool visible = enEscritorioVisible();
	std::printf("escritorio %s\n", visible ? "visible" : "aparte");
	if (argc < 2)
		return 0;
	return visible == (std::strcmp(argv[1], "visible") == 0) ? 0 : 1;
}
