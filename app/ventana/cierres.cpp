#include "cierres.h"

#include "../motor/volcado.h"

#include <QDir>
#include <QFile>

#include <csignal>
#include <cstdlib>
#include <exception>

using namespace Qt::StringLiterals;

namespace {

// Todo lo que se usa al fallar queda reservado al arrancar: con la memoria o la pila
// estropeadas no se pide nada.
volcado::Pedido *pedido = nullptr;
HANDLE datos = nullptr, pedir = nullptr, hecho = nullptr, ayudante = nullptr;
volatile LONG falla = 0;
LPTOP_LEVEL_EXCEPTION_FILTER anterior = nullptr;
// Lo más que se espera al ayudante antes de dejar que el programa se cierre.
constexpr DWORD esperaMs = 5000;

void avisar(const EXCEPTION_RECORD *registro, const CONTEXT *contexto)
{
	if (!pedido)
		return;
	const LONG yo = static_cast<LONG>(GetCurrentThreadId());
	// Solo el primer fallo. Otro hilo que falle mientras tanto espera, para no cerrar el
	// programa a medio volcado.
	if (const LONG primero = InterlockedCompareExchange(&falla, yo, 0)) {
		if (primero != yo)
			Sleep(esperaMs);
		return;
	}
	pedido->hilo = static_cast<DWORD>(yo);
	pedido->registro = *registro;
	pedido->registro.ExceptionRecord = nullptr;
	pedido->contexto = *contexto;
	SetEvent(pedir);
	// Si el ayudante ya no está, no se le espera.
	const HANDLE cuales[] = {hecho, ayudante};
	WaitForMultipleObjects(2, cuales, FALSE, esperaMs);
}

LONG WINAPI filtro(EXCEPTION_POINTERS *excepcion)
{
	// El anterior puede llamar de vuelta a este.
	static thread_local bool dentro = false;
	if (dentro)
		return EXCEPTION_CONTINUE_SEARCH;
	dentro = true;
	avisar(excepcion->ExceptionRecord, excepcion->ContextRecord);
	const LONG como = anterior ? anterior(excepcion) : EXCEPTION_CONTINUE_SEARCH;
	dentro = false;
	return como;
}

void alAbortar(int)
{
	avisarCierre(0x40000015);
}

void alTerminar()
{
	avisarCierre(0xE0000001);
	std::abort();
}

void llamadaPura()
{
	avisarCierre(0xC0000025);
	std::abort();
}

void parametroInvalido(const wchar_t *, const wchar_t *, const wchar_t *, unsigned, uintptr_t)
{
	avisarCierre(0xC0000417);
	TerminateProcess(GetCurrentProcess(), 0xC0000417);
}

// Los nombres llevan el número del programa: cada uno tiene su ayudante.
bool prepararAviso()
{
	for (HANDLE *h : {&datos, &pedir, &hecho, &ayudante})
		if (*h) {
			CloseHandle(*h);
			*h = nullptr;
		}
	pedido = nullptr;
	const DWORD yo = GetCurrentProcessId();
	datos = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(volcado::Pedido),
							   volcado::nombreAviso(yo, L"datos").c_str());
	pedir = CreateEventW(nullptr, TRUE, FALSE, volcado::nombreAviso(yo, L"pedido").c_str());
	hecho = CreateEventW(nullptr, TRUE, FALSE, volcado::nombreAviso(yo, L"hecho").c_str());
	if (!datos || !pedir || !hecho)
		return false;
	pedido = static_cast<volcado::Pedido *>(MapViewOfFile(datos, FILE_MAP_WRITE, 0, 0, sizeof(volcado::Pedido)));
	return pedido != nullptr;
}

} // namespace

bool esFinDeSesion(const void *mensaje)
{
	const MSG *m = static_cast<const MSG *>(mensaje);
	return m->message == WM_ENDSESSION && m->wParam;
}

void avisarCierre(unsigned codigo)
{
	CONTEXT contexto;
	RtlCaptureContext(&contexto);
	EXCEPTION_RECORD registro = {};
	registro.ExceptionCode = codigo;
	registro.ExceptionAddress = reinterpret_cast<void *>(contexto.Rip);
	avisar(&registro, &contexto);
}

void atraparCierres()
{
	const LPTOP_LEVEL_EXCEPTION_FILTER previo = SetUnhandledExceptionFilter(filtro);
	if (previo != filtro)
		anterior = previo;
	std::signal(SIGABRT, alAbortar);
	std::set_terminate(alTerminar);
	_set_purecall_handler(llamadaPura);
	_set_invalid_parameter_handler(parametroInvalido);
	// Para que quede sitio al avisar cuando lo que falla es la pila.
	ULONG reserva = 64 * 1024;
	SetThreadStackGuarantee(&reserva);
}

QString Cierres::carpetaVolcados(const QString &carpeta)
{
	return carpeta + u"/volcados"_s;
}

Cierres::Cierres(const QString &carpeta, const QString &vigilante) : marca_(carpeta + u"/en-marcha"_s)
{
	QDir().mkpath(carpeta);
	inesperado_ = QFile::exists(marca_);
	QFile marca(marca_);
	if (marca.open(QIODevice::WriteOnly))
		marca.close();
	if (vigilante.isEmpty() || !QFile::exists(vigilante) || !prepararAviso())
		return;
	std::wstring orden = u"\"%1\" %2 \"%3\""_s
							 .arg(QDir::toNativeSeparators(vigilante))
							 .arg(GetCurrentProcessId())
							 .arg(QDir::toNativeSeparators(carpetaVolcados(carpeta)))
							 .toStdWString();
	STARTUPINFOW inicio = {};
	inicio.cb = sizeof(inicio);
	PROCESS_INFORMATION proceso = {};
	// Sin heredar nada: no debe retener archivos ni conexiones del programa.
	if (CreateProcessW(nullptr, orden.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &inicio,
					   &proceso)) {
		CloseHandle(proceso.hThread);
		ayudante = proceso.hProcess;
	} else {
		pedido = nullptr;
	}
}

void Cierres::terminarBien()
{
	if (!marca_.isEmpty())
		QFile::remove(marca_);
	marca_.clear();
}
