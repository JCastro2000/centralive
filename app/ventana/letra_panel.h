#pragma once

#include "himnos.h"
#include "motor.h"

#include <QWidget>

#include <functional>

struct Dialogos;
class QLabel;
class QAction;
class QLineEdit;
class QListWidget;
class QMenu;
class QPushButton;
class QVBoxLayout;

// Lo común de las pestañas que ponen letra: la lista de partes y Anterior, Siguiente y
// Quitar.
class PanelLetra : public QWidget {
public:
	PanelLetra(Motor &motor, const QString &nombre);
	// A qué salidas va.
	std::function<QList<QUuid>()> destinos;
	// Se llama cuando esta pestaña pone algo: desde entonces las teclas son suyas.
	std::function<void()> alPoner;
	virtual void paso(int sentido) = 0;
	// Deja el cursor en el campo de búsqueda.
	void escribir();
	// Vuelve a poner lo que está puesto, con los destinos o el texto de ahora.
	void repetir();
	// Marca la parte que se está viendo y enciende los botones que valen.
	virtual void actualizar();

protected:
	void poner(const Letra &letra);
	// Falso si no hay ningún destino marcado: se avisa.
	bool hayDestino();
	void avisar(const QString &texto);
	void resizeEvent(QResizeEvent *evento) override;
	// El campo, la lista de resultados y la de partes, y los botones de abajo.
	void armar(const QString &pista);

	Motor &motor_;
	// Lo que va en la zona que se desplaza, y lo de abajo, que siempre se ve.
	QVBoxLayout *filas_ = nullptr;
	QVBoxLayout *abajo_ = nullptr;
	// Lo que se usa poco va en el menú del engranaje, junto al campo: así no quita alto.
	QMenu *ajustesMenu_ = nullptr;
	QAction *accion(const QString &texto, const QString &nombre);
	QLineEdit *campo_ = nullptr;
	QLabel *aviso_ = nullptr;
	QLabel *titulo_ = nullptr;
	QListWidget *resultados_ = nullptr;
	QListWidget *partes_ = nullptr;
	QPushButton *anterior_ = nullptr;
	QPushButton *siguiente_ = nullptr;
	QPushButton *quitar_ = nullptr;
	int actual_ = -1;
	// Lo último que puso esta pestaña.
	Letra puesta_;
	bool alAire() const { return motor_.hayLetra() && motor_.letra() == puesta_; }
	virtual void elegir(int resultado) = 0;
	virtual void buscar(const QString &texto) = 0;
	virtual void ir(int parte) = 0;
};

class PanelHimnos : public PanelLetra {
public:
	// «carpeta» es la de los datos del programa.
	PanelHimnos(Motor &motor, const QString &carpeta, const Dialogos &dialogos);
	void paso(int sentido) override;
	void actualizar() override;
	const Himnario &himnario() const { return himnario_; }
	// Desde un teléfono: esa parte de ese himno. Vacío si se puso.
	QString ponerRemoto(int numero, int parte);
	// El elegido; 0 si ninguno.
	int numero() const { return numero_; }
	// Lo elige y pone su primera parte. Falso si no está.
	bool ponerNumero(int numero);

private:
	void elegir(int resultado) override;
	void buscar(const QString &texto) override;
	void ir(int parte) override;
	// Carga el himno en la lista de partes, sin ponerlo.
	void cargar(int numero);
	void importar();
	void editar(int numero);
	// Tras corregir, quitar o importar.
	void revisar(int numero);

	const Dialogos &dialogos_;
	Himnario himnario_;
	int numero_ = 0;
	QList<Parte> lista_;
	QWidget *vacio_ = nullptr;
	QAction *editar_ = nullptr;
	QAction *importar_ = nullptr;
	QPushButton *original_ = nullptr;
	int quitado_ = 0;
};
