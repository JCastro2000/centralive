#include "camara_control.h"

#include <util/base.h>

using namespace Qt::StringLiterals;

ControlPtz::ControlPtz(Motor &motor, EntornoPtz entorno)
	: motor_(motor), entorno_(std::move(entorno)),
	  conexion_([](const QString &texto) { blog(LOG_WARNING, "%s", texto.toUtf8().constData()); })
{
	seguimiento_.alOrdenar = [this](const Seguimiento::Mando &o) { moverSeguimiento(o); };
	seguimiento_.camara = [this] { return estadoDeCamara(); };
	reloj_.setInterval(50);
	connect(&reloj_, &QTimer::timeout, this, [this] { atender(); });
	reloj_.start();
}

void ControlPtz::configurar()
{
	const Configuracion &c = entorno_.configuracion();
	const DestinoPtz destino{c.ptzIp.trimmed(), quint16(c.ptzPuerto), enlaceDe(c.ptzTipo)};
	const Proyecto *proyecto = entorno_.proyecto();
	const QUuid ptz = proyecto ? proyecto->camaraPtz() : QUuid();
	// Otra cámara en la imagen: lo que se estuviera moviendo, parado.
	if (ptz != ptz_) {
		if (!ptz_.isNull()) {
			pausarSeguimiento();
			conexion_.detener();
			cortar();
		}
		ptz_ = ptz;
	}
	if (destino != conexion_.destino()) {
		pausarSeguimiento();
		fallo_ = false;
		conexion_.configurar(destino);
		ultima_ = -1;
		cortar();
	}
	Seguimiento::Ajustes ajustes = Seguimiento::Ajustes::deJson(c.seguimiento);
	// Otra cámara puede contar al revés.
	if (ajustes.signoIp != destino.ip)
		ajustes.signoPan = ajustes.signoTilt = 0;
	// Una posición borrada ya no es a donde volver.
	if (!c.ptzPosiciones.contains(QString::number(ajustes.posicionAlPerder)))
		ajustes.posicionAlPerder = -1;
	seguimiento_.ponerAjustes(ajustes);
}

QString ControlPtz::textoEstado() const
{
	const QString ip = conexion_.destino().ip;
	switch (configurada() ? estado() : ConexionEstado::SinConfigurar) {
	case ConexionEstado::SinConfigurar: return u"Sin configurar"_s;
	case ConexionEstado::Conectando: return u"Conectando con %1…"_s.arg(ip);
	case ConexionEstado::Conectada: return u"Conectada en %1"_s.arg(ip);
	case ConexionEstado::SinContestar: return u"Enviando, la cámara no contesta (%1)"_s.arg(ip);
	case ConexionEstado::NoResponde: return u"No responde en %1"_s.arg(ip);
	}
	return {};
}

void ControlPtz::cortar()
{
	moviendo_ = false;
	dueno_ = nullptr;
	pendiente_.reset();
	if (alCortar)
		alCortar();
}

QString ControlPtz::fallo() const
{
	if (fallo_)
		return u"la cámara no pudo ir a esa posición."_s;
	if (configurada() && estado() == ConexionEstado::NoResponde)
		return u"la cámara no responde en %1."_s.arg(conexion_.destino().ip);
	return {};
}

void ControlPtz::intervenir(const QString &motivo)
{
	pausarSeguimiento();
	fallo_ = false;
	if (alIntervenir)
		alIntervenir(motivo);
}

void ControlPtz::sustituyendo(const std::function<void()> &cambio)
{
	alSustituir ? alSustituir(cambio) : cambio();
}

void ControlPtz::mover(const Visca::Movimiento &movimiento, const void *quien)
{
	// Soltar sin haber pulsado nada (cerrar la página) no toca el seguimiento.
	if (movimiento.quieto() && !moviendo_ && seguimiento())
		return;
	// El que suelta ya no manda: no corta lo que otro empezó después.
	if (movimiento.quieto() && moviendo_ && quien != dueno_)
		return;
	const bool yaMovia = moviendo_ && !pendiente_;
	if (!movimiento.quieto() && configurada())
		intervenir(quien ? u"se movió la cámara con el control de juego"_s : u"se movió la cámara a mano"_s);
	anotarSentido(movimiento.pan, movimiento.tilt);
	moviendo_ = !movimiento.quieto() && configurada();
	if (moviendo_)
		ultima_ = -1;
	dueno_ = moviendo_ ? quien : nullptr;
	// Recién puesta la general: se gira cuando la PTZ ya no está en pantalla.
	if (moviendo_ && !yaMovia && !libre_.hasExpired()) {
		if (!std::exchange(pendiente_, movimiento))
			QTimer::singleShot(int(libre_.remainingTime()) + 1, this, [this] { soltarPendiente(); });
		return;
	}
	pendiente_.reset();
	conexion_.mover(movimiento);
}

