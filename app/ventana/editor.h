#pragma once

#include "dialogos.h"
#include "lienzo.h"
#include "monitor.h"

#include <QElapsedTimer>
#include <QMutex>
#include <QSet>
#include <QTimer>

#include <functional>

class QCheckBox;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QSpinBox;
class QVBoxLayout;
class Editor;

// Lo que el editor necesita de la ventana.
struct EntornoEditor {
	std::function<const Proyecto &()> proyecto;
	// Guarda la copia en la bóveda como un paso de deshacer. Falso si no se pudo.
	std::function<bool(const Entrada &)> aplicar;
	std::function<void()> previsualizar;
	// Dónde está al aire, en palabras; vacío si en ningún sitio.
	std::function<QString()> alAire;
	std::function<void()> cerrar;
};

// Las composiciones de partida.
QStringList nombresDePlantillas();
QList<Pieza> piezasDePlantilla(const QString &nombre, const Proyecto &proyecto,
							   const QList<Motor::Camara> &camaras);

// El lienzo: enseña la copia, dibuja la selección y las guías y atiende el ratón.
class LienzoEditor : public Pantalla {
public:
	// Lo que se ve alrededor del lienzo, en sus píxeles, para agarrar lo que sobresale.
	static constexpr int margen = 96;

	LienzoEditor(Editor &editor, Motor &motor);
	~LienzoEditor() override;
	// De píxeles del lienzo de 1920x1080 a posición en el control, y al revés.
	QPointF aControl(const QPointF &punto) const;
	QPointF aLienzo(const QPointF &posicion) const;

	struct Marca {
		bool hay = false;
		QRect caja;
		int giro = 0;
		bool bloqueada = false;
		bool recortando = false;
		Guias guias;
		// Lo que mide un píxel de la pantalla en el lienzo.
		float pixel = 2;
	};
	void marcar(const Marca &marca);
	Marca marca() const;

protected:
	void mousePressEvent(QMouseEvent *evento) override;
	void mouseMoveEvent(QMouseEvent *evento) override;
	void mouseReleaseEvent(QMouseEvent *evento) override;
	void mouseDoubleClickEvent(QMouseEvent *evento) override;
	void dragEnterEvent(QDragEnterEvent *evento) override;
	void dragMoveEvent(QDragMoveEvent *evento) override;
	void dropEvent(QDropEvent *evento) override;

private:
	void pintarMarca();

	Editor &editor_;
	mutable QMutex mutex_;
	Marca marca_;
};

// La pantalla de una composición. Trabaja con una copia: lo que está al aire solo
// cambia al aplicar.
class Editor : public QWidget {
public:
	Editor(Motor &motor, Dialogos &dialogos, EntornoEditor entorno, const Entrada &composicion);
	~Editor() override;

	const Entrada &copia() const { return copia_; }
	bool hayCambios() const { return copia_ != aplicada_; }
	QUuid elegida() const { return elegida_; }
	void elegir(const QUuid &pieza);
	// Donde se ve la pieza en el lienzo, sin contar el giro.
	QRect caja(const QUuid &pieza) const;
	LienzoEditor &lienzo() { return *lienzo_; }

	void deshacer();
	void rehacer();
	bool aplicar();
	// Pregunta si quedan cambios. Falso si hay que quedarse.
	bool puedeCerrar();
	void soltar();

	// Desde el lienzo. Las posiciones van en píxeles del lienzo.
	enum class Modo { Nada, Mover, Escalar, Recortar };
	void pulsar(const QPointF &punto, Qt::KeyboardModifiers teclas, double pixel);
	void arrastrar(const QPointF &punto, Qt::KeyboardModifiers teclas, double pixel);
	void soltarRaton();
	void dobleClic(const QPointF &punto);
	// Cursor para ese punto.
	Qt::CursorShape cursorEn(const QPointF &punto, Qt::KeyboardModifiers teclas, double pixel) const;
	void agregarArchivos(const QStringList &rutas);
	void agregarDeBoveda(const QUuid &entrada);

protected:
	void keyPressEvent(QKeyEvent *evento) override;

private:
	QWidget *armarCabecera();
	QWidget *armarLista();
	QWidget *armarCentro();
	QWidget *armarPropiedades();
	void armarMenuAgregar(QPushButton *boton);

	const Pieza *pieza(const QUuid &id) const;
	int indice(const QUuid &id) const;
	QSize contenidoDe(const Pieza &pieza) const;
	QRect cajaDe(const Pieza &pieza) const;
	// Las asas de la pieza elegida bajo ese punto; 0 si ninguna.
	int asaEn(const QPointF &punto, double pixel) const;
	QUuid piezaEn(const QPointF &punto) const;
	QList<QRect> otrasCajas(const QUuid &sin) const;

	// Cambia la copia como un paso de deshacer.
	void cambiar(const std::function<void(Entrada &)> &modificar);
	// Lo mismo sobre la pieza elegida.
	void cambiarPieza(const std::function<void(Pieza &)> &modificar);
	// Sobre la elegida, con su rectángulo ya puesto en lo que se ve.
	void cambiarGeometria(const std::function<void(Pieza &)> &modificar);
	void agregarPieza(Pieza pieza);
	void quitarElegida();
	void duplicarElegida();
	void ordenar();
	void ubicar(const QRect &rectangulo);
	void ponerRecorte(int lado, int valor);
	void editarTexto();
	void cambiarArchivo();
	void usarPlantilla(const QString &nombre);

	void montar();
	// Al arrastrar: como mucho unas 60 veces por segundo, y siempre con lo último.
	void montarPronto();
	void refrescar();
	void refrescarLista();
	void refrescarPropiedades();
	void refrescarMarca(const Guias &guias = {});
	void vigilar();

	Motor &motor_;
	Dialogos &dialogos_;
	EntornoEditor entorno_;
	Entrada copia_;
	Entrada aplicada_;
	QList<Entrada> deshacer_;
	QList<Entrada> rehacer_;
	QUuid elegida_;
	// Las recién agregadas cuyo tamaño todavía no se sabe.
	QSet<QUuid> porAjustar_;

	Modo modo_ = Modo::Nada;
	int asa_ = 0;
	QPointF origen_;
	Entrada antesDeArrastrar_;

	LienzoEditor *lienzo_ = nullptr;
	QListWidget *lista_ = nullptr;
	QListWidget *boveda_ = nullptr;
	QWidget *propiedades_ = nullptr;
	QLabel *titulo_ = nullptr;
	QLabel *estado_ = nullptr;
	QLabel *nombrePieza_ = nullptr;
	QPushButton *deshacer2_ = nullptr;
	QPushButton *rehacer2_ = nullptr;
	QPushButton *aplicar_ = nullptr;
	QPushButton *recortar_ = nullptr;
	// X, Y, ancho, alto y giro.
	QSpinBox *medidas_[5]{};
	// Izquierda, arriba, derecha y abajo, como se ven.
	QSpinBox *recortes_[4]{};
	QCheckBox *visible_ = nullptr;
	QCheckBox *bloqueada_ = nullptr;
	QCheckBox *estirar_ = nullptr;
	QWidget *filaSonido_ = nullptr;
	QCheckBox *sonido_ = nullptr;
	QCheckBox *repetir_ = nullptr;
	QSpinBox *volumen_ = nullptr;
	QPushButton *contenido_ = nullptr;
	bool llenando_ = false;
	QTimer reloj_;
	QTimer montaje_;
	QElapsedTimer montado_;
};
