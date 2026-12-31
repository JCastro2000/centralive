#include "sesion.h"

#include <algorithm>

using namespace Qt::StringLiterals;

QList<QUuid> Sesion::todas() const
{
	QList<QUuid> ids;
	for (const Salida &salida : proyecto_.salidas()) {
		ids.append(salida.id);
		if (salida.id == Salidas::sala)
			ids.append(Salidas::retorno);
	}
	return ids;
}

bool Sesion::enSalida(const QUuid &id) const
{
	const QList<QUuid> salidas = todas();
	return std::any_of(salidas.begin(), salidas.end(), [&](const QUuid &s) { return alAire(s) == id; });
}

QList<QUuid> Sesion::entradasActivas(const Estado &estado) const
{
	QList<QUuid> ids;
	for (const QUuid &salida : todas()) {
		const QUuid id = de(estado, salida).alAire;
		if (!id.isNull() && !ids.contains(id))
			ids.append(id);
	}
	for (const QUuid &id : estado.sonando)
		if (!ids.contains(id))
			ids.append(id);
	return ids;
}

bool Sesion::seReproduce(const Entrada &entrada, bool conOcultas) const
{
	if (entrada.contenido.tipo != TipoContenido::Composicion)
		return esReproducible(entrada.contenido.tipo);
	return std::any_of(entrada.piezas.begin(), entrada.piezas.end(), [conOcultas](const Pieza &pieza) {
		return (conOcultas || pieza.visible) && esReproducible(pieza.contenido.tipo);
	});
}

void Sesion::aplicar(const Estado &pedido, const QHash<QUuid, QUuid> &anteriores)
{
	// Mientras sigue a la Sala, el retorno tiene lo mismo que ella, venga de donde venga
	// el cambio.
	Estado nuevo = pedido;
	EstadoSalida retorno = de(nuevo, Salidas::retorno);
	if (retorno.sigue) {
		retorno.alAire = de(nuevo, Salidas::sala).alAire;
		poner(nuevo, Salidas::retorno, retorno);
	}
	if (nuevo == estado_)
		return;
	for (const QUuid &salida : todas()) {
		const QUuid antes = de(estado_, salida).alAire;
		if (de(nuevo, salida).alAire != antes)
			anteriores_.insert(salida, anteriores.value(salida, antes));
	}

	const QList<QUuid> estaban = entradasActivas(estado_);
	const QList<QUuid> estan = entradasActivas(nuevo);
	QList<std::pair<QUuid, Orden>> ordenes;
	// Al parar cuentan también las piezas ocultas: pudieron ocultarse estando al aire.
	for (const QUuid &id : estaban) {
		const Entrada *entrada = proyecto_.buscar(id);
		if (!estan.contains(id) && entrada && seReproduce(*entrada, true))
			ordenes.append({id, entrada->reproduccion.rebobinarAlSalir ? Orden::PausarYRebobinar
																	  : Orden::Pausar});
	}
	// En el previo el operador pudo ponerlo a reproducir; se pausa sin mover la posición.
	const QUuid dejado = estado_.previo;
	const Entrada *preparada = proyecto_.buscar(dejado);
	if (nuevo.previo != dejado && preparada && !estan.contains(dejado) &&
		seReproduce(*preparada, true))
		ordenes.append({dejado, Orden::Pausar});
	for (const QUuid &id : estan) {
		const Entrada *entrada = proyecto_.buscar(id);
		// Lanzar un audio es pedir que suene, aunque no tenga «empezarAlLanzar».
		if (!estaban.contains(id) && entrada && seReproduce(*entrada, false) &&
			(entrada->reproduccion.empezarAlLanzar || nuevo.sonando.contains(id)))
			ordenes.append({id, Orden::Reproducir});
	}

	estado_ = nuevo;
	if (alReproducir)
		for (const auto &[id, orden] : ordenes)
			alReproducir(id, orden);
	if (alCambiar)
		alCambiar();
}

