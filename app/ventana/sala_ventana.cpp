// La sala en una ventana normal de Windows, para que la aplicación de ClickShare pueda
// compartirla sola. No lleva marco: así lo que se captura es exactamente la imagen, sin
// barra de título ni bordes, y Windows la sigue listando (está en la barra de tareas, no
// es una ventana de herramientas y no tiene dueña). ClickShare no se toca.

#include "sala.h"

#include <QGuiApplication>
#include <QScreen>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

HWND asa(const QWidget *ventana)
{
	return reinterpret_cast<HWND>(ventana->internalWinId());
}

void orden(HWND hwnd, HWND donde)
{
	SetWindowPos(hwnd, donde, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

class VentanaSala : public Pantalla {
public:
	using Pantalla::Pantalla;

protected:
	bool nativeEvent(const QByteArray &tipo, void *mensaje, qintptr *resultado) override
	{
		const MSG *m = static_cast<MSG *>(mensaje);
		// Minimizada, ClickShare se queda con la imagen congelada.
		if (m->message == WM_SYSCOMMAND && (m->wParam & 0xFFF0) == SC_MINIMIZE) {
			*resultado = 0;
			return true;
		}
		// Un clic sobre ella no le da el teclado.
		if (m->message == WM_MOUSEACTIVATE) {
			*resultado = MA_NOACTIVATE;
			return true;
		}
		return Pantalla::nativeEvent(tipo, mensaje, resultado);
	}
};

} // namespace

bool SalidaSala::enModoVentana() const
{
	return ventana_ && eleccion_.id == enVentana;
}

bool SalidaSala::minimizada() const
{
	return ventana_ && IsIconic(asa(ventana_));
}

void SalidaSala::revisarModoVentana()
{
	if (ventana_) {
		colocarVentana();
		return;
	}
	ventana_ = new VentanaSala([this] { motor_.dibujarSalida(salida_); });
	ventana_->setWindowTitle(u"Sala para ClickShare"_s);
	ventana_->setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
	ventana_->setCursor(Qt::BlankCursor);
	ventana_->setAttribute(Qt::WA_QuitOnClose, false);
	ventana_->setAttribute(Qt::WA_ShowWithoutActivating);
	ventana_->installEventFilter(this);
	const HWND hwnd = reinterpret_cast<HWND>(ventana_->winId());
	// Con botón en la barra de tareas pase lo que pase.
	SetWindowLongPtrW(hwnd, GWL_EXSTYLE, GetWindowLongPtrW(hwnd, GWL_EXSTYLE) | WS_EX_APPWINDOW);
	const DWM_WINDOW_CORNER_PREFERENCE esquinas = DWMWCP_DONOTROUND;
	DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &esquinas, sizeof(esquinas));
	// Primero al fondo, para que al mostrarse no tape al operador ni un instante.
	colocarVentana();
	orden(hwnd, HWND_BOTTOM);
	ventana_->show();
	colocarVentana();
	orden(hwnd, HWND_BOTTOM);
	vigilar_.start();
	if (alCambiar)
		alCambiar();
}

// A la resolución del lienzo si cabe en el monitor del operador; si no, la mayor 16:9.
void SalidaSala::colocarVentana()
{
	const QScreen *pantalla = QGuiApplication::primaryScreen();
	const QRect area = pantalla->geometry();
	const QSize monitor = area.size() * pantalla->devicePixelRatio();
	QSize tamano(int(motor_.configuracion().baseAncho), int(motor_.configuracion().baseAlto));
	// Las salidas se dibujan siempre en 16:9.
	tamano.setHeight(tamano.width() * 9 / 16);
	if (tamano.width() > monitor.width() || tamano.height() > monitor.height())
		tamano = QSize(16, 9).scaled(monitor, Qt::KeepAspectRatio);
	SetWindowPos(asa(ventana_), nullptr, area.x(), area.y(), tamano.width(), tamano.height(),
				 SWP_NOZORDER | SWP_NOACTIVATE);
}

void SalidaSala::restaurar()
{
	if (!minimizada())
		return;
	const HWND hwnd = asa(ventana_);
	ShowWindow(hwnd, SW_SHOWNOACTIVATE);
	orden(hwnd, HWND_BOTTOM);
	colocarVentana();
}

void SalidaSala::traerAlFrente(int ms)
{
	if (!enModoVentana())
		return;
	const HWND hwnd = asa(ventana_);
	// Por encima de todo un instante y ya sin quedarse fija, para no tapar la lista de
	// ClickShare.
	orden(hwnd, HWND_TOPMOST);
	orden(hwnd, HWND_NOTOPMOST);
	// Activa queda la primera entre las ventanas recientes.
	SetForegroundWindow(hwnd);
	delante_ = true;
	atras_.start(ms);
}

void SalidaSala::devolverAtras()
{
	if (!delante_ || !enModoVentana())
		return;
	delante_ = false;
	atras_.stop();
	const HWND hwnd = asa(ventana_);
	const bool activa = GetForegroundWindow() == hwnd;
	orden(hwnd, HWND_BOTTOM);
	// Solo si el teclado se había quedado en ella.
	if (activa && operador_)
		operador_->activateWindow();
}

void SalidaSala::ajustar()
{
	if (enModoVentana())
		colocarVentana();
}
