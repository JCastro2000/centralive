#pragma once

#include "motor.h"

#include <QFrame>
#include <QSettings>
#include <QTimer>

#include <functional>

struct Dialogos;
class PanelBiblia;
class PanelHimnos;
class PanelLetra;
class QHBoxLayout;
class QCheckBox;
class QStackedWidget;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;

// El aviso de un vehículo, en el color y el tamaño elegidos.
QImage pintarAvisoPatente(const QString &texto, const QString &patente, int tamano);

// El panel entre la bóveda y el mezclador, con las pestañas «Himnos», «Biblia» y «Patente»; las de
// Cámara y Orden se agregan a su lado.
//
// Las patentes son datos de personas: solo viven en este objeto, mientras el programa
// está abierto. No van al disco ni al registro.
class PanelLateral : public QFrame {
public:
	static constexpr int largoMaximo = 12;
	static constexpr int recientesMaximo = 5;

	// En «ajustes» se guardan la esquina, el tamaño, la duración y el texto, y los destinos
	// de la letra. «carpeta» es la de los datos del programa.
	PanelLateral(Motor &motor, QSettings &ajustes, const QString &carpeta, const Dialogos &dialogos);
	// Las casillas de destino de la letra: (id, nombre) de cada salida.
	void ponerSalidas(const QList<std::pair<QUuid, QString>> &salidas);
	QList<QUuid> destinos() const;
	// Otra pestaña con su página, antes de plegar; después de las de letra y la patente.
	void agregarPestana(const QString &texto, const QString &nombre, QWidget *pagina);
	// Si hay una patente escrita en el campo.
	bool hayEscrita() const;
	// Anterior o siguiente de lo último que puso letra.
	void pasoLetra(int sentido);
	// Abre la pestaña de himnos y deja el cursor en el campo.
	void buscarHimno();
	PanelHimnos &himnos() { return *himnos_; }
	PanelBiblia &biblia() { return *biblia_; }
	// Abre la pestaña de la Biblia y deja el cursor en el campo.
	void buscarVersiculo();
	// Lo que dicen las pestañas de letra según lo que se ve.
	void actualizarLetras();
	void plegar(bool plegado);
	bool plegado() const { return plegado_; }
	// Se llama al pulsar el botón de plegar.
	std::function<void(bool)> alPlegar;
	// Falso si la sala no está en ninguna pantalla: se dice en el panel.
	std::function<bool()> salaAbierta;
	// Abre el panel y deja el cursor en el campo.
	void escribir();
	// Muestra lo escrito. Falso si no vale.
	bool mostrar();
	void quitar();
	// Desde un teléfono, sin tocar lo que se esté escribiendo aquí. Vacío si se puso.
	QString mostrarRemota(const QString &patente);
	const QString &puesta() const { return puesta_; }
	// Lo que queda, en milisegundos; -1 si está hasta que se quite; 0 si no está.
	qint64 restanteMs() const;
	const QStringList &recientes() const { return recientes_; }

private:
	void abrir();
	void mostrarPestana(int cual);
	void componer(bool enSala);
	// Vacío si se puso en la sala; si no, por qué no vale.
	QString ponerPatente(const QString &patente);
	// Tras un botón, el teclado vuelve a los atajos.
	void soltarTeclado();
	void actualizar();

	Motor &motor_;
	QSettings &ajustes_;
	QStringList recientes_;
	QString puesta_; // La patente que está en la sala.
	QTimer fin_;
	bool plegado_ = false;
	QWidget *abierto_ = nullptr;
	QStackedWidget *paginas_ = nullptr;
	QList<QPushButton *> pestanas_;
	QHBoxLayout *filaPestanas_ = nullptr;
	int paginaPatente_ = 0;
	QWidget *casillas_ = nullptr;
	QList<std::pair<QUuid, QString>> salidas_;
	QList<QCheckBox *> destinos_;
	PanelHimnos *himnos_ = nullptr;
	PanelBiblia *biblia_ = nullptr;
	PanelLetra *dueno_ = nullptr;
	QPushButton *cerrado_ = nullptr;
	QLineEdit *patente_ = nullptr;
	QLineEdit *texto_ = nullptr;
	QLabel *vista_ = nullptr;
	QLabel *error_ = nullptr;
	QLabel *restante_ = nullptr;
	QLabel *sinSala_ = nullptr;
	QPushButton *mostrar_ = nullptr;
	QPushButton *quitar_ = nullptr;
	QList<QPushButton *> usadas_;
	QComboBox *esquina_ = nullptr;
	QComboBox *tamano_ = nullptr;
	QComboBox *duracion_ = nullptr;
};
