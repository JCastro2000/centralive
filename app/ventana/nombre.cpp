#include "nombre.h"

#include "anteriores.h"

#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QThread>
#include <QTimer>

#include <memory>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shobjidl.h>

using namespace Qt::StringLiterals;

namespace {

// El cerrojo que ponía el programa con su nombre anterior mientras estaba abierto.
bool anteriorAbierto()
{
	const HANDLE abierto = OpenMutexW(SYNCHRONIZE, FALSE, L"TransmisionAbierta");
	if (abierto)
		CloseHandle(abierto);
	return abierto != nullptr;
}

// En otro hilo: con videos recibidos puede tardar, y la ventana no debe quedar muda.
QString traer(const QString &carpeta, const QString &anterior)
{
	QString motivo;
	QProgressDialog espera(u"Trayendo tus ajustes anteriores…"_s, QString(), 0, 0);
	espera.setWindowTitle(u"Centralive"_s);
	espera.reset();
	QTimer aparecer;
	aparecer.setSingleShot(true);
	QObject::connect(&aparecer, &QTimer::timeout, &espera, &QWidget::show);
	aparecer.start(800);
	QEventLoop bucle;
	const std::unique_ptr<QThread> hilo(
		QThread::create([&] { motivo = Anteriores::traer(carpeta, anterior); }));
	QObject::connect(hilo.get(), &QThread::finished, &bucle, &QEventLoop::quit);
	hilo->start();
	bucle.exec(QEventLoop::ExcludeUserInputEvents);
	hilo->wait();
	return motivo;
}

bool reintentar(const QString &texto)
{
	QMessageBox aviso(QMessageBox::Warning, u"Centralive"_s, texto);
	QPushButton *otra = aviso.addButton(u"Reintentar"_s, QMessageBox::AcceptRole);
	aviso.addButton(u"Cerrar"_s, QMessageBox::RejectRole);
	aviso.exec();
	return aviso.clickedButton() == otra;
}

} // namespace

void ponerIdentidad()
{
	SetCurrentProcessExplicitAppUserModelID(L"Centralive.Centralive");
}

bool traerAjustesAnteriores(const QString &carpeta)
{
	const QString anterior = QFileInfo(carpeta).dir().filePath(QLatin1StringView(Anteriores::nombreAnterior));
	// Dos aperturas a la vez: la segunda espera y ya los encuentra.
	const HANDLE turno = CreateMutexW(nullptr, FALSE, L"CentraliveTrayendoAjustes");
	if (turno)
		WaitForSingleObject(turno, INFINITE);
	bool seguir = true;
	while (seguir && Anteriores::hacenFalta(carpeta, anterior)) {
		QString texto;
		if (anteriorAbierto())
			texto = u"«Transmisión», el nombre anterior de este programa, está abierto. Ciérralo para traer tus "
					"ajustes."_s;
		else if (const QString motivo = traer(carpeta, anterior); !motivo.isEmpty())
			texto = u"%1\n\nTus ajustes anteriores siguen donde estaban, sin cambios."_s.arg(motivo);
		else
			break;
		seguir = reintentar(texto);
	}
	if (turno) {
		ReleaseMutex(turno);
		CloseHandle(turno);
	}
	return seguir;
}
