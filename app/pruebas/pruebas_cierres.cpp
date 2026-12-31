// El volcado de un cierre de golpe (vigilante.exe) y la marca que lo recuerda. Se llama a
// sí misma como el programa que revienta. Con «--programa <centralive.exe>» (con
// lanzador.exe) hace caer el programa entero y lo vuelve a abrir.

#include "cierres.h"
#include "comun.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>
#include <QThread>

#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>

#include <cstdlib>
#include <stdexcept>
#include <thread>

using namespace Qt::StringLiterals;

namespace {

// Que el compilador no vea la recursión sin fin.
volatile bool seguir = true;
int hondo(int n)
{
	volatile char hueco[4096];
	hueco[0] = static_cast<char>(n);
	return seguir ? hondo(n + 1) + hueco[0] : 0;
}

void reventar(const QString &como)
{
	const auto acceso = [] { *static_cast<volatile int *>(nullptr) = 1; };
	if (como == u"acceso"_s)
		acceso();
	if (como == u"abort"_s)
		std::abort();
	if (como == u"hilo"_s)
		std::thread(acceso).join();
	if (como == u"excepcion"_s)
		std::thread([] { throw std::runtime_error("a propósito"); }).join();
	if (como == u"pila"_s)
		std::printf("%d\n", hondo(0));
	if (como == u"parametro"_s)
		std::printf("%d\n", printf(nullptr));
	if (como == u"monton"_s) {
		void *p = HeapAlloc(GetProcessHeap(), 0, 64);
		HeapFree(GetProcessHeap(), 0, p);
		HeapFree(GetProcessHeap(), 0, p);
	}
}

// Como el programa: deja la marca, duerme a su ayudante y, cuando se lo digan, falla.
int comoElPrograma(const QString &como, const QString &carpeta)
{
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
	Cierres cierres(carpeta, QCoreApplication::applicationDirPath() + u"/vigilante.exe"_s);
	atraparCierres();
	QElapsedTimer t;
	t.start();
	while (!QFile::exists(carpeta + u"/ya"_s) && t.elapsed() < 20000)
		QThread::msleep(10);
	reventar(como);
	return 0;
}

// Que no herede el depurador de las pruebas: con uno puesto, Windows no llama a los
// manejadores del programa.
void arrancarSuelto(QProcess &p, const QString &programa, const QStringList &argumentos)
{
	p.setCreateProcessArgumentsModifier(
		[](QProcess::CreateProcessArguments *a) { a->flags |= DEBUG_ONLY_THIS_PROCESS; });
	p.setProcessChannelMode(QProcess::MergedChannels);
	p.start(programa, argumentos);
	COMPROBAR(p.waitForStarted(10000));
	DebugActiveProcessStop(static_cast<DWORD>(p.processId()));
}

// El ayudante que arrancó «padre».
DWORD ayudanteDe(qint64 padre)
{
	QElapsedTimer t;
	t.start();
	while (t.elapsed() < 20000) {
		DWORD hallado = 0;
		const HANDLE foto = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
		PROCESSENTRY32W p = {};
		p.dwSize = sizeof(p);
		for (BOOL hay = Process32FirstW(foto, &p); hay; hay = Process32NextW(foto, &p))
			if (p.th32ParentProcessID == padre && QString::fromWCharArray(p.szExeFile) == u"vigilante.exe"_s)
				hallado = p.th32ProcessID;
		CloseHandle(foto);
		if (hallado)
			return hallado;
		QThread::msleep(20);
	}
	return 0;
}

void colgar(DWORD pid)
{
	const HANDLE foto = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
	THREADENTRY32 t = {};
	t.dwSize = sizeof(t);
	for (BOOL hay = Thread32First(foto, &t); hay; hay = Thread32Next(foto, &t))
		if (t.th32OwnerProcessID == pid)
			if (const HANDLE h = OpenThread(THREAD_SUSPEND_RESUME, FALSE, t.th32ThreadID)) {
				SuspendThread(h);
				CloseHandle(h);
			}
	CloseHandle(foto);
}

QStringList en(const QString &carpeta, const QString &patron)
{
	return QDir(carpeta).entryList({patron}, QDir::Files, QDir::Name);
}

QByteArray contenidoDe(const QString &ruta)
{
	QFile f(ruta);
	return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

enum class Ayudante { Bien, Muerto, Colgado };

struct Fin {
	DWORD codigo;
	qint64 ms;
};

// Hace caer «programa» con su ayudante como se pida. «argumentos» decide el fallo.
Fin caer(const QString &programa, const QStringList &argumentos, const QString &carpeta, Ayudante ayudante,
			const QProcessEnvironment &entorno = QProcessEnvironment::systemEnvironment())
{
	QDir().mkpath(carpeta);
	QProcess p;
	p.setProcessEnvironment(entorno);
	arrancarSuelto(p, programa, argumentos);
	const DWORD suyo = ayudanteDe(p.processId());
	COMPROBAR(suyo != 0);
	const HANDLE h = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, suyo);
	// Que haya llegado a dormirse.
	QThread::msleep(300);
	if (ayudante == Ayudante::Muerto) {
		TerminateProcess(h, 9);
		WaitForSingleObject(h, 5000);
	} else if (ayudante == Ayudante::Colgado) {
		colgar(suyo);
	}
	QElapsedTimer t;
	t.start();
	QFile ya(carpeta + u"/ya"_s);
	COMPROBAR(ya.open(QIODevice::WriteOnly));
	ya.close();
	COMPROBAR(p.waitForFinished(60000));
	const Fin salida{static_cast<DWORD>(p.exitCode()), t.elapsed()};
	// El ayudante sale solo cuando el programa ya no está; el colgado hay que quitarlo.
	if (ayudante == Ayudante::Colgado)
		TerminateProcess(h, 9);
	COMPROBAR(WaitForSingleObject(h, 10000) == WAIT_OBJECT_0);
	CloseHandle(h);
	return salida;
}

void comprobarVolcado(const QString &volcados, const QByteArray &codigo, const QByteArray &dentro)
{
	const QStringList textos = en(volcados, u"*.txt"_s);
	COMPROBAR(textos.size() == 1 && en(volcados, u"*.dmp"_s).size() == 1);
	if (textos.isEmpty())
		return;
	const QByteArray texto = contenidoDe(volcados + u'/' + textos.last());
	const bool dicho = texto.startsWith("excepción " + codigo) && texto.contains(dentro);
	if (!dicho)
		std::printf("%s\n", texto.constData());
	COMPROBAR(dicho);
	const qint64 pesa = QFileInfo(volcados + u'/' + en(volcados, u"*.dmp"_s).value(0)).size();
	std::printf("  volcado: %lld KB\n", pesa / 1024);
	COMPROBAR(pesa > 0 && pesa < 8 * 1024 * 1024);
}

// El programa entero, en el escritorio oculto: falla y se vuelve a abrir.
void probarPrograma(const QString &transmision)
{
	struct Caso {
		const char *como;
		Ayudante ayudante;
		DWORD codigo;
		const char *excepcion;
	};
	const Caso casos[] = {{"acceso", Ayudante::Bien, 0xC0000005, "c0000005"},
						  {"abort", Ayudante::Bien, 0xC0000409, "40000015"},
						  {"hilo", Ayudante::Bien, 0xC0000005, "c0000005"},
						  {"acceso", Ayudante::Muerto, 0xC0000005, nullptr},
						  {"acceso", Ayudante::Colgado, 0xC0000005, nullptr}};
	for (const Caso &caso : casos) {
		QTemporaryDir temporal;
		const QString carpeta = temporal.path() + u"/datos"_s;
		// Lo que el programa deje en la carpeta temporal al caer se borra con esta.
		QProcessEnvironment entorno = QProcessEnvironment::systemEnvironment();
		entorno.insert(u"TEMP"_s, QDir::toNativeSeparators(temporal.path()));
		entorno.insert(u"TMP"_s, QDir::toNativeSeparators(temporal.path()));
		QDir().mkpath(carpeta);
		QProcess p;
		p.setProcessEnvironment(entorno);
		arrancarSuelto(p, transmision,
					   {u"--config"_s, carpeta, u"--ejemplo"_s, u"--reventar"_s, QString::fromLatin1(caso.como)});
		const DWORD suyo = ayudanteDe(p.processId());
		COMPROBAR(suyo != 0);
		const HANDLE h = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, suyo);
		// El motor tarda más que esto en arrancar; el fallo llega 4 s después de la ventana.
		QThread::msleep(500);
		if (caso.ayudante == Ayudante::Muerto)
			TerminateProcess(h, 9);
		else if (caso.ayudante == Ayudante::Colgado)
			colgar(suyo);
		QElapsedTimer t;
		t.start();
		COMPROBAR(p.waitForFinished(60000));
		std::printf("programa, %s, ayudante %d: código %08lx a los %lld ms\n", caso.como, int(caso.ayudante),
					static_cast<unsigned long>(p.exitCode()), t.elapsed());
		COMPROBAR(static_cast<DWORD>(p.exitCode()) == caso.codigo);
		COMPROBAR(t.elapsed() < 30000);
		if (caso.ayudante == Ayudante::Colgado)
			TerminateProcess(h, 9);
		COMPROBAR(WaitForSingleObject(h, 10000) == WAIT_OBJECT_0);
		CloseHandle(h);
		COMPROBAR(QFile::exists(carpeta + u"/en-marcha"_s));
		if (caso.excepcion)
			comprobarVolcado(Cierres::carpetaVolcados(carpeta), caso.excepcion, "centralive");
		else
			COMPROBAR(en(Cierres::carpetaVolcados(carpeta), u"*"_s).isEmpty());

		// Al volver a abrir: el aviso, y al cerrar bien se quita la marca.
		const QString png = temporal.path() + u"/reabierto.png"_s;
		QProcess otra;
		otra.setProcessEnvironment(entorno);
		otra.setProcessChannelMode(QProcess::MergedChannels);
		otra.start(transmision, {u"--config"_s, carpeta, u"--ejemplo"_s, u"--captura"_s, png});
		COMPROBAR(otra.waitForFinished(60000));
		const QByteArray dicho = otra.readAll();
		COMPROBAR(otra.exitCode() == 0);
		COMPROBAR(dicho.contains("aviso de cierre inesperado: visible"));
		COMPROBAR(!QFile::exists(carpeta + u"/en-marcha"_s));
		// Con una carpeta en CAPTURAS, se guarda para mirarla.
		if (const QString capturas = qEnvironmentVariable("CAPTURAS"); !capturas.isEmpty())
			QFile::copy(png, capturas + u"/cierre-"_s + QString::fromLatin1(caso.como) +
								 QString::number(int(caso.ayudante)) + u".png"_s);
	}
}

} // namespace

