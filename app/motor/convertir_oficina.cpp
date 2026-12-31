// convertir_oficina <presentacion.ppt|pptx> <carpeta>: deja en la carpeta
// «presentacion.pdf» o, si no puede, «error» con el motivo para quien opera.
//
// Usa PowerPoint por automatización (sin ventana, sin macros y sobre una copia abierta
// solo para leer) y, si no está, LibreOffice. Va en otro programa para que ninguno de
// los dos pueda detener ni tumbar el de la transmisión.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <oleauto.h>
#include <tlhelp32.h>

#include "oficina_cierre.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <set>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr DWORD maximoMs = 180000;

fs::path carpeta;

int terminar(int codigo, const wchar_t *motivo)
{
	if (motivo) {
		const int largo = WideCharToMultiByte(CP_UTF8, 0, motivo, -1, nullptr, 0, nullptr, nullptr);
		std::string utf(size_t(largo), '\0');
		WideCharToMultiByte(CP_UTF8, 0, motivo, -1, utf.data(), largo, nullptr, nullptr);
		FILE *f = nullptr;
		if (!_wfopen_s(&f, (carpeta / L"error").c_str(), L"wb")) {
			std::fwrite(utf.data(), 1, utf.size() - 1, f);
			std::fclose(f);
		}
	}
	return codigo;
}

std::set<DWORD> procesos(const wchar_t *nombre)
{
	std::set<DWORD> lista;
	const HANDLE foto = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	PROCESSENTRY32W p = {sizeof(p)};
	for (BOOL hay = Process32FirstW(foto, &p); hay; hay = Process32NextW(foto, &p))
		if (_wcsicmp(p.szExeFile, nombre) == 0)
			lista.insert(p.th32ProcessID);
	CloseHandle(foto);
	return lista;
}

// Llamada por nombre a un objeto de automatización. Los argumentos van en orden.
HRESULT llamar(IDispatch *objeto, const wchar_t *nombre, WORD forma, std::vector<VARIANT> argumentos,
			   VARIANT *resultado = nullptr)
{
	if (!objeto)
		return E_POINTER;
	DISPID id = 0;
	LPOLESTR texto = const_cast<LPOLESTR>(nombre);
	HRESULT hr = objeto->GetIDsOfNames(IID_NULL, &texto, 1, LOCALE_USER_DEFAULT, &id);
	if (FAILED(hr))
		return hr;
	std::reverse(argumentos.begin(), argumentos.end());
	DISPPARAMS p = {argumentos.data(), nullptr, UINT(argumentos.size()), 0};
	DISPID valor = DISPID_PROPERTYPUT;
	if (forma == DISPATCH_PROPERTYPUT) {
		p.rgdispidNamedArgs = &valor;
		p.cNamedArgs = 1;
	}
	return objeto->Invoke(id, IID_NULL, LOCALE_USER_DEFAULT, forma, &p, resultado, nullptr, nullptr);
}

VARIANT entero(int v)
{
	VARIANT a;
	VariantInit(&a);
	a.vt = VT_I4;
	a.lVal = v;
	return a;
}

VARIANT cadena(const std::wstring &v)
{
	VARIANT a;
	VariantInit(&a);
	a.vt = VT_BSTR;
	a.bstrVal = SysAllocString(v.c_str());
	return a;
}

IDispatch *objetoDe(IDispatch *de, const wchar_t *nombre)
{
	VARIANT r;
	VariantInit(&r);
	return SUCCEEDED(llamar(de, nombre, DISPATCH_PROPERTYGET, {}, &r)) && r.vt == VT_DISPATCH ? r.pdispVal : nullptr;
}

int enteroDe(IDispatch *de, const wchar_t *nombre, int si)
{
	VARIANT r;
	VariantInit(&r);
	return SUCCEEDED(llamar(de, nombre, DISPATCH_PROPERTYGET, {}, &r)) && r.vt == VT_I4 ? r.lVal : si;
}

