#pragma once

#include "canal_youtube.h"

#include <QImage>
#include <QWidget>

class QDialog;
class QLabel;
class QPushButton;
class QRadioButton;
class Ventana;

// Elegir la miniatura: arrastrada encima, con el explorador o de las imágenes que ya
// están en el programa. La comprueba y la ajusta en otro hilo.
class SelectorMiniatura : public QWidget {
public:
	SelectorMiniatura(Ventana &ventana, CanalYoutube &canal, const QString &actual, QWidget *parent = nullptr);

	void cargar(const QString &ruta);
	bool ocupado() const { return ocupado_; }
	bool tiene() const { return !actual_.isEmpty() || !hecha_.datos.isEmpty(); }
	// Guarda la nueva, si la hay, y devuelve el nombre del archivo.
	QString archivo();
	std::function<void()> alCambiar;

protected:
	void dragEnterEvent(QDragEnterEvent *evento) override;
	void dropEvent(QDropEvent *evento) override;
	bool eventFilter(QObject *objeto, QEvent *evento) override;

private:
	void rehacer();
	void pintar();
	void delPrograma(QPushButton *boton);

	Ventana &ventana_;
	CanalYoutube &canal_;
	QString actual_;
	MiniaturaLeida leida_;
	MiniaturaHecha hecha_;
	Encuadre encuadre_;
	QImage vista_;
	QPointF agarre_;
	bool arrastrando_ = false;
	bool ocupado_ = false;
	int vuelta_ = 0;
	QLabel *imagen_ = nullptr;
	QLabel *nota_ = nullptr;
	QWidget *forma_ = nullptr;
	QRadioButton *completa_ = nullptr;
	QRadioButton *recortar_ = nullptr;
};

enum class AlEditar { Cancelar, Guardar, Duplicar, Quitar };
AlEditar editarPrograma(QWidget *parent, Ventana &ventana, CanalYoutube &canal, const Canal::Ajustes &ajustes,
						Canal::Programa &programa, bool nuevo);
// Devuelve verdadero si hay que ponerlo.
bool editarEspecial(QWidget *parent, Ventana &ventana, CanalYoutube &canal, Canal::Programa &especial);
// «Otra miniatura»: el nombre del archivo guardado, o vacío si se canceló.
QString pedirMiniatura(QWidget *parent, Ventana &ventana, CanalYoutube &canal, const QString &ruta = {});
void mostrarGuiaCanal(QWidget *parent);
