#pragma once

#include "monitor.h"

#include <QImage>
#include <QMutex>
#include <QTimer>

#include <atomic>

class Ventana;
class QLabel;
class QPushButton;

// Todas las entradas a la vez, con el previo, YouTube y la sala: naranja en previo, verde
// al aire y azul en la sala. Un clic pone en previo y doble clic lanza, como en la
// bóveda. Es una sola superficie de dibujo, sin copias de las imágenes.
class VistaEntradas : public QWidget {
public:
	explicit VistaEntradas(Ventana &ventana);
	~VistaEntradas() override;

	static constexpr int porPagina = 8;
	static constexpr int arriba = 3; // Previo, YouTube y sala.

	// Vuelve a mirar qué hay y qué color lleva cada uno.
	void actualizar();
	bool soloCamaras() const { return soloCamaras_; }
	void ponerSoloCamaras(bool solo);
	int pagina() const { return pagina_; }
	void siguientePagina();
	// Las entradas de la página que se ve, en orden.
	QList<QUuid> visibles() const { return visibles_; }
	// El color de la franja del recuadro: 0 a 2 los de arriba; desde 3, las entradas.
	QColor colorDe(int recuadro) const { return colores_.value(recuadro); }
	// El centro de ese recuadro, en la superficie de dibujo.
	QPoint centroDe(int recuadro) const;
	Pantalla *superficie() const { return pantalla_; }
	std::function<void()> alCerrar;
	// Para elegir pantalla: rellena el menú de «Qué se ve».
	std::function<void(class QMenu &)> menuDePantallas;

	// Para medir lo que cuesta cada cuadro, en el procesador y en la gráfica.
	void medir(bool si);
	double msDeDibujo() const;
	double msDeGrafica() const;
	int cuadrosDibujados() const { return cuadros_; }

protected:
	bool eventFilter(QObject *objeto, QEvent *evento) override;
	void keyPressEvent(QKeyEvent *evento) override;

private:
	static QRect imagenDe(int recuadro);
	static QRect franjaDe(int recuadro);
	int recuadroEn(const QPoint &punto) const;
	void dibujar(); // En el hilo de gráficos.
	void componer();

	Ventana &ventana_;
	Pantalla *pantalla_;
	QPushButton *paginar_;
	QTimer reloj_, esperaClic_;
	bool soloCamaras_ = false;
	int pagina_ = 0;
	QList<QUuid> visibles_;
	QList<QColor> colores_;
	QStringList nombres_, detalles_;
	QString huella_;
	QUuid pendiente_, previoAntes_;

	// Lo que lee el hilo de gráficos.
	QMutex mutex_;
	QList<obs_source_t *> fuentes_; // Las escenas de las visibles.
	obs_source_t *previo_ = nullptr;
	QImage capa_;
	bool capaNueva_ = false;
	QSize base_{1920, 1080};
	std::atomic<float> nivel_ = 0; // De 0 a 1, para el medidor de YouTube.
	gs_texture_t *textura_ = nullptr;

	std::atomic<bool> medir_ = false;
	std::atomic<qint64> nsDibujo_ = 0, nsGrafica_ = 0;
	std::atomic<int> cuadros_ = 0, medidosGrafica_ = 0;
	gs_timer_t *cronometro_ = nullptr;
	gs_timer_range_t *rango_ = nullptr;
	bool cronometrando_ = false;
};
