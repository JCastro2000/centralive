// El volcado de un proceso que se cierra de golpe: un minivolcado y un texto con la pila.
// Solo Win32. Lo usan el ayudante del programa («vigilante.exe»), al que el programa avisa,
// y el lanzador de las pruebas, que sí hace de depurador y ve además los fallos rápidos.
#pragma once

#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>

#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#pragma comment(lib, "dbghelp.lib")

namespace volcado {

constexpr DWORD memoriaDanada = 0xC0000374;
constexpr DWORD falloRapido = 0xC0000409;

inline std::wstring nombreDe(HANDLE proceso)
{
	wchar_t ruta[1024];
	DWORD largo = 1024;
	if (!QueryFullProcessImageNameW(proceso, 0, ruta, &largo))
		return L"proceso";
	const std::wstring entera(ruta, largo);
	const size_t barra = entera.find_last_of(L'\\');
	return entera.substr(barra + 1);
}

// Lo que el programa le deja escrito a su ayudante al fallar.
struct Pedido {
	DWORD hilo;
	EXCEPTION_RECORD registro;
	CONTEXT contexto;
};

inline std::wstring nombreAviso(DWORD pid, const wchar_t *cual)
{
	return L"Local\\CentraliveCierre-" + std::to_wstring(pid) + L"-" + cual;
}

// La carpeta del propio ejecutable: el único sitio donde se buscan símbolos.
inline std::wstring carpetaPropia()
{
	wchar_t ruta[1024];
	const DWORD largo = GetModuleFileNameW(nullptr, ruta, 1024);
	const std::wstring entera(ruta, largo);
	return entera.substr(0, entera.find_last_of(L'\\'));
}

// Módulo y desplazamiento de cada paso, con el nombre si están los símbolos. No lleva
// nada de la memoria del proceso.
inline std::string pila(HANDLE proceso, HANDLE hilo, CONTEXT contexto)
{
	std::string salida;
	// Sin las rutas de símbolos del entorno (pueden ser de la red) ni preguntas.
	SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES | SYMOPT_IGNORE_NT_SYMPATH |
				  SYMOPT_FAIL_CRITICAL_ERRORS | SYMOPT_NO_PROMPTS);
	if (!SymInitializeW(proceso, carpetaPropia().c_str(), TRUE))
		return salida;
	STACKFRAME64 paso = {};
	paso.AddrPC = {contexto.Rip, 0, AddrModeFlat};
	paso.AddrFrame = {contexto.Rbp, 0, AddrModeFlat};
	paso.AddrStack = {contexto.Rsp, 0, AddrModeFlat};
	for (int i = 0; i < 48; ++i) {
		if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, proceso, hilo, &paso, &contexto, nullptr, SymFunctionTableAccess64,
						 SymGetModuleBase64, nullptr) ||
			!paso.AddrPC.Offset)
			break;
		const DWORD64 donde = paso.AddrPC.Offset;
		char texto[1400];
		IMAGEHLP_MODULE64 modulo = {};
		modulo.SizeOfStruct = sizeof(modulo);
		const bool hay = SymGetModuleInfo64(proceso, donde, &modulo);
		int largo = std::snprintf(texto, sizeof(texto), "  %s+0x%llx", hay ? modulo.ModuleName : "?",
								  static_cast<unsigned long long>(hay ? donde - modulo.BaseOfImage : donde));
		char sitio[sizeof(SYMBOL_INFO) + 512] = {};
		auto *simbolo = reinterpret_cast<SYMBOL_INFO *>(sitio);
		simbolo->SizeOfStruct = sizeof(SYMBOL_INFO);
		simbolo->MaxNameLen = 500;
		DWORD64 dentro = 0;
		if (SymFromAddr(proceso, donde, &dentro, simbolo))
			largo += std::snprintf(texto + largo, sizeof(texto) - largo, "  %s", simbolo->Name);
		salida.append(texto, std::min<size_t>(largo, sizeof(texto) - 1)) += '\n';
	}
	SymCleanup(proceso);
	return salida;
}

// Escribe «base.dmp» y «base.txt». Devuelve el texto.
// «suyo» es el contexto del momento del fallo; sin él se toma el del hilo, que tiene que
// estar parado.
inline std::string guardar(const std::wstring &base, HANDLE proceso, DWORD pid, DWORD tid, EXCEPTION_RECORD registro,
						   const CONTEXT *suyo = nullptr)
{
	CONTEXT contexto = {};
	contexto.ContextFlags = CONTEXT_FULL;
	const HANDLE hilo = OpenThread(THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION | THREAD_SUSPEND_RESUME, FALSE, tid);
	if (suyo)
		contexto = *suyo;
	const bool hayContexto = hilo && (suyo || GetThreadContext(hilo, &contexto));

	const HANDLE archivo = CreateFileW((base + L".dmp").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
									   FILE_ATTRIBUTE_NORMAL, nullptr);
	if (archivo != INVALID_HANDLE_VALUE) {
		EXCEPTION_POINTERS punteros = {&registro, &contexto};
		MINIDUMP_EXCEPTION_INFORMATION excepcion = {tid, &punteros, FALSE};
		// Pequeño: pilas y módulos, sin la memoria suelta.
		MiniDumpWriteDump(proceso, pid, archivo,
						  static_cast<MINIDUMP_TYPE>(MiniDumpNormal | MiniDumpWithThreadInfo |
													 MiniDumpWithUnloadedModules),
						  hayContexto ? &excepcion : nullptr, nullptr, nullptr);
		CloseHandle(archivo);
	}

	char cabecera[200];
	std::snprintf(cabecera, sizeof(cabecera), "excepción %08lx\n", registro.ExceptionCode);
	const std::string texto = cabecera + (hayContexto ? pila(proceso, hilo, contexto) : std::string());
	const HANDLE escrito = CreateFileW((base + L".txt").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
									   FILE_ATTRIBUTE_NORMAL, nullptr);
	if (escrito != INVALID_HANDLE_VALUE) {
		DWORD hecho = 0;
		WriteFile(escrito, texto.data(), static_cast<DWORD>(texto.size()), &hecho, nullptr);
		CloseHandle(escrito);
	}
	if (hilo)
		CloseHandle(hilo);
	return texto;
}

