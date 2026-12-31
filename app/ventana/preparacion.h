#pragma once

#include "canal_youtube.h"
#include "transmitir.h"
#include "vigia_imagen.h"

#include <QElapsedTimer>
#include <QPointer>
#include <QStringList>

class QLabel;
class QPushButton;
class Ventana;
class PaginaPreparacion;

// La lista de preparación: la página que se ve al abrir, el indicador de la barra y el
// canal de YouTube. Usa las mismas comprobaciones que «Antes de transmitir».
class Preparacion : public QObject {
public:
	explicit Preparacion(Ventana &ventana);
	~Preparacion() override;

	CanalYoutube &canal() { return *canal_; }
	VigiaImagen &vigia() { return *vigia_; }
	QPushButton *indicador();
	// Solo lo llama el programa de verdad: conecta con YouTube y decide si mostrarse.
	void iniciar();
	void mostrar();
	void ocultar(); // «Ir al programa».
	bool abierta() const;
	void refrescar();
	// Para que las pruebas no esperen.
	int esperaAvisoMs = 8000;

	// Lo del canal, al final de las comprobaciones de la ventana.
	void agregarComprobaciones(QList<Comprobacion> &lista);
	// Los archivos que faltan; de fondo no se mira el disco a cada momento.
	QStringList faltan(bool deFondo);

protected:
	bool eventFilter(QObject *objeto, QEvent *evento) override;

private:
	QList<Comprobacion> pasos();
	void pintarIndicador(int hechos, int total);
	void probarInternet(const Comprobacion &c);
	void mostrarSiHaceFalta();
	void elegirTransmision();
	void menuPrograma(QPushButton *boton);
	void especial(const Canal::Programa &base);
	void editarTitulo();
	void otraMiniatura(const QString &ruta = {});
	void avisarSiFalla(const QString &motivo);

	Ventana &ventana_;
	CanalYoutube *canal_;
	VigiaImagen *vigia_;
	QPointer<PaginaPreparacion> pagina_;
	QPointer<QPushButton> indicador_;
	QPointer<QWidget> antes_; // Lo que había en el centro.
	QTimer reloj_;
	QStringList faltan_;
	QElapsedTimer faltanHace_, internetHace_;
	bool internetBien_ = true;
	QString internetTexto_;
	bool probandoInternet_ = false;
	bool huboCierre_ = false;
	bool tocado_ = false; // La persona ya hizo algo.
	bool iniciada_ = false;

	friend class PaginaPreparacion;
};
