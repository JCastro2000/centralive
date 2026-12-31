// Ejecuta un programa en un escritorio de Windows aparte, que nunca se muestra, para
// que sus ventanas no aparezcan ni quiten el foco. Uso: lanzador programa [argumentos]
// Con «--juntos programa1 programa2…» los corre a la vez, para que CTest tarde menos.
// Con «--volcado <carpeta>» delante (o la variable LANZADOR_VOLCADOS) los corre como su
// depurador y guarda un volcado con la pila de cualquiera, o de sus hijos, que reviente.

#include "../motor/volcado.h"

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
	std::wstring volcados;
	if (argc > 2 && std::wstring(argv[1]) == L"--volcado") {
		volcados = argv[2];
		argv += 2;
		argc -= 2;
	} else if (wchar_t valor[1024];
			   GetEnvironmentVariableW(L"LANZADOR_VOLCADOS", valor, 1024) - 1 < 1022) {
		volcados = valor;
	}
	for (wchar_t &c : volcados)
		if (c == L'/')
			c = L'\\';
	// El montón de depuración cambiaría lo que se está probando.
	if (!volcados.empty())
		SetEnvironmentVariableW(L"_NO_DEBUG_HEAP", L"1");
	// Sin carteles de error de Windows, que saldrían a la vista. Los hijos lo heredan.
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);

	std::wstring nombre = L"CentralivePruebas-" + std::to_wstring(GetCurrentProcessId());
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
	std::vector<DWORD> ids;
	const DWORD depurado = volcados.empty() ? 0 : DEBUG_PROCESS;
	for (std::wstring &orden : ordenes) {
		PROCESS_INFORMATION proceso = {};
		if (!CreateProcessW(nullptr, orden.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED | depurado,
							nullptr, nullptr, &inicio, &proceso)) {
			std::fprintf(stderr, "No se pudo abrir el programa (%lu)\n", GetLastError());
			resultado = 2;
			continue;
		}
		if (AssignProcessToJobObject(trabajo, proceso.hProcess)) {
			ResumeThread(proceso.hThread);
			abiertos.push_back(proceso.hProcess);
			ids.push_back(proceso.dwProcessId);
		} else {
			TerminateProcess(proceso.hProcess, 2);
			CloseHandle(proceso.hProcess);
			resultado = 2;
		}
		CloseHandle(proceso.hThread);
	}
	// Como depurador hay que atenderlos hasta que salgan todos.
	if (depurado) {
		volcado::Vigia vigia(volcados);
		size_t quedan = ids.size();
		DEBUG_EVENT aviso;
		while (quedan && WaitForDebugEvent(&aviso, INFINITE)) {
			const DWORD como = vigia.atender(aviso);
			if (!vigia.ultimo.empty())
				std::printf("VOLCADO %ls\n%s", vigia.ultimoNombre.c_str(), vigia.ultimo.c_str());
			if (aviso.dwDebugEventCode == EXIT_PROCESS_DEBUG_EVENT)
				for (const DWORD id : ids)
					quedan -= id == aviso.dwProcessId;
			ContinueDebugEvent(aviso.dwProcessId, aviso.dwThreadId, como);
		}
		std::fflush(stdout);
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