void Sesion::termino(const QUuid &id)
{
	const Entrada *entrada = proyecto_.buscar(id);
	if (!entrada || entrada->contenido.repetir)
		return;
	const Reproduccion opciones = entrada->reproduccion;
	const Entrada *siguiente = opciones.alTerminar == AlTerminar::IrAEntrada && opciones.entradaSiguiente != id
								   ? proyecto_.buscar(opciones.entradaSiguiente)
								   : nullptr;
	// Si la siguiente es audio no cambia la imagen: se pone a sonar.
	const bool sigueAudio = siguiente && soloAudio(siguiente->contenido);
	bool ponerASonar = false;
	Estado nuevo = estado_;
	QHash<QUuid, QUuid> anteriores;

	// Primero las que van por su cuenta; las que siguen copian después a YouTube. El
	// retorno que sigue a la Sala lo copia «aplicar».
	for (const QUuid &suya : todas()) {
		const Salida salida{suya, {}};
		EstadoSalida valor = de(nuevo, salida.id);
		if (valor.sigue || valor.alAire != id)
			continue;
		QUuid destino;
		QUuid anterior;
		if (opciones.alTerminar == AlTerminar::Negro) {
			valor.enNegro = true;
		} else if (opciones.alTerminar == AlTerminar::VolverAnterior) {
			// Sin anterior después de volver: así dos videos no se devuelven sin fin.
			destino = anteriores_.value(salida.id);
		} else if (sigueAudio) {
			ponerASonar = true;
		} else if (opciones.alTerminar == AlTerminar::IrAEntrada) {
			// Se hereda el anterior: nunca es el que acaba de terminar y nos trajo.
			destino = opciones.entradaSiguiente;
			anterior = anteriores_.value(salida.id);
			if (anterior == destino)
				anterior = QUuid();
		}
		if (destino != id && proyecto_.buscar(destino)) {
			valor.alAire = destino;
			anteriores.insert(salida.id, anterior);
		}
		poner(nuevo, salida.id, valor);
	}
	for (const Salida &salida : proyecto_.salidas()) {
		EstadoSalida valor = de(nuevo, salida.id);
		if (salida.id == Salidas::retorno || !valor.sigue || valor.alAire != id)
			continue;
		if (opciones.alTerminar == AlTerminar::Negro)
			valor.enNegro = true;
		valor.alAire = de(nuevo, Salidas::youtube).alAire;
		if (anteriores.contains(Salidas::youtube))
			anteriores.insert(salida.id, anteriores.value(Salidas::youtube));
		poner(nuevo, salida.id, valor);
	}
	// Lo que sonaba deja de sonar; de las demás opciones no le afecta ninguna.
	if (nuevo.sonando.removeAll(id) && sigueAudio)
		ponerASonar = true;
	if (ponerASonar && siguiente->contenido.tipo != TipoContenido::EntradaAudio &&
		!nuevo.sonando.contains(siguiente->id))
		nuevo.sonando.append(siguiente->id);
	aplicar(nuevo, anteriores);
}

QString Sesion::restaurar(const Proyecto &otro)
{
	for (const Salida &salida : proyecto_.salidas()) {
		const QUuid id = alAire(salida.id);
		if (id.isNull())
			continue;
		if (!otro.buscarSalida(salida.id))
			return u"Desaparecería la salida «%1», que tiene algo al aire."_s.arg(salida.nombre);
		if (!otro.buscar(id))
			return u"Desaparecería «%1», que está al aire."_s.arg(proyecto_.buscar(id)->nombre);
	}
	if (const QUuid id = alAire(Salidas::retorno); !id.isNull() && !otro.buscar(id))
		return u"Desaparecería «%1», que está en el retorno."_s.arg(proyecto_.buscar(id)->nombre);
	for (const QUuid &id : estado_.sonando)
		if (!otro.buscar(id))
			return u"Desaparecería «%1», que está sonando."_s.arg(proyecto_.buscar(id)->nombre);

	Estado nuevo = estado_;
	for (const Salida &salida : proyecto_.salidas()) {
		if (!otro.buscarSalida(salida.id)) {
			nuevo.salidas.remove(salida.id);
			anteriores_.remove(salida.id);
		}
	}
	proyecto_ = otro;
	if (!proyecto_.buscar(nuevo.previo))
		nuevo.previo = QUuid();
	aplicar(nuevo);
	return {};
}

