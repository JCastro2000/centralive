#pragma once

#include "biblia.h"
#include "letra_panel.h"

#include <QJsonObject>

class QAction;
class QComboBox;
class QSettings;

class PanelBiblia : public PanelLetra {
public:
	PanelBiblia(Motor &motor, const QString &carpeta, const Dialogos &dialogos, QSettings &ajustes);
	void paso(int sentido) override;
	void actualizar() override;
	int cuantas() const { return int(biblias_.nombres().size()); }
	// Para los teléfonos, en la versión elegida aquí: los versículos de una cita o de una
	// búsqueda, y ponerlos.
	QJsonObject buscarRemoto(const QString &texto);
	QString ponerRemoto(const Cita &cita);
	// La versión elegida; nulo si no hay ninguna.
	const Biblia *elegida() { return biblia(); }
	bool conVersion() const;

private:
	void elegir(int resultado) override;
	void buscar(const QString &texto) override;
	void ir(int parte) override;
	const Biblia *biblia();
	// Pone el trozo de ese versículo y enseña su capítulo en la lista.
	void mostrar(const Cita &cita, int trozo = 0);
	void listarCapitulo();
	void listarVersiones();
	void importar();
	// La vista previa: nombre, qué trae, unos versículos y lo que falta.
	void previsualizar(const Biblia &biblia);

	const Dialogos &dialogos_;
	QSettings &ajustes_;
	Biblias biblias_;
	Cita cita_; // Lo elegido; libro 0 si todavía nada.
	int trozo_ = 0;
	QList<Cita> halladas_;
	QComboBox *version_ = nullptr;
	QAction *conVersion_ = nullptr;
	QWidget *vacio_ = nullptr;
	QAction *quitarVersion_ = nullptr;
	QPushButton *verCapitulo_ = nullptr;
	// El rango citado; 0 si se ve el capítulo entero.
	int desde_ = 0, hasta_ = 0;
	// Mueve al versículo que sigue o antecede sin salirse del rango.
	bool otroVersiculo(const Biblia &biblia, Cita &cita, int sentido) const;
};
