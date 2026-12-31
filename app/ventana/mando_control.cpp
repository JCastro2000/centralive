#include "mando_control.h"

#include <QApplication>

#include <util/base.h>

#include <algorithm>

#define NOMINMAX
#include <windows.h>

using namespace Qt::StringLiterals;

namespace {

const MandoConectado *buscar(const FotoMandos &foto, quint64 id)
{
	for (const MandoConectado &m : foto.mandos)
		if (m.id == id)
			return &m;
	return nullptr;
}

} // namespace

bool esSuspension(const void *mensaje)
{
	const auto *msg = static_cast<const MSG *>(mensaje);
	return msg->message == WM_POWERBROADCAST && msg->wParam == PBT_APMSUSPEND;
}

ControlMando::ControlMando(std::unique_ptr<FuenteMandos> fuente, ControlPtz &control, EntornoMando entorno)
	: fuente_(std::move(fuente)), control_(control), entorno_(std::move(entorno))
{
	configurar();
	reloj_.setTimerType(Qt::PreciseTimer);
	reloj_.setInterval(cadaMs);
	connect(&reloj_, &QTimer::timeout, this, [this] { atender(); });
	reloj_.start();
}

ControlMando::~ControlMando()
{
	parar();
}

void ControlMando::configurar()
{
	const Mando::Ajustes nuevos = Mando::Ajustes::deJson(entorno_.configuracion().mando);
	if (nuevos != ajustes_) {
		parar();
		conversor_.reiniciar();
		esperaCentro_ = true;
		ajustes_ = nuevos;
	}
	fuente_->ensenados(ajustes_.ensenados);
}

void ControlMando::suspender()
{
	parar();
	reparto_ = {};
	conversor_.reiniciar();
}

void ControlMando::parar()
{
	// Si otro tomó la cámara después, no se le corta.
	if (moviendo_ && control_.dueno() == this)
		control_.mover({}, this);
	moviendo_ = false;
}

const MandoConectado *ControlMando::mandoActual() const
{
	if (const MandoConectado *m = buscar(foto_, mandando_))
		return m;
	for (const MandoConectado &m : foto_.mandos)
		if (m.reconocido && (ajustes_.elegido.isEmpty() || m.clave == ajustes_.elegido))
			return &m;
	return foto_.mandos.isEmpty() ? nullptr : &foto_.mandos.first();
}

QString ControlMando::texto() const
{
	const MandoConectado *m = mandoActual();
	if (!m || sinLatido_)
		return {};
	QString t = m->nombre;
	if (m->bateria >= 0)
		t += u", batería %1 %"_s.arg(m->bateria);
	if (!m->reconocido)
		t += u" (sin reconocer)"_s;
	return t;
}

QString ControlMando::problema() const
{
	if (!foto_.error.isEmpty())
		return foto_.error;
	if (sinLatido_)
		return u"La lectura del control dejó de responder: la cámara no se mueve con él."_s;
	if (foto_.mandos.isEmpty())
		return {};
	if (!ajustes_.elegido.isEmpty() &&
		std::ranges::none_of(foto_.mandos, [this](const MandoConectado &m) { return m.clave == ajustes_.elegido; }))
		return u"El control elegido no está conectado: elige otro o «Automático»."_s;
	const MandoConectado &m = *mandoActual();
	if (!m.reconocido)
		return u"«%1» no se reconoce: pulsa «Enseñar este control»."_s.arg(m.nombre);
	if (!reparto_.listo(m.id) && sinCentroDesde_ && relojMandos() - sinCentroDesde_ > 2000)
		return u"Suelta todo: no se mueve nada hasta que las palancas y los gatillos estén en el centro. Si ya lo "
			   "están, sube la zona muerta o usa «Enseñar este control»."_s;
	if (!m.conDatos)
		return u"Todavía no ha llegado nada de este control. Mueve una palanca: si el dibujo no cambia, otro "
			   "programa puede tenerlo ocupado."_s;
	return {};
}