void Sesion::poner(Estado &estado, const QUuid &salida, const EstadoSalida &valor)
{
	if (valor == inicial(salida))
		estado.salidas.remove(salida);
	else
		estado.salidas.insert(salida, valor);
}

bool Sesion::ponerEnPrevio(const QUuid &id)
{
	const Entrada *entrada = proyecto_.buscar(id);
	if (!entrada || soloAudio(entrada->contenido))
		return false;
	Estado nuevo = estado_;
	nuevo.previo = id;
	aplicar(nuevo);
	return true;
}

bool Sesion::lanzar(const QUuid &id)
{
	const Entrada *entrada = proyecto_.buscar(id);
	return entrada && lanzar(id, entrada->destinoHabitual);
}

bool Sesion::lanzar(const QUuid &id, const Destinos &destino)
{
	const Entrada *entrada = proyecto_.buscar(id);
	const bool alRetorno = destino.contains(Salidas::retorno);
	Destinos delProyecto = destino;
	delProyecto.remove(Salidas::retorno);
	if (!entrada || (delProyecto.isEmpty() ? !alRetorno : !proyecto_.destinoValido(delProyecto)))
		return false;
	// El retorno nunca suena por su cuenta: un audio no va solo a él.
	if (delProyecto.isEmpty() && soloAudio(entrada->contenido))
		return false;
	Estado nuevo = estado_;
	if (entrada->contenido.tipo == TipoContenido::EntradaAudio)
		return false;
	const bool activa = entradasActivas(estado_).contains(id);
	const bool terminada = alRelanzar && seReproduce(*entrada, true) && alRelanzar(id);
	// Si ya estaba puesta, aplicar no da la orden de empezar.
	const auto empezar = [this, &id, activa, terminada](bool quiere) {
		if (activa && terminada && quiere && alReproducir)
			alReproducir(id, Orden::Reproducir);
	};
	if (soloAudio(entrada->contenido)) {
		if (!nuevo.sonando.contains(id))
			nuevo.sonando.append(id);
		aplicar(nuevo);
		empezar(true);
		return true;
	}

	const bool conYouTube = destino.contains(Salidas::youtube);
	// Por si sonaba antes de cambiarle el contenido.
	nuevo.sonando.removeAll(id);

	if (conYouTube) {
		const QUuid anterior = alAire(Salidas::youtube);
		if (nuevo.previo == id && anterior != id)
			nuevo.previo = anterior;
	}
	for (const Salida &salida : proyecto_.salidas()) {
		EstadoSalida valor = de(nuevo, salida.id);
		const bool incluida = destino.contains(salida.id);
		if (incluida && !conYouTube)
			valor.sigue = false;
		if (incluida || (conYouTube && valor.sigue)) {
			++decisiones_[salida.id];
			valor.alAire = id;
			valor.enNegro = false;
		}
		poner(nuevo, salida.id, valor);
	}
	// Solo al retorno: se separa de la Sala. Con ella, vuelve a seguirla.
	if (alRetorno) {
		++decisiones_[Salidas::retorno];
		poner(nuevo, Salidas::retorno, {id, false, destino.contains(Salidas::sala)});
	}
	const bool alLanzar = entrada->reproduccion.empezarAlLanzar;
	aplicar(nuevo);
	empezar(alLanzar);
	return true;
}

