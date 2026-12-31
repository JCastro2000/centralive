#pragma once

#include "ambiente.h"
#include "configuracion.h"

#include <QHash>
#include <QSet>
#include <QUuid>
#include <QWidget>

struct Salida;
class Ventana;
class PaginaCanal;
class QLineEdit;
class QStackedWidget;
class QVBoxLayout;
class QPushButton;
class QLabel;

// La pantalla de Configuración. Trabaja sobre una copia que solo llega al programa al
// pulsar Aplicar; las salidas y los perfiles se cambian al momento.
class PantallaConfiguracion : public QWidget {
public:
	explicit PantallaConfiguracion(Ventana &ventana);
	void mostrarSeccion(const QString &seccion);
	// Vuelve a leer lo que hay puesto y rehace las páginas.
	void recargar();
	// Vuelve a mirar qué se puede cambiar.
	void revisarBloqueo();
	bool aplicar();

	// Claves de las secciones, en el orden del menú.
	static QStringList secciones();

private:
	void armar();
	void armarPaginas();
	QWidget *pagina(const QString &seccion);
	void estiloDeLetra(QVBoxLayout *en, const Salida &salida, const QString &n);
	void buscar(const QString &texto);
	void menuPerfil();
	void llenarAtajos(const QString &accion);
	void ponerAtajo(const QString &accion, int cual, const QString &teclas);
	QHash<QString, QWidget *> filasAtajos_;
	PaginaCanal *canal_ = nullptr;
	QSet<QString> apagados_; // Los «en segundo plano» que se apagaron solos.

	void paginaAmbiente(QVBoxLayout *en);
	void paginaMidi(QVBoxLayout *en);
	void paginaActualizaciones(QVBoxLayout *en);
	void filasClickShare(class QFormLayout *f);
	void paginaRetorno(QVBoxLayout *en);
	void llenarMidi();

	Ventana &ventana_;
	Configuracion copia_;
	AjustesAmbiente ambiente_;
	// La entrada del micrófono ambiente va en el proyecto, como la mesa.
	QUuid entradaAmbiente_, entradaAmbienteAntes_;
	QHash<QString, QLabel *> filasMidi_;
	// La entrada que es la mesa va en el proyecto, pero espera a Aplicar como lo demás.
	QUuid mesa_, mesaAntes_;
	QString clave_;
	bool claveCambiada_ = false;
	QString actual_;
	QString bloqueo_;
	QStackedWidget *paginas_ = nullptr;
	QList<QPushButton *> botones_;
	QLineEdit *busqueda_ = nullptr;
	QLabel *aviso_ = nullptr;
	QLabel *error_ = nullptr;
	QPushButton *perfil_ = nullptr;
};
