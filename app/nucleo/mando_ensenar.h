#pragma once

#include <QList>
#include <QString>

// «Enseñar este control»: se pide mover o pulsar cada cosa de un control que no se
// reconoce (o se reconoce mal) y con las respuestas se arma su asignación de SDL.
namespace Mando {

// Lo que entrega un control sin traducir.
struct Crudo {
	QList<int> ejes;    // De -32768 a 32767.
	QList<bool> botones;
	QList<int> sombreros; // Bits: 1 arriba, 2 derecha, 4 abajo, 8 izquierda.
	bool operator==(const Crudo &) const = default;
};

class Ensenanza {
public:
	static constexpr int botonMs = 200; // Un gatillo puede dar botón antes que recorrido.

	struct Paso {
		const char *clave; // La de SDL: «leftx», «a», «dpup»…
		const char *texto;
	};
	static const QList<Paso> &pasos();

	// «reposo»: con todo suelto.
	void empezar(const Crudo &reposo);
	int paso() const { return paso_; }
	bool terminado() const { return paso_ >= pasos().size(); }
	// Falso mientras haya que soltar lo del paso anterior.
	bool esperando() const { return !soltar_; }
	// Con cada lectura. Verdadero si ha cambiado de paso.
	bool mirar(const Crudo &ahora, qint64 ms);
	void saltar();
	void atras();
	// Cuántas cosas se han enseñado.
	int ensenadas() const;
	// La asignación para SDL; vacía si no se enseñó nada.
	QString asignacion(const QString &guid, const QString &nombre) const;

private:
	bool libre(const Crudo &c) const;
	void avanzar(const QString &elemento);

	Crudo reposo_;
	QList<QString> hechos_;
	int paso_ = 0;
	bool soltar_ = false;
	int boton_ = -1;
	qint64 desde_ = 0;
};

} // namespace Mando