QList<QUuid> Sesion::sustituir(const QList<QUuid> &salidas, const QUuid &quitar, const QUuid &nueva)
{
	QList<QUuid> cambiadas;
	if (quitar == nueva || !proyecto_.buscar(nueva))
		return cambiadas;
	Estado nuevo = estado_;
	QHash<QUuid, QUuid> anteriores;
	for (const QUuid &salida : salidas) {
		EstadoSalida valor = de(nuevo, salida);
		if (!existe(salida) || valor.alAire != quitar)
			continue;
		valor.alAire = nueva;
		poner(nuevo, salida, valor);
		// Es un paso de ida y vuelta: lo que había antes sigue siendo lo mismo.
		anteriores.insert(salida, anteriores_.value(salida));
		cambiadas.append(salida);
	}
	aplicar(nuevo, anteriores);
	return cambiadas;
}

bool Sesion::detenerAudio(const QUuid &id)
{
	Estado nuevo = estado_;
	if (!nuevo.sonando.removeAll(id))
		return false;
	aplicar(nuevo);
	return true;
}

bool Sesion::lanzarPrevio()
{
	return lanzar(estado_.previo, {Salidas::youtube});
}

bool Sesion::ponerNegro(const QUuid &salida, bool negro)
{
	if (!existe(salida))
		return false;
	Estado nuevo = estado_;
	EstadoSalida valor = de(nuevo, salida);
	valor.enNegro = negro;
	poner(nuevo, salida, valor);
	aplicar(nuevo);
	return true;
}

bool Sesion::seguirYouTube(const QUuid &salida, bool seguir)
{
	if (salida == Salidas::youtube || !existe(salida))
		return false;
	Estado nuevo = estado_;
	++decisiones_[salida];
	EstadoSalida valor = de(nuevo, salida);
	valor.sigue = seguir;
	if (seguir && salida == Salidas::retorno)
		valor.enNegro = false; // Volver a igual: lo que tenga la Sala.
	else if (seguir)
		valor.alAire = alAire(Salidas::youtube);
	poner(nuevo, salida, valor);
	aplicar(nuevo);
	return true;
}

bool Sesion::vaciar(const QUuid &salida)
{
	if (!existe(salida))
		return false;
	Estado nuevo = estado_;
	for (const QUuid &suya : todas()) {
		const Salida otra{suya, {}};
		EstadoSalida valor = de(nuevo, otra.id);
		if (otra.id != salida && !(salida == Salidas::youtube && valor.sigue && otra.id != Salidas::retorno))
			continue;
		++decisiones_[otra.id];
		valor.alAire = QUuid();
		if (salida != Salidas::youtube)
			valor.sigue = false;
		poner(nuevo, otra.id, valor);
	}
	aplicar(nuevo);
	return true;
}

QString Sesion::quitar(const QUuid &id)
{
	const Entrada *entrada = proyecto_.buscar(id);
	if (!entrada)
		return u"La entrada ya no está en la bóveda."_s;
	for (const Salida &salida : proyecto_.salidas())
		if (alAire(salida.id) == id)
			return u"No se puede quitar «%1» porque está al aire."_s.arg(entrada->nombre);
	if (alAire(Salidas::retorno) == id)
		return u"No se puede quitar «%1» porque está en el retorno."_s.arg(entrada->nombre);
	if (suena(id))
		return u"No se puede quitar «%1» porque está sonando."_s.arg(entrada->nombre);

	proyecto_.quitar(id);
	Estado nuevo = estado_;
	if (nuevo.previo == id)
		nuevo.previo = QUuid();
	aplicar(nuevo);
	return {};
}

QString Sesion::quitarSalida(const QUuid &salida)
{
	const Salida *actual = proyecto_.buscarSalida(salida);
	if (!actual)
		return u"La salida ya no existe."_s;
	if (salida == Salidas::youtube || salida == Salidas::sala)
		return u"«%1» no se puede quitar."_s.arg(actual->nombre);
	if (!alAire(salida).isNull())
		return u"No se puede quitar «%1» porque tiene algo al aire."_s.arg(actual->nombre);

	proyecto_.quitarSalida(salida);
	Estado nuevo = estado_;
	nuevo.salidas.remove(salida);
	anteriores_.remove(salida);
	aplicar(nuevo);
	return {};
}