void ControlPtz::fijarZoom(int posicion)
{
	if (!configurada())
		return;
	intervenir(u"se movió la cámara a mano"_s);
	cortar();
	ultima_ = -1;
	conexion_.fijarZoom(posicion);
}

void ControlPtz::detener()
{
	intervenir(u"se detuvo la cámara"_s);
	anotarSentido(0, 0);
	conexion_.detener();
	ultima_ = -1;
	cortar();
}

bool ControlPtz::usaPtz(const Entrada &entrada) const
{
	const Proyecto &proyecto = *entorno_.proyecto();
	const Entrada *ptz = proyecto.buscar(proyecto.camaraPtz());
	if (!ptz)
		return false;
	if (entrada.id == ptz->id)
		return true;
	const Contenido &camara = ptz->contenido;
	if (camara.tipo != TipoContenido::Camara && camara.tipo != TipoContenido::CamaraRed)
		return false;
	// La misma cámara en otra entrada o dentro de una composición.
	const auto es = [&camara](const Contenido &c) { return c.tipo == camara.tipo && c.dato == camara.dato; };
	return es(entrada.contenido) || std::ranges::any_of(entrada.piezas, [&es](const Pieza &p) {
			   return p.visible && es(p.contenido);
		   });
}

bool ControlPtz::tapar()
{
	Sesion *sesion = entorno_.sesion();
	const Proyecto *proyecto = entorno_.proyecto();
	if (!sesion || !proyecto)
		return false;
	const Entrada *general = proyecto->buscar(proyecto->camaraGeneral());
	if (!general || !proyecto->buscar(proyecto->camaraPtz()) || usaPtz(*general))
		return false;
	QHash<QUuid, QList<QUuid>> donde;
	for (const QUuid &s : sesion->todas()) {
		// El retorno que sigue a la Sala cambia con ella.
		if (s == Salidas::retorno && sesion->sigueYouTube(s))
			continue;
		const Entrada *puesta = proyecto->buscar(sesion->alAire(s));
		if (puesta && !sesion->enNegro(s) && usaPtz(*puesta))
			donde[puesta->id].append(s);
	}
	if (donde.isEmpty())
		return false;
	const TipoContenido tipo = general->contenido.tipo;
	if ((tipo == TipoContenido::Camara || tipo == TipoContenido::CamaraRed) && !motor_.camaraResponde(general->id)) {
		entorno_.avisar(u"La cámara general no da imagen: se deja la PTZ."_s);
		return false;
	}
	general_ = general->id;
	// Con corte: un fundido todavía enseñaría la PTZ cuando ya empezó a moverse.
	sustituyendo([&] {
		motor_.conTransicion(Transicion::Corte, [&] {
			for (auto it = donde.constBegin(); it != donde.constEnd(); ++it)
				for (const QUuid &salida : sesion->sustituir(it.value(), it.key(), general_))
					tapadas_.insert(salida, {it.key(), sesion->decisiones(salida)});
		});
	});
	return true;
}

void ControlPtz::destapar()
{
	const QHash<QUuid, Tapada> tapadas = std::exchange(tapadas_, {});
	Sesion *sesion = entorno_.sesion();
	if (!sesion)
		return;
	QHash<QUuid, QList<QUuid>> vuelven;
	for (auto it = tapadas.constBegin(); it != tapadas.constEnd(); ++it)
		// Donde el operador haya puesto algo, aunque sea lo mismo, no se toca.
		if (sesion->decisiones(it.key()) == it->decisiones)
			vuelven[it->entrada].append(it.key());
	sustituyendo([&] {
		motor_.conTransicion(Transicion::Fundido, [&] {
			for (auto it = vuelven.constBegin(); it != vuelven.constEnd(); ++it)
				sesion->sustituir(it.value(), general_, it.key());
		});
	});
}