// Cuántas presentaciones dice tener abiertas, o -1 si no contesta en unos segundos.
// Se pregunta desde otro hilo porque puede estar colgado.
int abiertas(const CLSID &clase)
{
	static std::atomic<int> cuantas = -1;
	static std::atomic<bool> contestado = false;
	std::thread([clase] {
		if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
			return;
		IUnknown *activo = nullptr;
		IDispatch *programa = nullptr;
		if (SUCCEEDED(GetActiveObject(clase, nullptr, &activo)) && activo &&
			SUCCEEDED(activo->QueryInterface(IID_IDispatch, reinterpret_cast<void **>(&programa))))
			if (IDispatch *todas = objetoDe(programa, L"Presentations"))
				cuantas = enteroDe(todas, L"Count", -1);
		contestado = true;
	}).detach();
	for (int i = 0; i < 50 && !contestado; ++i)
		Sleep(100);
	return cuantas;
}

int conPowerPoint(const CLSID &clase, const fs::path &copia, const fs::path &pdf)
{
	const std::set<DWORD> antes = procesos(L"POWERPNT.EXE");
	// PowerPoint admite una sola instancia: si la persona lo tiene abierto, es esa.
	const bool abierto = !antes.empty();
	std::atomic<bool> listo = false;
	std::thread([&antes, abierto, &listo, clase] {
		Sleep(maximoMs);
		if (listo)
			return;
		// Solo se corta un PowerPoint que haya arrancado este programa y en el que la
		// persona no haya abierto nada mientras tanto.
		if (!abierto)
			for (DWORD id : procesos(L"POWERPNT.EXE"))
				if (!antes.count(id) && sePuedeCerrar(tieneVentanaVisible(id), abiertas(clase)))
					if (const HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, id)) {
						TerminateProcess(h, 1);
						CloseHandle(h);
					}
		terminar(1, L"PowerPoint tardó demasiado. Ábrelo, quita cualquier aviso que muestre y vuelve a "
					L"intentarlo, o guarda la presentación como PDF");
		ExitProcess(1);
	}).detach();

	IDispatch *programa = nullptr;
	if (FAILED(CoCreateInstance(clase, nullptr, CLSCTX_LOCAL_SERVER, IID_IDispatch,
								reinterpret_cast<void **>(&programa))))
		return terminar(1, L"PowerPoint no arrancó. Guarda la presentación como PDF y agrega el PDF");
	const int seguridad = enteroDe(programa, L"AutomationSecurity", 1);
	const int avisos = enteroDe(programa, L"DisplayAlerts", 1);
	// Sin macros ni preguntas.
	llamar(programa, L"AutomationSecurity", DISPATCH_PROPERTYPUT, {entero(3)});
	llamar(programa, L"DisplayAlerts", DISPATCH_PROPERTYPUT, {entero(1)});

	bool bien = false;
	IDispatch *todas = objetoDe(programa, L"Presentations");
	VARIANT r;
	VariantInit(&r);
	// Solo lectura (-1), sin copia sin título (0) y sin ventana (0).
	if (SUCCEEDED(llamar(todas, L"Open", DISPATCH_METHOD,
						 {cadena(copia.wstring()), entero(-1), entero(0), entero(0)}, &r)) &&
		r.vt == VT_DISPATCH && r.pdispVal) {
		IDispatch *presentacion = r.pdispVal;
		bien = SUCCEEDED(llamar(presentacion, L"SaveAs", DISPATCH_METHOD, {cadena(pdf.wstring()), entero(32)}));
		llamar(presentacion, L"Close", DISPATCH_METHOD, {});
		presentacion->Release();
	}
	llamar(programa, L"AutomationSecurity", DISPATCH_PROPERTYPUT, {entero(seguridad)});
	llamar(programa, L"DisplayAlerts", DISPATCH_PROPERTYPUT, {entero(avisos)});
	// Nunca se cierra el de la persona, ni si ha abierto algo mientras tanto.
	bool aLaVista = false;
	for (DWORD id : procesos(L"POWERPNT.EXE"))
		aLaVista |= tieneVentanaVisible(id);
	if (!abierto && !aLaVista && todas && enteroDe(todas, L"Count", 1) == 0)
		llamar(programa, L"Quit", DISPATCH_METHOD, {});
	if (todas)
		todas->Release();
	programa->Release();
	listo = true;
	return bien ? 0
				: terminar(1, L"PowerPoint no pudo abrirla (puede estar dañada o tener contraseña). "
							  L"Guárdala como PDF y agrega el PDF");
}

