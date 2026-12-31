#pragma once

#include "canal_youtube.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QVBoxLayout;
class Ventana;

// La sección «Canal de YouTube» de Configuración. La cuenta se conecta al momento; los
// programas y los ajustes, al pulsar Aplicar.
class PaginaCanal : public QWidget {
public:
	explicit PaginaCanal(Ventana &ventana);
	QString aplicar(); // Motivo del fallo, o vacío.

private:
	void pintarCanal();
	void pintarProgramas();
	void editar(int cual);
	void importar();
	void conectar();

	Ventana &ventana_;
	CanalYoutube &canal_;
	Canal::Ajustes copia_;
	QLabel *nombre_, *estado_;
	QPushButton *conectar_, *desconectar_, *importar_;
	QVBoxLayout *programas_;
	QLineEdit *formato_;
	QComboBox *fecha_, *sinTransmision_, *mostrar_;
	QCheckBox *preparar_, *ninos_;
	QString pintado_;
};
