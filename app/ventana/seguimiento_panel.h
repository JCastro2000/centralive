#pragma once

#include "cuadros.h"
#include "seguidor.h"

#include <QElapsedTimer>
#include <QFrame>
#include <QList>
#include <QTimer>
#include <QWidget>

#include <functional>
#include <utility>

class QLabel;
class QPainter;
class QPushButton;
class QSlider;

// El seguimiento desde la ventana: lleva los cuadros de la cámara al ayudante y entrega
// las órdenes de movimiento. Es lo único que hay que conectar con la página de la cámara:
//   - «alOrdenar»: mover la cámara (la orden se repite mientras dure; parar llega una vez).
//   - «camara»: si responde, su zoom y su posición.
//   - «ponerFuente» y «verPagina» al abrir y cerrar la página.
//   - «pausar()» ANTES de mover a mano, ir a una posición o detener la cámara.
class ControlSeguimiento {
public:
	// Sin argumentos, el ayudante instalado junto al programa.
	explicit ControlSeguimiento(const QString &programa = {}, const QStringList &argumentos = {});
	~ControlSeguimiento();

	std::function<void(const Seguimiento::Mando &)> alOrdenar;
	std::function<Seguimiento::Camara()> camara;

	Seguimiento::Seguidor &seguidor() { return *seguidor_; }
	const Seguimiento::Ajustes &ajustes() const { return seguidor_->ajustes(); }
	void ponerAjustes(const Seguimiento::Ajustes &ajustes);
	void ponerFuente(obs_source_t *fuente) { captura_.ponerFuente(fuente); }
	void verPagina(bool visible) { seguidor_->mirar(visible); }
	void pausar() { seguidor_->pausar(); }
	// Qué falta instalado para seguir, o vacío.
	QString falta() const;
	// Una vuelta; la llama su reloj.
	void atender();
	// Las pruebas dan aquí los cuadros en lugar de la cámara.
	std::function<bool(QImage &)> cuadroDePrueba;

private:
	CapturaCuadros captura_;
	std::unique_ptr<Seguimiento::Seguidor> seguidor_;
	QElapsedTimer tiempo_;
	QTimer reloj_;
	qint64 pedidoEn_ = 0;
	bool tarjeta_ = true;
};

// El bloque «Seguimiento» de la página de la cámara (docs/bocetos/camara.png).
class PanelSeguimiento : public QFrame {
public:
	explicit PanelSeguimiento(ControlSeguimiento &control, QWidget *parent = nullptr);
	// Los ajustes cambiaron: hay que guardarlos. Al arrastrar, solo al soltar.
	std::function<void(const Seguimiento::Ajustes &)> alCambiarAjustes;
	// Las posiciones guardadas (memoria y nombre), para «al perder, volver a».
	std::function<QList<std::pair<int, QString>>()> posiciones;
	// Pulsado «Pausado» o «Siguiendo»; sin esto, directo al seguidor.
	std::function<void(bool)> alPedir;
	void actualizar();
	void ajustesAvanzados();

private:
	void cambiar(const std::function<void(Seguimiento::Ajustes &)> &como, bool guardar = true);
	void pedir(bool seguir);

	ControlSeguimiento &control_;
	QPushButton *pausado_, *siguiendo_, *rostro_, *cuerpo_;
	QSlider *movimiento_, *zona_;
	QLabel *procesador_ = nullptr;
	QLabel *estado_;
	QTimer reloj_;
};

// Lo que se dibuja encima de la imagen: la persona seguida, las demás y las líneas de la
// zona quieta. En el hilo de gráficos, con coordenadas de 1920x1080.
void dibujarSeguimiento(const Seguimiento::Vista &vista);
// Lo mismo con QPainter, sobre el rectángulo que ocupe la imagen.
void pintarSeguimiento(QPainter &pintor, const QRectF &imagen, const Seguimiento::Vista &vista);
// El punto de la imagen (de 0 a 1) donde se hizo clic en una «Pantalla» de ese tamaño.
std::optional<QPointF> puntoDeImagen(const QPointF &clic, const QSizeF &pantalla);