fs::path libreOffice()
{
	for (const wchar_t *variable : {L"ProgramW6432", L"ProgramFiles", L"ProgramFiles(x86)"}) {
		wchar_t base[MAX_PATH];
		if (!GetEnvironmentVariableW(variable, base, MAX_PATH))
			continue;
		const fs::path ruta = fs::path(base) / L"LibreOffice" / L"program" / L"soffice.exe";
		std::error_code e;
		if (fs::exists(ruta, e))
			return ruta;
	}
	return {};
}

int conLibreOffice(const fs::path &programa, const fs::path &copia, const fs::path &pdf)
{
	// Con un perfil propio no choca con uno que la persona tenga abierto.
	const fs::path perfil = carpeta / L"perfil";
	std::wstring url = L"file:///" + perfil.generic_wstring();
	std::wstring orden = L"\"" + programa.wstring() + L"\" \"-env:UserInstallation=" + url +
						 L"\" --headless --invisible --norestore --nolockcheck --convert-to pdf --outdir \"" +
						 carpeta.wstring() + L"\" \"" + copia.wstring() + L"\"";
	const HANDLE trabajo = CreateJobObjectW(nullptr, nullptr);
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION limites = {};
	limites.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
	SetInformationJobObject(trabajo, JobObjectExtendedLimitInformation, &limites, sizeof(limites));
	STARTUPINFOW inicio = {sizeof(inicio)};
	PROCESS_INFORMATION proceso = {};
	bool bien = false;
	if (CreateProcessW(nullptr, orden.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr,
					   nullptr, &inicio, &proceso)) {
		AssignProcessToJobObject(trabajo, proceso.hProcess);
		ResumeThread(proceso.hThread);
		bien = WaitForSingleObject(proceso.hProcess, maximoMs) == WAIT_OBJECT_0;
		CloseHandle(proceso.hThread);
		CloseHandle(proceso.hProcess);
	}
	// Al cerrarlo se va todo lo que haya arrancado.
	CloseHandle(trabajo);
	std::error_code e;
	fs::path hecho = carpeta / copia.stem();
	hecho += L".pdf";
	if (bien)
		fs::rename(hecho, pdf, e);
	bien = bien && !e && fs::exists(pdf, e);
	// Puede tardar un momento en soltar su perfil.
	for (int i = 0; i < 20; ++i) {
		fs::remove_all(perfil, e);
		if (!e)
			break;
		Sleep(100);
	}
	return bien ? 0 : terminar(1, L"LibreOffice no pudo convertirla. Guárdala como PDF y agrega el PDF");
}

} // namespace

int wmain(int argc, wchar_t **argv)
{
	if (argc != 3)
		return 2;
	std::error_code e;
	const fs::path origen = fs::absolute(argv[1], e);
	carpeta = fs::absolute(argv[2], e);
	carpeta.make_preferred();
	std::wstring extension = origen.extension().wstring();
	for (wchar_t &c : extension)
		c = wchar_t(towlower(c));
	if (extension != L".ppt" && extension != L".pptx")
		return terminar(1, L"no es una presentación de PowerPoint");
	// Se trabaja sobre una copia: el original puede estar abierto, y no se toca.
	fs::path copia = carpeta / L"copia";
	copia += extension;
	const fs::path pdf = carpeta / L"parcial.pdf";
	fs::remove(pdf, e);
	if (!CopyFileW(origen.c_str(), copia.c_str(), FALSE))
		return terminar(1, L"no se pudo leer el archivo");
	SetFileAttributesW(copia.c_str(), FILE_ATTRIBUTE_NORMAL);

	int resultado = 0;
	if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
		return terminar(1, L"Windows no dejó arrancar la conversión");
	CLSID clase;
	if (SUCCEEDED(CLSIDFromProgID(L"PowerPoint.Application", &clase)))
		resultado = conPowerPoint(clase, copia, pdf);
	else if (const fs::path programa = libreOffice(); !programa.empty())
		resultado = conLibreOffice(programa, copia, pdf);
	else
		resultado = terminar(3, L"en este PC no hay PowerPoint ni LibreOffice. Abre la presentación donde la "
								L"hiciste, guárdala como PDF y agrega el PDF");
	CoUninitialize();
	fs::remove(copia, e);
	// Con su nombre definitivo solo cuando está entero.
	if (!resultado && !MoveFileExW(pdf.c_str(), (carpeta / L"presentacion.pdf").c_str(), MOVEFILE_REPLACE_EXISTING))
		return terminar(1, L"no se generó el PDF");
	return resultado;
}