int main(int argc, char *argv[])
{
	QCoreApplication aplicacion(argc, argv);
	const QStringList args = aplicacion.arguments();
	if (args.size() == 4 && args[1] == u"--como-el-programa"_s)
		return comoElPrograma(args[2], args[3]);
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	if (args.size() == 3 && args[1] == u"--programa"_s) {
		probarPrograma(args[2]);
		std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
		return fallos ? 1 : 0;
	}
	QTemporaryDir temporal;

	// La marca: solo queda si no se cerró como es debido.
	{
		Cierres primero(temporal.path(), {});
		COMPROBAR(!primero.anteriorInesperado());
	}
	auto *colgado = new Cierres(temporal.path(), {});
	COMPROBAR(!colgado->anteriorInesperado());
	{
		Cierres despues(temporal.path(), {});
		COMPROBAR(despues.anteriorInesperado());
	}
	delete colgado;

	const QString yo = aplicacion.applicationFilePath();
	int n = 0;
	const auto correr = [&](const QString &como, Ayudante ayudante, QString *carpeta) {
		*carpeta = temporal.path() + u'/' + QString::number(++n);
		const Fin s = caer(yo, {u"--como-el-programa"_s, como, *carpeta}, *carpeta, ayudante);
		std::printf("%s, ayudante %d: código %08lx a los %lld ms\n", qPrintable(como), int(ayudante), s.codigo, s.ms);
		return s;
	};
	QString carpeta;

	// Cerrarse bien no deja nada.
	COMPROBAR(correr(u"nada"_s, Ayudante::Bien, &carpeta).codigo == 0);
	COMPROBAR(en(Cierres::carpetaVolcados(carpeta), u"*"_s).isEmpty());
	COMPROBAR(!QFile::exists(carpeta + u"/en-marcha"_s));

	struct Caso {
		const char *como;
		DWORD codigo;
		const char *excepcion;
	};
	const Caso casos[] = {{"acceso", 0xC0000005, "c0000005"}, {"abort", 0xC0000409, "40000015"},
						  {"hilo", 0xC0000005, "c0000005"},
						  // std::thread no la deja salir: llama a terminate, que aborta.
						  {"excepcion", 0xC0000409, "40000015"},
						  {"pila", 0xC00000FD, "c00000fd"},   {"parametro", 0xC0000417, "c0000417"}};
	for (const Caso &caso : casos) {
		COMPROBAR(correr(QString::fromLatin1(caso.como), Ayudante::Bien, &carpeta).codigo == caso.codigo);
		comprobarVolcado(Cierres::carpetaVolcados(carpeta), caso.excepcion, "pruebas_cierres");
		COMPROBAR(QFile::exists(carpeta + u"/en-marcha"_s));
	}
	// Los fallos rápidos de Windows no pasan por el programa: queda la marca, sin volcado.
	COMPROBAR(correr(u"monton"_s, Ayudante::Bien, &carpeta).codigo == 0xC0000374);
	COMPROBAR(en(Cierres::carpetaVolcados(carpeta), u"*"_s).isEmpty());
	{
		Cierres otra(carpeta, {});
		COMPROBAR(otra.anteriorInesperado());
	}
	// Sin ayudante, o con él colgado, el programa se cierra igual.
	for (const Ayudante ayudante : {Ayudante::Muerto, Ayudante::Colgado}) {
		const Fin s = correr(u"acceso"_s, ayudante, &carpeta);
		COMPROBAR(s.codigo == 0xC0000005);
		COMPROBAR(s.ms < (ayudante == Ayudante::Muerto ? 4000 : 15000));
		COMPROBAR(en(Cierres::carpetaVolcados(carpeta), u"*"_s).isEmpty());
	}

	// Se quedan los tres últimos.
	const QString misma = temporal.path() + u"/misma"_s;
	for (int i = 0; i < 4; ++i) {
		QFile::remove(misma + u"/ya"_s);
		caer(yo, {u"--como-el-programa"_s, u"acceso"_s, misma}, misma, Ayudante::Bien);
	}
	COMPROBAR(en(Cierres::carpetaVolcados(misma), u"*.dmp"_s).size() == 3);
	COMPROBAR(en(Cierres::carpetaVolcados(misma), u"*.txt"_s).size() == 3);
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