void ControlPtz::ir(int memoria)
{
	if (!configurada()) {
		entorno_.avisar(u"La cámara PTZ no está configurada."_s);
		return;
	}
	intervenir(u"se llamó una posición"_s);
	irTapando(memoria);
}

// La posición del operador o del seguimiento: con la PTZ al aire, la general mientras va.
void ControlPtz::irTapando(int memoria)
{
	cortar();
	anotarSentido(0, 0);
	// Tampoco viaja mientras la PTZ sale de la pantalla por el botón.
	int retraso = int(libre_.remainingTime());
	if (entorno_.configuracion().ptzWebcam && estado() != ConexionEstado::NoResponde && tapar())
		retraso = cambioMs;
	viajar(memoria, retraso);
}

void ControlPtz::irSola(int memoria, int retrasoMs)
{
	pausarSeguimiento();
	cortar();
	anotarSentido(0, 0);
	tapadas_.clear();
	viajar(memoria, retrasoMs);
}

void ControlPtz::viajar(int memoria, int retrasoMs)
{
	fallo_ = false;
	viaje_ = conexion_.ir(memoria, entorno_.configuracion().ptzEsperaS * 1000, retrasoMs);
	ultima_ = memoria;
}

void ControlPtz::guardar(int memoria, std::function<void(ResultadoPtz)> listo)
{
	pausarSeguimiento();
	if (const auto antes = std::exchange(guardadoListo_, nullptr))
		antes(ResultadoPtz::Cancelado);
	guardado_ = conexion_.guardar(memoria);
	guardadoListo_ = std::move(listo);
}

QString ControlPtz::faltaParaSeguir() const
{
	if (!configurada())
		return u"la cámara PTZ no está configurada."_s;
	const Proyecto *proyecto = entorno_.proyecto();
	if (!proyecto || !proyecto->buscar(proyecto->camaraPtz()))
		return u"falta decir qué entrada es la cámara PTZ."_s;
	if (const QString falta = seguimiento_.falta(); !falta.isEmpty())
		return falta;
	if (estado() == ConexionEstado::NoResponde)
		return u"la cámara no responde en %1."_s.arg(conexion_.destino().ip);
	return {};
}

QString ControlPtz::seguimientoSolo(bool si)
{
	if (si) {
		if (const QString falta = faltaParaSeguir(); !falta.isEmpty())
			return falta;
		if (moviendo_)
			conexion_.soltar();
		cortar();
	}
	seguidor_->seguir(si);
	atender();
	return {};
}

void ControlPtz::seguimiento(bool si)
{
	const bool empieza = si && !seguimiento();
	if (const QString motivo = seguimientoSolo(si); !motivo.isEmpty())
		entorno_.avisar(u"No se puede seguir: "_s + motivo);
	// Pedirlo es tomar la cámara: quien la tuviera, la suelta.
	else if (empieza && alIntervenir)
		alIntervenir(u"se activó el seguimiento"_s);
}

void ControlPtz::seguirEn(const QPointF &punto)
{
	if (const QString motivo = faltaParaSeguir(); !motivo.isEmpty()) {
		entorno_.avisar(u"No se puede seguir: "_s + motivo);
		return;
	}
	if (seguidor_->elegir(punto) && alIntervenir)
		alIntervenir(u"se activó el seguimiento"_s);
	atender();
}

void ControlPtz::guardarAjustesDeSeguimiento(const Seguimiento::Ajustes &ajustes)
{
	if (entorno_.guardarSeguimiento)
		entorno_.guardarSeguimiento(ajustes.aJson());
}

void ControlPtz::moverSeguimiento(const Seguimiento::Mando &orden)
{
	if (orden.volverA >= 0) {
		irTapando(orden.volverA);
		return;
	}
	// Mientras la cámara va a una posición no se le corta el viaje: con la PTZ al aire,
	// el cambio a la general dura hasta que llega.
	if (viaje_)
		return;
	const auto signo = [](int v) { return (v > 0) - (v < 0); };
	Visca::Movimiento m{signo(orden.pan), signo(orden.tilt), orden.zoom, std::max(1, std::abs(orden.pan)),
						std::max(1, std::abs(orden.tilt))};
	anotarSentido(m.pan, m.tilt);
	if (!m.quieto())
		ultima_ = -1;
	// No se renueva desde aquí: si el seguimiento deja de pedirlo, la cámara se para sola.
	conexion_.mover(m);
}

