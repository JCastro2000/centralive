#pragma once

#include "camara_control.h"

#include <QJsonObject>
#include <QMutex>
#include <QTimer>
#include <QWidget>

#include <array>
#include <optional>

class Pantalla;
class Ventana;
class QGridLayout;
class PanelSeguimiento;
class QLabel;
class QPushButton;
class QSlider;
class QStackedWidget;

// Pregunta a esas direcciones y deja elegir entre las cámaras que respondan; nada si se
// cierra sin elegir. La usan la página de la cámara y el asistente.
std::optional<DestinoPtz> elegirCamaraDeRed(QWidget *padre, const QList<DestinoPtz> &direcciones);

// La página «Cámara PTZ»: su imagen, las posiciones y el movimiento a mano.
class PaginaCamara : public QWidget {
public:
	PaginaCamara(Ventana &ventana, ControlPtz &control);
	~PaginaCamara() override;

	// Suelta todo lo que esté pulsado y para la cámara si se movía a mano.
	void soltar();
	void avisar(const QString &texto);
	// Al abrirla o cambiar la configuración.
	void actualizar();

	static constexpr int ruedaMs = 250;

protected:
	void keyPressEvent(QKeyEvent *evento) override;
	void keyReleaseEvent(QKeyEvent *evento) override;
	void focusOutEvent(QFocusEvent *evento) override;
	void showEvent(QShowEvent *evento) override;
	void hideEvent(QHideEvent *evento) override;
	bool eventFilter(QObject *objeto, QEvent *evento) override;

private:
	enum Direccion { Izquierda, Derecha, Arriba, Abajo, Acercar, Alejar, direcciones };

	void movimiento();
	bool tecla(int key, bool abajo);
	void ponerFuente(obs_source_t *fuente);
	void dibujar();
	void rehacerPosiciones();
	void menuPosicion(int memoria, QWidget *boton);
	void guardarEsta();
	void guardarEn(int memoria, const QString &nombre);
	void guardarConfiguracion(const std::function<void(Configuracion &)> &cambiar);
	void ajustes();
	void buscar();

	Ventana &ventana_;
	ControlPtz &control_;
	std::array<bool, direcciones> boton_{};
	std::array<bool, direcciones> tecla_{};
	std::array<QPushButton *, direcciones> botones_{};
	int rueda_ = 0;
	QTimer ruedaFin_;
	QTimer reloj_;
	QStackedWidget *imagen_ = nullptr;
	Pantalla *pantalla_ = nullptr;
	PanelSeguimiento *seguimiento_ = nullptr;
	// La fuente que se dibuja; la comparte con el hilo de gráficos.
	QMutex mutex_;
	obs_source_t *fuente_ = nullptr;
	QLabel *punto_ = nullptr;
	QLabel *estado_ = nullptr;
	QLabel *aviso_ = nullptr;
	QLabel *nota_ = nullptr;
	QGridLayout *posiciones_ = nullptr;
	QJsonObject pintadas_;
	QPushButton *guardar_ = nullptr;
	QSlider *velocidad_ = nullptr;
	QPushButton *alternar_ = nullptr;
	QLabel *mandoTexto_ = nullptr;
};
