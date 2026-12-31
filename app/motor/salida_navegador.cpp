// Red de seguridad del navegador. El módulo obs-browser deja un hilo suyo sin unir si el
// proceso sale sin descargarlo (exit, o alguien de fuera que lo manda salir): su propio
// destructor llama entonces a abort y Windows lo anota como fallo (0xc0000409). Esta
// biblioteca se carga después del módulo, así que al salir se le avisa antes que a él: si
// nadie cerró el motor como es debido, termina el proceso ahí.

#include <windows.h>

namespace {

bool armada = true;

} // namespace

// El motor ya se apagó en orden: que la salida siga como siempre.
extern "C" __declspec(dllexport) void desarmarSalidaNavegador()
{
	armada = false;
}

BOOL WINAPI DllMain(HINSTANCE, DWORD porque, LPVOID alSalirElProceso)
{
	if (porque == DLL_PROCESS_DETACH && alSalirElProceso && armada)
		TerminateProcess(GetCurrentProcess(), 1);
	return TRUE;
}
