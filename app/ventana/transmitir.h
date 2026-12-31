#pragma once

#include <QList>
#include <QString>

#include <functional>

class QWidget;

struct Comprobacion {
	QString titulo;
	QString detalle;
	bool bien = true;
	// Sin ella no se puede transmitir.
	bool imprescindible = false;
	// Botón que lleva al sitio donde se arregla; vacío si no hay.
	QString boton;
	std::function<void()> ir;
	// Si tarda, se muestra «Comprobando…» hasta que responda con si va bien y el
	// detalle; mientras tanto no se puede empezar.
	std::function<void(std::function<void(bool, const QString &)>)> probar;
	// Para la página de preparación, que usa las mismas.
	QString clave;            // Para ordenarlas y reconocerlas.
	bool alPreparar = true;   // Si sale en esa página.
	bool pendiente = false;   // Todavía no se sabe.
	bool opcional = false;    // En esa página, el botón sale aunque vaya bien.
};

// Devuelve verdadero si hay que empezar. «grabar» es la casilla «Grabar también».
// Si se pulsa el botón de una comprobación, se cierra y luego se llama a su «ir».
bool antesDeTransmitir(QWidget *parent, const std::function<QList<Comprobacion>()> &comprobar,
					   const QString &accion, bool &grabar);
