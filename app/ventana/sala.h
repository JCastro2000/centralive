#pragma once

#include "monitor.h"
#include "sala_logica.h"

#include <QObject>
#include <QSettings>

class QMenu;

// La salida de la sala a pantalla completa. Si su monitor desaparece se cierra y
// avisa; vuelve sola cuando reaparece. Nunca salta a otro.
class SalidaSala : public QObject {
public:
	// En «ajustes» se recuerdan el monitor y si se abre al iniciar. Sirve para la sala
	// y para las salidas que se agreguen.
	SalidaSala(Motor &motor, QWidget *operador, QSettings &ajustes, const QUuid &salida = Salidas::sala,
			   const QString &nombre = QStringLiteral("Sala"));
	~SalidaSala() override;

	std::function<void(const QString &)> alAviso;
	std::function<void()> alCambiar;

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

	QString clave(const char *nombre) const;

	Motor &motor_;
	const QUuid salida_;
	const QString nombre_;
	QWidget *operador_;
	QSettings &ajustes_;
	EleccionSala eleccion_;
	Pantalla *ventana_ = nullptr;

protected:
	bool eventFilter(QObject *objeto, QEvent *evento) override;
};
