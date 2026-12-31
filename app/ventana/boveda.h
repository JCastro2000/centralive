#pragma once

#include "motor.h"

#include <QFrame>

#include <functional>

class QGridLayout;
class QHBoxLayout;
class QLabel;
class QMenu;
class QPushButton;
class QScrollArea;

// Lo que la bóveda le pide a la ventana.
struct AccionesBoveda {
	std::function<void(const QUuid &)> previo;
	std::function<void(const QUuid &)> lanzarHabitual;
	std::function<void(const QUuid &, const Destinos &)> lanzar;
	std::function<void(const QUuid &)> detenerAudio;
	std::function<void(const QUuid &)> sonido;
	std::function<void(const QUuid &)> repetir;
	std::function<void(const QUuid &)> ajustes;
	std::function<void()> nuevaComposicion;
	std::function<void()> verTodo;
	std::function<void(const QUuid &)> quitar;
	std::function<void(const QUuid &, int)> mover;
	std::function<void(const QStringList &)> archivos;
	// Menú de la entrada y control de su volumen, en el punto pulsado.
	std::function<void(const QUuid &, const QPoint &)> menu;
	std::function<void(const QUuid &, const QPoint &)> volumen;
	std::function<void(int)> tamano; // El operador eligió otro tamaño de recuadro.
	std::function<void()> alto;      // Cambió el sitio que hay para los recuadros.
};

class Recuadro;

// Las entradas, cada una con sus controles debajo.
class Boveda : public QFrame {
public:
	Boveda(Motor &motor, AccionesBoveda acciones, QMenu *agregar);
	// Un botón más en la cabecera, junto al título.
	void ponerBoton(QPushButton *boton);
	// Tras cambiar las entradas.
	void rehacer(const Sesion &sesion);
	// Tras cambiar lo que se ve.
	void estado(const Sesion &sesion);
	// 0 pequeños, 1 medianos, 2 grandes.
	void ponerTamano(int tamano);
	// Cuánto alto queda libre con una fila entera de recuadros y sin la línea de ayuda
	// (negativo: falta), y lo que ocupa esa línea.
	int sobra() const;
	int altoPista() const;
	void verPista(bool ver);
	// Un rótulo sobre la miniatura de algunas entradas.
	void marcar(const QHash<QUuid, QString> &marcas);

protected:
	bool eventFilter(QObject *objeto, QEvent *evento) override;
	void resizeEvent(QResizeEvent *evento) override;
	void dragEnterEvent(QDragEnterEvent *evento) override;
	void dragMoveEvent(QDragMoveEvent *evento) override;
	void dropEvent(QDropEvent *evento) override;

private:
	friend class Recuadro;
	void colocar();
	// Los recuadros que coinciden con lo que se busca.
	bool coincide(const Recuadro *recuadro) const;
	void refrescar();
	void miniaturas();
	void clic(const QUuid &id);
	void doble(const QUuid &id);

	Motor &motor_;
	AccionesBoveda acciones_;
	const Sesion *sesion_ = nullptr;
	QHBoxLayout *cabecera_ = nullptr;
	QWidget *contenedor_;
	QGridLayout *rejilla_;
	QList<Recuadro *> recuadros_;
	int columnas_ = 0;
	int tamano_ = 1;
	int ancho_ = 200;
	QSize miniatura_{198, 111};
	QString buscado_;
	QHash<QUuid, QString> marcas_;
	QScrollArea *area_ = nullptr;
	QLabel *pista_ = nullptr;
	QList<QAction *> tamanos_;
	// El primer clic de un doble clic no debe cambiar el previo.
	QTimer esperaClic_;
	QUuid pendiente_;
	QUuid previoAntes_;
};
