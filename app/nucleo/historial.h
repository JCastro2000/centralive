#pragma once

#include "sesion.h"

// Deshacer y rehacer con copias enteras de la bóveda. No se guarda.
class Historial {
public:
	static constexpr int maximo = 100;

	explicit Historial(Sesion &sesion) : sesion_(sesion) {}

	// Se llama después de cada acción, con la bóveda como estaba antes. Si no cambió
	// nada no se anota. Lo que se podía rehacer se pierde.
	void anotar(const QString &accion, const Proyecto &antes);

	bool puedeDeshacer() const { return !deshacer_.isEmpty(); }
	bool puedeRehacer() const { return !rehacer_.isEmpty(); }
	// Nombre de la acción; vacío si no hay.
	QString nombreDeshacer() const { return puedeDeshacer() ? deshacer_.last().accion : QString(); }
	QString nombreRehacer() const { return puedeRehacer() ? rehacer_.last().accion : QString(); }

	// Devuelven el motivo del rechazo, o vacío si se hizo.
	QString deshacer();
	QString rehacer();

private:
	struct Paso {
		QString accion;
		Proyecto proyecto;
	};

	QString pasar(QList<Paso> &desde, QList<Paso> &hacia);

	Sesion &sesion_;
	QList<Paso> deshacer_;
	QList<Paso> rehacer_;
};
