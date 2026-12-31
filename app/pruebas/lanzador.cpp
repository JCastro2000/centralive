// Ejecuta un programa en un escritorio de Windows aparte, que nunca se muestra, para
// que sus ventanas no aparezcan ni quiten el foco. Uso: lanzador programa [argumentos]
// Con «--juntos programa1 programa2…» los corre a la vez, para que CTest tarde menos.

#define NOMINMAX
#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>

namespace {

std::wstring entreComillas(const wchar_t *argumento)
{
	std::wstring salida = L"\"";
	int barras = 0;
	for (const wchar_t *c = argumento; *c; ++c) {
		if (*c == L'"')
			salida.append(barras + 1, L'\\');
		barras = *c == L'\\' ? barras + 1 : 0;
		salida += *c;
	}
	salida.append(barras, L'\\');
	return salida + L"\"";
}

HANDLE heredable(DWORD cual)
{
	const HANDLE h = GetStdHandle(cual);
	if (h && h != INVALID_HANDLE_VALUE)
		SetHandleInformation(h, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
	return h;
}

} // namespace

int wmain(int argc, wchar_t **argv)
{
	if (argc < 2) {
		std::fputs("Uso: lanzador programa [argumentos]\n", stderr);
		return 2;
	}
	// Sin carteles de error de Windows, que saldrían a la vista. Los hijos lo heredan.
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);

	std::wstring nombre = L"TransmisionPruebas-" + std::to_wstring(GetCurrentProcessId());
	const HDESK escritorio = CreateDesktopW(nombre.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
	if (!escritorio) {
		std::fprintf(stderr, "No se pudo crear el escritorio aparte (%lu)\n", GetLastError());
		return 2;
	}
	// Si se corta el lanzador, se cierra todo lo que abrió.
	const HANDLE trabajo = CreateJobObjectW(nullptr, nullptr);
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION limites = {};
	limites.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
	SetInformationJobObject(trabajo, JobObjectExtendedLimitInformation, &limites, sizeof(limites));

	const bool juntos = argc > 2 && std::wstring(argv[1]) == L"--juntos";
	std::vector<std::wstring> ordenes;
	if (juntos) {
		for (int i = 2; i < argc; ++i)
			ordenes.push_back(entreComillas(argv[i]));
	} else {
		ordenes.push_back(entreComillas(argv[1]));
		for (int i = 2; i < argc; ++i)
			ordenes[0] += L" " + entreComillas(argv[i]);
	}

	STARTUPINFOW inicio = {};
	inicio.cb = sizeof(inicio);
	inicio.lpDesktop = nombre.data();
	inicio.dwFlags = STARTF_USESTDHANDLES;
	inicio.hStdInput = heredable(STD_INPUT_HANDLE);
	inicio.hStdOutput = heredable(STD_OUTPUT_HANDLE);
	inicio.hStdError = heredable(STD_ERROR_HANDLE);

	DWORD resultado = 0;
	std::vector<HANDLE> abiertos;
	for (std::wstring &orden : ordenes) {
		PROCESS_INFORMATION proceso = {};
		if (!CreateProcessW(nullptr, orden.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
							nullptr, nullptr, &inicio, &proceso)) {
			std::fprintf(stderr, "No se pudo abrir el programa (%lu)\n", GetLastError());
			resultado = 2;
			continue;
		}
		if (AssignProcessToJobObject(trabajo, proceso.hProcess)) {
			ResumeThread(proceso.hThread);
			abiertos.push_back(proceso.hProcess);
		} else {
			TerminateProcess(proceso.hProcess, 2);
			CloseHandle(proceso.hProcess);
			resultado = 2;
		}
		CloseHandle(proceso.hThread);
	}
	// El primero que falle da el resultado.
	for (const HANDLE proceso : abiertos) {
		DWORD suyo = 2;
		WaitForSingleObject(proceso, INFINITE);
		GetExitCodeProcess(proceso, &suyo);
		if (!resultado)
			resultado = suyo;
		CloseHandle(proceso);
	}
	CloseHandle(trabajo);
	CloseDesktop(escritorio);
	return int(resultado);
}