Seguimiento::Camara ControlPtz::estadoDeCamara() const
{
	Seguimiento::Camara camara;
	const ConexionEstado e = estado();
	camara.responde = configurada() && e != ConexionEstado::NoResponde && e != ConexionEstado::Conectando;
	// El zoom óptico de VISCA llega hasta 0x4000.
	if (const auto z = conexion_.zoom())
		camara.zoom = std::clamp(*z / double(0x4000), 0.0, 1.0);
	camara.posicion = conexion_.posicion();
	return camara;
}

void ControlPtz::anotarSentido(int pan, int tilt)
{
	const auto anotar = [](int nuevo, int &sentido, QElapsedTimer &giro, std::optional<QPoint> &desde) {
		if (nuevo == sentido)
			return;
		sentido = nuevo;
		desde.reset();
		giro.start();
	};
	anotar(pan, sentidoPan_, giroPan_, desdePan_);
	anotar(tilt, sentidoTilt_, giroTilt_, desdeTilt_);
}

// La primera vez que se mueve cada eje se mira hacia dónde cambia la posición.
void ControlPtz::aprenderSentido()
{
	Seguimiento::Ajustes a = seguimiento_.ajustes();
	const auto p = conexion_.posicion();
	if (!p || viaje_)
		return;
	// La primera lectura se toma ya en marcha: la anterior podría venir del giro previo.
	constexpr int asientoMs = 400;
	constexpr int minimo = 15;
	bool aprendido = false;
	const auto aprender = [&](int &signo, int sentido, const QElapsedTimer &giro, std::optional<QPoint> &desde,
							  bool horizontal) {
		if (signo || !sentido || giro.elapsed() < asientoMs)
			return;
		if (!desde) {
			desde = p;
			return;
		}
		const int cambio = horizontal ? p->x() - desde->x() : p->y() - desde->y();
		if (std::abs(cambio) >= minimo) {
			signo = (cambio > 0 ? 1 : -1) * sentido;
			aprendido = true;
		}
	};
	aprender(a.signoPan, sentidoPan_, giroPan_, desdePan_, true);
	aprender(a.signoTilt, sentidoTilt_, giroTilt_, desdeTilt_, false);
	if (!aprendido)
		return;
	a.signoIp = conexion_.destino().ip;
	seguimiento_.ponerAjustes(a);
	guardarAjustesDeSeguimiento(a);
}

void ControlPtz::atender()
{
	aprenderSentido();
	// La imagen que se analiza: la de la PTZ, esté o no al aire y abierta o no la página.
	const Proyecto *proyecto = entorno_.proyecto();
	const bool analiza = seguidor_->ayudante().estado() != Seguimiento::Ayudante::Estado::Parado &&
						 seguidor_->ayudante().estado() != Seguimiento::Ayudante::Estado::NoInstalado;
	obs_source_t *fuente = analiza && proyecto ? motor_.fuenteDe(proyecto->camaraPtz()) : nullptr;
	seguimiento_.ponerFuente(fuente);
	obs_source_release(fuente);
	if (std::exchange(siguiendoAntes_, seguimiento()) != seguimiento() && alCambiarSeguimiento)
		alCambiarSeguimiento();
	soltarPendiente();
	if (moviendo_ && !pendiente_ && !conexion_.renovar())
		cortar();
	if (viaje_) {
		const ResultadoPtz r = conexion_.resultado(viaje_);
		if (r != ResultadoPtz::Pendiente) {
			viaje_ = 0;
			if (r == ResultadoPtz::Error) {
				ultima_ = -1;
				fallo_ = true;
				entorno_.avisar(u"La cámara no pudo ir a esa posición."_s);
			}
		}
	}
	if (guardadoListo_) {
		const ResultadoPtz r = conexion_.resultado(guardado_);
		if (r != ResultadoPtz::Pendiente)
			std::exchange(guardadoListo_, nullptr)(r);
	}
	// Ya quieta: se vuelve a lo que había.
	if (!tapadas_.isEmpty() && !viaje_ && !moviendo_ && !(retener && retener()))
		destapar();
}
