// El botón «General / PTZ» de ControlPtz: cambia en la transmisión entre las dos cámaras
// para hacer los movimientos grandes de la PTZ sin que se vean.

#include "camara_control.h"

#include <algorithm>

using namespace Qt::StringLiterals;

void ControlPtz::soltarPendiente()
{
	if (pendiente_ && libre_.hasExpired()) {
		conexion_.mover(*pendiente_);
		pendiente_.reset();
	}
}

// La cámara general misma, sin composiciones: con ellas al aire no se toca nada.
bool ControlPtz::esGeneral(const Entrada &entrada) const
{
	const Proyecto &proyecto = *entorno_.proyecto();
	const Entrada *general = proyecto.buscar(proyecto.camaraGeneral());
	if (!general)
		return false;
	if (entrada.id == general->id)
		return true;
	const Contenido &camara = general->contenido;
	return (camara.tipo == TipoContenido::Camara || camara.tipo == TipoContenido::CamaraRed) &&
		   entrada.contenido.tipo == camara.tipo && entrada.contenido.dato == camara.dato;
}

ControlPtz::Cambio ControlPtz::prever() const
{
	Cambio c;
	Sesion *sesion = entorno_.sesion();
	const Proyecto *proyecto = entorno_.proyecto();
	if (!sesion || !proyecto)
		return c;
	const Entrada *ptz = proyecto->buscar(proyecto->camaraPtz());
	const Entrada *general = proyecto->buscar(proyecto->camaraGeneral());
	if (!general || !ptz) {
		c.motivo = !general ? u"falta decir cuál es la cámara general."_s : u"falta decir cuál es la cámara PTZ."_s;
		return c;
	}
	if (usaPtz(*general)) {
		c.motivo = u"la general y la PTZ son la misma cámara."_s;
		return c;
	}
	const auto responde = [this](const QUuid &id) {
		const Entrada *e = entorno_.proyecto()->buscar(id);
		return e && (e->contenido.tipo != TipoContenido::Camara && e->contenido.tipo != TipoContenido::CamaraRed
						 ? true
						 : motor_.camaraResponde(id));
	};
	const Entrada *puesta = proyecto->buscar(sesion->alAire(Salidas::youtube));
	if (!puesta || sesion->enNegro(Salidas::youtube) || motor_.tapa(Salidas::youtube) != Tapa::Ninguna) {
		c.motivo = u"en YouTube no hay ninguna de las dos cámaras al aire."_s;
		return c;
	}
	c.quitar = puesta->id;
	for (const Salida &s : proyecto->salidas())
		if (s.id == Salidas::youtube || sesion->sigueYouTube(s.id))
			c.salidas.append(s.id);
	if (usaPtz(*puesta)) {
		c.aGeneral = true;
		c.poner = general->id;
		if (!responde(general->id))
			c.motivo = u"la cámara general no da imagen: se deja la PTZ."_s;
		return c;
	}
	if (!esGeneral(*puesta)) {
		c.motivo = u"al aire hay otra cosa («%1»)."_s.arg(puesta->nombre);
		return c;
	}
	// A lo que había, si nadie ha puesto otra cosa desde entonces; si no, la PTZ.
	c.poner = ptz->id;
	for (const auto *puso : {&alternadas_, &tapadas_}) {
		const auto it = puso->constFind(Salidas::youtube);
		if (it != puso->constEnd() && it->decisiones == sesion->decisiones(Salidas::youtube) &&
			proyecto->buscar(it->entrada)) {
			c.poner = it->entrada;
			break;
		}
	}
	const Entrada *vuelve = proyecto->buscar(c.poner);
	// En una composición, la imagen que hay que mirar es la de la PTZ.
	if (!responde(vuelve->contenido.tipo == TipoContenido::Composicion ? ptz->id : vuelve->id))
		c.motivo = u"la cámara PTZ no da imagen: se deja la general."_s;
	return c;
}

void ControlPtz::aplicar(const Cambio &c)
{
	Sesion &sesion = *entorno_.sesion();
	const Configuracion &config = entorno_.configuracion();
	const Transicion transicion =
		(c.aGeneral ? config.ptzAlternarGeneral : config.ptzAlternarPtz) == u"corte"_s ? Transicion::Corte
																					 : Transicion::Fundido;
	QList<QUuid> cambiadas;
	sustituyendo([&] {
		motor_.conTransicion(transicion,
							 [&] { cambiadas = sesion.sustituir(c.salidas, c.quitar, c.poner); });
	});
	for (const QUuid &salida : std::as_const(cambiadas)) {
		// Lo que tapó una posición en esa salida deja de estar pendiente: manda el botón.
		tapadas_.remove(salida);
		alternadas_.remove(salida);
		if (c.aGeneral)
			alternadas_.insert(salida, {c.quitar, sesion.decisiones(salida)});
	}
	if (c.aGeneral) {
		general_ = c.poner;
		int ms = cambioMs;
		if (transicion == Transicion::Fundido)
			ms += motor_.duracionDeFundido(Salidas::youtube);
		libre_.setRemainingTime(ms);
	} else {
		// Lo que esperaba a que saliera la PTZ, ya no espera.
		libre_.setRemainingTime(0);
		soltarPendiente();
	}
}

QString ControlPtz::alternarSolo()
{
	const Cambio c = prever();
	if (c.motivo.isEmpty() && !c.poner.isNull())
		aplicar(c);
	return c.motivo;
}

QString ControlPtz::alternar()
{
	// Dos pulsaciones casi juntas (un rebote) cuentan una.
	if (alternado_.isValid() && alternado_.elapsed() < reboteMs)
		return {};
	alternado_.start();
	Cambio c = prever();
	if (c.motivo.isEmpty()) {
		// Primero se detiene la automatización que use la cámara; luego, el cambio.
		if (alIntervenir)
			alIntervenir(u"se cambió de cámara"_s);
		c = prever();
	}
	if (!c.motivo.isEmpty()) {
		entorno_.avisar(u"No se cambia de cámara: "_s + c.motivo);
		return c.motivo;
	}
	if (!c.poner.isNull())
		aplicar(c);
	return {};
}

bool ControlPtz::generalAlAire() const
{
	const Cambio c = prever();
	return !c.quitar.isNull() && !c.aGeneral && !c.poner.isNull();
}
