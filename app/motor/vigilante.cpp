// vigilante <proceso> <carpeta>
//
// Ayudante dormido del programa. No se conecta a él ni lo depura: espera a que el programa
// le avise de que falló, escribe en la carpeta un volcado pequeño y la pila (guarda los
// tres últimos) y avisa de que terminó. Si el programa acaba sin avisar, sale. No envía
// nada a ningún sitio. Si este proceso muere o se atasca, el programa se cierra igual.

#include "volcado.h"

#include <shellapi.h>

namespace {

// Escribir el volcado detiene los hilos del programa. Si tarda demasiado, se cierra ya:
// no puede quedar congelado.
DWORD WINAPI limite(void *proceso)
{
	Sleep(15000);
	TerminateProcess(proceso, volcado::falloRapido);
	ExitProcess(1);
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
	int n = 0;
	wchar_t **args = CommandLineToArgvW(GetCommandLineW(), &n);
	if (!args || n != 3)
		return 2;
	const DWORD pid = std::wcstoul(args[1], nullptr, 10);
	const std::wstring carpeta = args[2];
	const HANDLE proceso = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION | PROCESS_VM_READ |
										   PROCESS_DUP_HANDLE | PROCESS_TERMINATE,
									   FALSE, pid);
	const HANDLE datos = OpenFileMappingW(FILE_MAP_READ, FALSE, volcado::nombreAviso(pid, L"datos").c_str());
	const HANDLE pedir = OpenEventW(SYNCHRONIZE, FALSE, volcado::nombreAviso(pid, L"pedido").c_str());
	const HANDLE hecho = OpenEventW(EVENT_MODIFY_STATE, FALSE, volcado::nombreAviso(pid, L"hecho").c_str());
	if (!proceso || !datos || !pedir || !hecho)
		return 1;
	const auto *compartido =
		static_cast<const volcado::Pedido *>(MapViewOfFile(datos, FILE_MAP_READ, 0, 0, sizeof(volcado::Pedido)));
	if (!compartido)
		return 1;
	const HANDLE cuales[] = {pedir, proceso};
	if (WaitForMultipleObjects(2, cuales, FALSE, INFINITE) != WAIT_OBJECT_0)
		return 0;
	static volcado::Pedido pedido;
	pedido = *compartido;
	if (const HANDLE vigila = CreateThread(nullptr, 0, limite, proceso, 0, nullptr))
		CloseHandle(vigila);
	CreateDirectoryW(carpeta.c_str(), nullptr);
	volcado::guardar(carpeta + L"\\" + volcado::nombreVolcado(proceso, pid), proceso, pid, pedido.hilo,
					 pedido.registro, &pedido.contexto);
	volcado::dejarTres(carpeta);
	SetEvent(hecho);
	return 0;
}
