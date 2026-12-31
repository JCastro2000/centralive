#pragma once

#include "monitor.h"
#include "sala_logica.h"

#include <QObject>
#include <QSettings>
#include <QTimer>

class QMenu;

// La salida de la sala, o la de retorno, a pantalla completa. Si su monitor desaparece se
// cierra y avisa; vuelve sola cuando reaparece. Nunca salta a otro. La sala puede ir
// también en una ventana normal, para que ClickShare la comparta (sala_ventana.cpp).
class SalidaSala : public QObject {
public:
	// En «ajustes» se recuerdan el monitor y si se abre al iniciar. Sirve para la sala
	// y para las salidas que se agreguen.
	SalidaSala(Motor &motor, QWidget *operador, QSettings &ajustes, const QUuid &salida = Salidas::sala,
			   const QString &nombre = QStringLiteral("Sala"));
	~SalidaSala() override;

	// Las pruebas ponen y quitan monitores sin tenerlos: si está, manda sobre los de Windows.
	static inline std::function<QList<PantallaDisponible>()> simuladas;
	std::function<void(const QString &)> alAviso;
	std::function<void()> alCambiar;
	// El «monitor» que se recuerda cuando va en una ventana.
	static inline const QString enVentana = QStringLiteral("ventana");
	// Si hay algo al aire en ella, cerrar la ventana pregunta con «confirmarCierre».
	std::function<bool()> enUso;
	std::function<bool()> confirmarCierre;
	std::function<void()> alAyuda; // Cómo usarla con ClickShare.
	// Lo que se escribe bajo el número de cada monitor al identificarlos.
	std::function<QString(const QString &monitor)> rotulo;
	bool enModoVentana() const;
	bool minimizada() const;
	// Delante de todo unos segundos, para elegirla en ClickShare. Vuelve detrás sola o al
	// volver al programa.
	void traerAlFrente(int ms = 8000);
	void devolverAtras();
	bool delante() const { return delante_; }
	// Tras cambiar la resolución del lienzo.
	void ajustar();

	bool visible() const { return ventana_ != nullptr; }
	// Rellena el menú con los monitores conectados.
	void llenarMenu(QMenu &menu);
	// Con «enPrincipal» falso la principal se rechaza.
	void abrirEn(const QString &id, bool enPrincipal);
	void cerrar();
	// Recupera el monitor recordado; la abre si así se pidió. Nunca en el principal.
	void iniciar();
	bool abrirAlIniciar() const;
	void ponerAbrirAlIniciar(bool abrir);
	// El monitor recordado, aunque la sala esté cerrada. Vacío si no hay.
	QString monitorRecordado() const;
	// Lo recuerda sin abrirla.
	void recordar(const QString &id);
	// Un número grande en cada monitor, y se quitan solos.
	QList<QWidget *> identificar(int ms = 3000);
	QWidget *ventana() const;

	static QList<PantallaDisponible> disponibles();
	static QString identificador(const class QScreen *pantalla);

private:
	void revisar();
	void quitarVentana();
	void revisarModoVentana();
	void colocarVentana();
	// Si algo la minimizó, vuelve detrás sin quitar el foco.
	void restaurar();

	QString clave(const char *nombre) const;

	Motor &motor_;
	const QUuid salida_;
	const QString nombre_;
	QWidget *operador_;
	QSettings &ajustes_;
	EleccionSala eleccion_;
	Pantalla *ventana_ = nullptr;
	QTimer vigilar_, atras_;
	bool delante_ = false;

protected:
	bool eventFilter(QObject *objeto, QEvent *evento) override;
};
