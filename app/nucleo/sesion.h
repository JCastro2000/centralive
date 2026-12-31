#pragma once

#include "proyecto.h"

#include <QHash>

#include <functional>

// Lo que el motor debe hacer con un video, audio, lista, secuencia de fotos o cuenta regresiva.
enum class Orden { Reproducir, Pausar, PausarYRebobinar };

// Qué se ve en cada sitio durante el culto. No se guarda. Un id nulo significa vacío.
class Sesion {
public:
	explicit Sesion(Proyecto &proyecto) : proyecto_(proyecto) {}

	// Se llama una vez por operación, solo si algo cambió.
	std::function<void()> alCambiar;
	// Al entrar al aire o empezar a sonar, al dejar de estarlo, y al salir del previo
	// sin haber estado al aire. Siempre antes de alCambiar, y las de parar antes que
	// las de empezar. Desde ninguno de los dos avisos se debe llamar a las operaciones
	// de la sesión.
	std::function<void(const QUuid &, Orden)> alReproducir;
	// Se pregunta al lanzar: si había terminado, el motor la deja al principio y en
	// pausa y devuelve true. Volver a lanzar algo terminado es empezarlo de nuevo.
	std::function<bool(const QUuid &)> alRelanzar;

	const Proyecto &proyecto() const { return proyecto_; }

	QUuid previo() const { return estado_.previo; }
	// Las salidas se indican por su id.
	QUuid alAire(const QUuid &salida) const { return de(estado_, salida).alAire; }
	// El retorno, mientras sigue a la Sala, está en negro también cuando lo está ella.
	bool enNegro(const QUuid &salida) const
	{
		return de(estado_, salida).enNegro ||
			   (salida == Salidas::retorno && sigueYouTube(salida) && de(estado_, Salidas::sala).enNegro);
	}
	// Solo el negro puesto a esa salida.
	bool negroPropio(const QUuid &salida) const { return de(estado_, salida).enNegro; }
	// Sigue a su guía: la Sala y las salidas agregadas, a YouTube; el retorno, a la Sala.
	bool sigueYouTube(const QUuid &salida) const { return de(estado_, salida).sigue; }
	// El retorno no enseña lo mismo que la Sala porque así se pidió.
	bool retornoDistinto() const
	{
		return !sigueYouTube(Salidas::retorno) || negroPropio(Salidas::retorno);
	}
	// Las salidas del proyecto y, detrás de la Sala, el retorno.
	QList<QUuid> todas() const;
	// Está al aire en alguna de ellas.
	bool enSalida(const QUuid &id) const;

	// Lo que solo es audio suena aparte: no ocupa salidas ni previo.
	bool suena(const QUuid &id) const { return estado_.sonando.contains(id); }
	// Devuelve false si no estaba sonando.
	bool detenerAudio(const QUuid &id);

	// Devuelven false si la entrada no existe. El audio no se pone en previo.
	bool ponerEnPrevio(const QUuid &id);
	bool lanzar(const QUuid &id); // Al destino habitual.
	// También devuelve false si el destino está vacío o alguna salida no existe, y con
	// las entradas de audio, que están siempre en el mezclador. Un audio se pone a
	// sonar sin cambiar ninguna salida, ni el previo, ni los modos.
	bool lanzar(const QUuid &id, const Destinos &destino);
	bool lanzarPrevio(); // A YouTube.

	// Devuelven false si la salida no existe; YouTube no puede seguirse a sí misma.
	bool ponerNegro(const QUuid &salida, bool negro);
	bool seguirYouTube(const QUuid &salida, bool seguir);
	// Deja la salida sin nada. Vaciar YouTube vacía también las que lo siguen; vaciar otra
	// la vuelve independiente. No cambia el negro.
	bool vaciar(const QUuid &salida);

	// Cuántas veces se ha decidido a mano qué va en esa salida, aunque fuera lo mismo que
	// ya tenía. Con esto se sabe si el operador ha tocado algo.
	quint64 decisiones(const QUuid &salida) const { return decisiones_.value(salida); }
	// Cambia «quitar» por «nueva» en las salidas de la lista que lo tengan, sin tocar nada
	// más: ni el previo, ni los negros, ni quién sigue a YouTube. No cuenta como decisión.
	// Devuelve las que cambiaron.
	QList<QUuid> sustituir(const QList<QUuid> &salidas, const QUuid &quitar, const QUuid &nueva);

	// El motor avisa de que acabó: se aplica «alTerminar» donde esté al aire o sonando.
	// Lo que repite no termina.
	// No toca el previo, ni quita negros, ni cambia qué salidas siguen a YouTube.
	void termino(const QUuid &id);

	// Cambia la bóveda entera (deshacer, rehacer) sin tocar lo que se ve. Se rechaza,
	// con el motivo, si desaparecería algo que está al aire o sonando.
	QString restaurar(const Proyecto &otro);

	// Quita la entrada de la bóveda. Devuelve el motivo del rechazo, o vacío si se quitó.
	QString quitar(const QUuid &id);
	// Lo mismo con una salida extra.
	QString quitarSalida(const QUuid &salida);

private:
	struct EstadoSalida {
		QUuid alAire;
		bool enNegro = false;
		bool sigue = false;
		bool operator==(const EstadoSalida &) const = default;
	};
	struct Estado {
		QUuid previo;
		// Solo las salidas que no están como al principio; así se pueden comparar estados.
		QHash<QUuid, EstadoSalida> salidas;
		QList<QUuid> sonando;
		bool operator==(const Estado &) const = default;
	};

	// La sala empieza siguiendo a YouTube, y el retorno a la sala.
	static EstadoSalida inicial(const QUuid &salida)
	{
		return {{}, false, salida == Salidas::sala || salida == Salidas::retorno};
	}
	bool existe(const QUuid &salida) const
	{
		return salida == Salidas::retorno || proyecto_.buscarSalida(salida);
	}
	static EstadoSalida de(const Estado &estado, const QUuid &salida)
	{
		return estado.salidas.value(salida, inicial(salida));
	}
	static void poner(Estado &estado, const QUuid &salida, const EstadoSalida &valor);
	// «anteriores» sustituye, por salida, lo que se recordaría como anterior.
	void aplicar(const Estado &pedido, const QHash<QUuid, QUuid> &anteriores = {});
	// Las que están en alguna salida o sonando.
	QList<QUuid> entradasActivas(const Estado &estado) const;
	bool seReproduce(const Entrada &entrada, bool conOcultas) const;

	Proyecto &proyecto_;
	Estado estado_;
	// Lo que tenía cada salida justo antes. Aparte del estado porque no se ve.
	QHash<QUuid, QUuid> anteriores_;
	QHash<QUuid, quint64> decisiones_;
};
