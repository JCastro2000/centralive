#pragma once

#include "motor.h"

#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>

#include <array>
#include <atomic>
#include <memory>

class Medidor;
class Pantalla;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class QVBoxLayout;
class Ventana;

// El asistente para preparar un PC: cámaras, sala, mesa, YouTube y resumen. Nada cambia
// hasta pulsar «Terminar», y el resumen dice antes qué se va a cambiar. Los aparatos solo
// se abren al llegar a su paso.
class Asistente : public QWidget {
public:
	enum Paso { Camaras, Sala, Mesa, YouTube, Listo, pasos };

	explicit Asistente(Ventana &ventana);
	~Asistente() override;

	std::function<void()> alCerrar;
	Paso paso() const { return paso_; }
	void ir(Paso paso);
	// Lo que se hará al terminar, una línea por cambio.
	QStringList cambios() const;
	// Lo que quedará sin preparar.
	QStringList faltan() const;
	void terminar();
	// Cuántas cámaras y micrófonos tiene abiertos ahora.
	int camarasAbiertas() const;
	bool microfonoAbierto() const { return microfono_ != nullptr; }

private:
	struct Camara {
		QString id;
		QString nombre;  // El que se le pondrá.
		QString aparato; // Cómo la llama Windows.
		QUuid entrada;   // La que ya la usa, si la hay.
		bool marcada = false;
		bool deRed = false;
		obs_source_t *fuente = nullptr;
		bool mostrando = false;
		QElapsedTimer abierta;
		Pantalla *vista = nullptr;
		QLabel *estado = nullptr;
		QPushButton *reintentar = nullptr;
		QCheckBox *marca = nullptr;
	};
	struct Monitor {
		QString id;
		QString nombre;
		bool principal = false;
	};

	QWidget *armarCamaras();
	QWidget *armarSala();
	QWidget *armarMesa();
	QWidget *armarYouTube();
	QWidget *armarListo();
	void llenarCamaras();
	// Las listas de «cuál es la PTZ» y «cuál es la general».
	void llenarRoles();
	void elegirRol(QString &rol, QString &otro, const QString &elegido);
	// La clave si todavía vale (cámara marcada o entrada que existe); vacía si no.
	QString rolPuesto(const QString &clave) const;
	QString nombreDeRol(const QString &clave) const;
	void buscarPtz();
	void abrirCamara(Camara &c);
	void cerrarCamara(Camara &c);
	void cerrarCamaras();
	void abrirMicrofono();
	void cerrarMicrofono();
	void tono();
	void escribirResumen();
	void atender();
	QString nombreDeSalida(const QString &id) const;

	Ventana &ventana_;
	Motor &motor_;
	Paso paso_ = Camaras;
	std::array<bool, pasos> omitido_{};
	std::array<bool, pasos> visto_{};
	QList<QLabel *> marcas_;
	QStackedWidget *paginas_ = nullptr;
	QPushButton *atras_ = nullptr, *omitir_ = nullptr, *siguiente_ = nullptr;
	QTimer reloj_;

	QList<std::shared_ptr<Camara>> camaras_;
	QWidget *rejilla_ = nullptr;

	QList<Monitor> monitores_;
	QString monitor_;
	bool abrirSala_ = true;
	// El retorno: se propone si queda una pantalla libre, hasta que se toque.
	void proponerRetorno();
	QString retornoMonitor_;
	bool retorno_ = false;
	bool retornoTocado_ = false;
	class QCheckBox *casillaRetorno_ = nullptr;
	class QComboBox *listaRetorno_ = nullptr;

	QString entradaMesa_, salidaMesa_, audifonos_;
	QComboBox *entrada_ = nullptr;
	Medidor *medidor_ = nullptr;
	QLabel *llega_ = nullptr, *acople_ = nullptr, *oido_ = nullptr;
	obs_source_t *microfono_ = nullptr;
	std::atomic<float> pico_ = 0;
	QElapsedTimer conSonido_;
	std::unique_ptr<SalidaDeAudio> tono_;
	QTimer finTono_;

	QLineEdit *clave_ = nullptr;
	// Los roles: identificador del aparato, o el de la entrada que ya estaba.
	QString ptz_, general_, ptzAntes_, generalAntes_;
	QComboBox *comboPtz_ = nullptr, *comboGeneral_ = nullptr;
	QLineEdit *ptzIp_ = nullptr;
	int ptzPuerto_ = 5678;
	QString ptzTipo_;
	QLabel *resumen_ = nullptr;
};