// Quedan los tres últimos de la carpeta.
inline void dejarTres(const std::wstring &carpeta)
{
	std::vector<std::wstring> volcados;
	WIN32_FIND_DATAW dato;
	const HANDLE busca = FindFirstFileW((carpeta + L"\\*.dmp").c_str(), &dato);
	if (busca == INVALID_HANDLE_VALUE)
		return;
	do
		volcados.emplace_back(dato.cFileName, wcslen(dato.cFileName) - 4);
	while (FindNextFileW(busca, &dato));
	FindClose(busca);
	// El nombre empieza por la fecha.
	std::sort(volcados.rbegin(), volcados.rend());
	for (size_t i = 3; i < volcados.size(); ++i) {
		DeleteFileW((carpeta + L"\\" + volcados[i] + L".dmp").c_str());
		DeleteFileW((carpeta + L"\\" + volcados[i] + L".txt").c_str());
	}
}

// «fecha-programa-número», para que ordenados por nombre queden por antigüedad.
inline std::wstring nombreVolcado(HANDLE proceso, DWORD pid)
{
	SYSTEMTIME t;
	GetLocalTime(&t);
	wchar_t cuando[64];
	std::swprintf(cuando, 64, L"%04u%02u%02u-%02u%02u%02u%03u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
				  t.wSecond, t.wMilliseconds);
	return std::wstring(cuando) + L"-" + nombreDe(proceso) + L"-" + std::to_wstring(pid);
}

// Atiende un aviso de depuración. «carpeta» recibe el volcado del primer fallo de cada
// proceso. Devuelve cómo hay que seguir.
class Vigia {
public:
	explicit Vigia(std::wstring carpeta) : carpeta_(std::move(carpeta)) {}
	// El texto del volcado que se acaba de guardar, para quien quiera enseñarlo.
	std::string ultimo;
	std::wstring ultimoNombre;

	DWORD atender(const DEBUG_EVENT &aviso)
	{
		ultimo.clear();
		switch (aviso.dwDebugEventCode) {
		case CREATE_PROCESS_DEBUG_EVENT:
			procesos_[aviso.dwProcessId] = aviso.u.CreateProcessInfo.hProcess;
			if (aviso.u.CreateProcessInfo.hFile)
				CloseHandle(aviso.u.CreateProcessInfo.hFile);
			break;
		case LOAD_DLL_DEBUG_EVENT:
			if (aviso.u.LoadDll.hFile)
				CloseHandle(aviso.u.LoadDll.hFile);
			break;
		case EXIT_PROCESS_DEBUG_EVENT:
			procesos_.erase(aviso.dwProcessId);
			break;
		case EXCEPTION_DEBUG_EVENT: {
			const EXCEPTION_DEBUG_INFO &e = aviso.u.Exception;
			const DWORD codigo = e.ExceptionRecord.ExceptionCode;
			// El del arranque y los de quien pregunta si hay depurador: se siguen. Los
			// comprobantes de Chromium paran y luego fallan de verdad.
			if (codigo == EXCEPTION_BREAKPOINT)
				return DBG_CONTINUE;
			if (!e.dwFirstChance || codigo == memoriaDanada || codigo == falloRapido)
				guardarDe(aviso.dwProcessId, aviso.dwThreadId, e.ExceptionRecord);
			return DBG_EXCEPTION_NOT_HANDLED;
		}
		default:
			break;
		}
		return DBG_CONTINUE;
	}

private:
	void guardarDe(DWORD pid, DWORD tid, const EXCEPTION_RECORD &registro)
	{
		const auto proceso = procesos_.find(pid);
		if (proceso == procesos_.end() || hechos_[pid])
			return;
		hechos_[pid] = true;
		CreateDirectoryW(carpeta_.c_str(), nullptr);
		ultimoNombre = nombreVolcado(proceso->second, pid);
		ultimo = guardar(carpeta_ + L"\\" + ultimoNombre, proceso->second, pid, tid, registro);
	}

	std::wstring carpeta_;
	std::map<DWORD, HANDLE> procesos_;
	std::map<DWORD, bool> hechos_;
};

} // namespace volcado
