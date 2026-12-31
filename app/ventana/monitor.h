#pragma once

#include "motor.h"

#include <QFrame>
#include <QLabel>
#include <QSlider>

#include <functional>

class QHBoxLayout;
class QPushButton;
class QVBoxLayout;

// Dibuja con un obs_display sobre su propia ventana (como OBSQTDisplay).
class Pantalla : public QWidget {
public:
	// «dibujar» se llama en el hilo de gráficos, con coordenadas de 1920x1080.
	explicit Pantalla(std::function<void()> dibujar, QWidget *parent = nullptr);
	// Lo que se ve donde no llega la imagen, en ABGR. Antes de mostrarla.
	void ponerFondo(uint32_t color) { fondo_ = color; }
	~Pantalla() override;
	// Antes de apagar el motor.
	void soltar();
	QPaintEngine *paintEngine() const override { return nullptr; }

protected:
	void showEvent(QShowEvent *evento) override;
	void resizeEvent(QResizeEvent *evento) override;
	void paintEvent(QPaintEvent *evento) override;

private:
	void crear();
	static void pintar(void *param, uint32_t cx, uint32_t cy);

	std::function<void()> dibujar_;
	uint32_t fondo_ = 0xFF000000;
	obs_display_t *display_ = nullptr;
};

// Controles de video bajo un monitor.
class Transporte : public QWidget {
public:
	Transporte(Motor &motor, QWidget *parent = nullptr);
	// Entrada nula: se oculta.
	void mostrar(const QUuid &entrada);

private:
	void actualizar();

	Motor &motor_;
	QUuid entrada_;
	QSlider *barra_;
	QPushButton *reproducir_;
	QLabel *transcurrido_;
	QLabel *restante_;
	QPushButton *cual_ = nullptr;
};

// Cabecera de color, imagen 16:9 y, debajo, lo que cada salida necesite.
class Monitor : public QFrame {
public:
	Monitor(const QString &titulo, const char *color, Motor &motor, std::function<void()> dibujar);
	void mostrar(const QString &nombre, const QUuid &entrada);
	// En pantallas bajas la imagen se achica (sin deformarse) para dejar sitio abajo.
	void limitarAlto(int alto);
	QVBoxLayout *pie() const { return pie_; }
	// Algo más, debajo de todo.
	void agregarFranja(QWidget *franja);
	// Un botón pequeño en la cabecera.
	QPushButton *botonCabecera(const QString &texto, const QString &ayuda);
	Pantalla *pantalla() const { return pantalla_; }

protected:
	void resizeEvent(QResizeEvent *evento) override;

private:
	int limite_ = QWIDGETSIZE_MAX;
	Pantalla *pantalla_;
	QLabel *nombre_;
	QHBoxLayout *cabecera_;
	Transporte *transporte_;
	QVBoxLayout *pie_;
};