void ControlMando::anunciar(const FotoMandos &antes)
{
	const auto aviso = [this](const QString &texto) {
		blog(LOG_INFO, "%s", texto.toUtf8().constData());
		entorno_.avisar(texto);
	};
	for (const MandoConectado &m : antes.mandos)
		if (!buscar(foto_, m.id))
			aviso(u"Control de juego desconectado: %1."_s.arg(m.nombre));
	for (const MandoConectado &m : std::as_const(foto_.mandos))
		if (!buscar(antes, m.id))
			aviso(m.reconocido ? u"Control de juego conectado: %1."_s.arg(m.nombre)
							   : u"Control de juego sin reconocer: %1. Enséñalo en Configuración, Control de "
								 "juego."_s.arg(m.nombre));
	if (!foto_.error.isEmpty() && foto_.error != antes.error)
		aviso(foto_.error);
}

void ControlMando::atender()
{
	const FotoMandos antes = std::exchange(foto_, fuente_->foto());
	anunciar(antes);
	const qint64 ahora = relojMandos();
	sinLatido_ = foto_.listo && ahora - foto_.cuando > sinDatosMs;

	QList<Mando::Lectura> lecturas;
	if (!sinLatido_)
		for (const MandoConectado &m : std::as_const(foto_.mandos))
			if (m.reconocido)
				lecturas.append({m.id, m.clave, m.estado, m.pulsados});
	const Mando::Reparto::Turno turno = reparto_.mirar(lecturas, ajustes_, ahora);
	mandando_ = turno.activo;
	const bool sinCentro = std::ranges::any_of(lecturas, [this](const Mando::Lectura &l) {
		return !reparto_.listo(l.id) && !Mando::sinMover(l.estado, ajustes_);
	});
	sinCentroDesde_ = !sinCentro ? 0 : sinCentroDesde_ ? sinCentroDesde_ : ahora;
	if (turno.cambio) {
		parar();
		conversor_.reiniciar();
	}

	const bool dialogo = QApplication::activeModalWidget() || QApplication::activePopupWidget();
	const bool alFondo = !ajustes_.segundoPlano && entorno_.enPrimerPlano && !entorno_.enPrimerPlano();
	bool pedida = false;
	for (int b = 0; b < Mando::botones; ++b) {
		if (!(turno.nuevos >> b & 1u))
			continue;
		if (aprender_) {
			std::exchange(aprender_, nullptr)(b);
			break;
		}
		const QString accion = ajustes_.accion(b);
		if (accion.isEmpty() || Mando::deMantener(accion) || alFondo || (dialogo && accion != u"ptz:detener"_s))
			continue;
		if (ahora - std::exchange(tocado_[b], ahora) < reboteMs)
			continue;
		// Después de esta vuelta: la acción puede abrir una pregunta, y mientras tanto
		// aquí hay que seguir mirando el control.
		QMetaObject::invokeMethod(this, [this, accion] { entorno_.ejecutar(accion); }, Qt::QueuedConnection);
		pedida = true;
	}

	const Visca::Movimiento m = conversor_.convertir(turno.estado, ajustes_);
	const bool centrado = Mando::sinMover(turno.estado, ajustes_);
	if (dialogo || alFondo || !turno.activo || !control_.configurada() ||
		(entorno_.puedeMover && !entorno_.puedeMover())) {
		parar();
		// Al volver, primero por el centro.
		if (turno.activo && !centrado)
			esperaCentro_ = true;
		return;
	}
	// Otra orden (una posición, el ratón, «Detener») tomó la cámara: no se le disputa.
	if (moviendo_ && control_.dueno() != this) {
		moviendo_ = false;
		esperaCentro_ = true;
	}
	if (esperaCentro_) {
		if (centrado) {
			esperaCentro_ = false;
			conversor_.reiniciar();
		}
		return;
	}
	// Lo pulsado a la vez que se empieza a mover va primero: si cambia de cámara, la PTZ
	// no arranca en pantalla.
	if (pedida && !moviendo_)
		return;
	if (m.quieto()) {
		parar();
	} else if (!moviendo_ || (m != orden_ && ahora - enviada_ >= separacionMs)) {
		control_.mover(m, this);
		moviendo_ = control_.dueno() == this;
		orden_ = m;
		enviada_ = ahora;
	}
}
