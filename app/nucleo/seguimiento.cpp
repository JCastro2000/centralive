#include "seguimiento.h"

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace Seguimiento {

double parecido(const Firma &a, const Firma &b)
{
	double s = 0;
	for (size_t i = 0; i < a.size(); ++i)
		s += std::min(a[i], b[i]);
	return std::min(s, 1.0);
}

double Ajustes::mediaZona() const
{
	return 0.03 + 0.17 * std::clamp(zonaQuieta, 0.0, 1.0);
}

QJsonObject Ajustes::aJson() const
{
	QJsonObject o{{u"perfil"_s, perfil == Perfil::Cuerpo ? u"cuerpo"_s : u"rostro"_s},
				  {u"movimiento"_s, movimiento},
				  {u"zonaQuieta"_s, zonaQuieta},
				  {u"velocidadMaxima"_s, velocidadMaxima},
				  {u"altura"_s, altura},
				  {u"zoomAutomatico"_s, zoomAutomatico},
				  {u"esperaPerdidaS"_s, esperaPerdidaS},
				  {u"alPerder"_s, alPerder == AlPerder::Volver ? u"volver"_s : u"quieta"_s},
				  {u"posicionAlPerder"_s, posicionAlPerder},
				  {u"limiteCaptacion"_s, limiteCaptacion},
				  {u"usarTarjeta"_s, usarTarjeta},
				  {u"signoPan"_s, signoPan},
				  {u"signoTilt"_s, signoTilt},
				  {u"signoIp"_s, signoIp}};
	const auto limite = [&o](const QString &nombre, const std::optional<int> &v) {
		if (v)
			o.insert(nombre, *v);
	};
	limite(u"limiteIzquierdo"_s, limiteIzquierdo);
	limite(u"limiteDerecho"_s, limiteDerecho);
	limite(u"limiteArriba"_s, limiteArriba);
	limite(u"limiteAbajo"_s, limiteAbajo);
	return o;
}

Ajustes Ajustes::deJson(const QJsonObject &o)
{
	Ajustes a;
	const auto numero = [&o](const QString &nombre, double actual, double desde, double hasta) {
		return std::clamp(o.value(nombre).toDouble(actual), desde, hasta);
	};
	a.perfil = o.value(u"perfil"_s).toString() == u"cuerpo"_s ? Perfil::Cuerpo : Perfil::Rostro;
	a.movimiento = numero(u"movimiento"_s, a.movimiento, 0, 1);
	a.zonaQuieta = numero(u"zonaQuieta"_s, a.zonaQuieta, 0, 1);
	a.velocidadMaxima = int(numero(u"velocidadMaxima"_s, a.velocidadMaxima, 1, 24));
	a.altura = numero(u"altura"_s, a.altura, -0.2, 0.2);
	a.zoomAutomatico = o.value(u"zoomAutomatico"_s).toBool(a.zoomAutomatico);
	a.esperaPerdidaS = numero(u"esperaPerdidaS"_s, a.esperaPerdidaS, 0.5, 30);
	a.alPerder = o.value(u"alPerder"_s).toString() == u"volver"_s ? AlPerder::Volver : AlPerder::Quieta;
	a.posicionAlPerder = int(numero(u"posicionAlPerder"_s, -1, -1, 127));
	a.limiteCaptacion = numero(u"limiteCaptacion"_s, a.limiteCaptacion, 0.3, 1);
	a.usarTarjeta = o.value(u"usarTarjeta"_s).toBool(true);
	a.signoPan = int(numero(u"signoPan"_s, 0, -1, 1));
	a.signoTilt = int(numero(u"signoTilt"_s, 0, -1, 1));
	a.signoIp = o.value(u"signoIp"_s).toString();
	const auto limite = [&o](const QString &nombre) -> std::optional<int> {
		if (o.value(nombre).isDouble())
			return o.value(nombre).toInt();
		return std::nullopt;
	};
	a.limiteIzquierdo = limite(u"limiteIzquierdo"_s);
	a.limiteDerecho = limite(u"limiteDerecho"_s);
	a.limiteArriba = limite(u"limiteArriba"_s);
	a.limiteAbajo = limite(u"limiteAbajo"_s);
	return a;
}

// ---- Objetivo -----------------------------------------------------------------

namespace {

double distancia(const QPointF &a, const QPointF &b)
{
	return std::hypot(a.x() - b.x(), a.y() - b.y());
}

double razonDeTamano(const QRectF &a, const QRectF &b)
{
	// El ancho cambia menos que el alto cuando la imagen corta a la persona.
	const double x = std::max(a.width(), 1e-3), y = std::max(b.width(), 1e-3);
	return std::min(x, y) / std::max(x, y);
}

} // namespace

void Objetivo::tomar(const Persona &persona, qint64 ahora)
{
	hay_ = true;
	id_ = persona.id;
	firma_ = persona.firma;
	caja_ = persona.caja;
	velocidad_ = {};
	visto_ = ahora;
}

bool Objetivo::elegir(const QPointF &punto, const QList<Persona> &personas, qint64 ahora)
{
	const Persona *mejor = nullptr;
	// Si se pisan dos, la más pequeña: la grande se puede pulsar en otro sitio.
	for (const Persona &p : personas)
		if (p.caja.contains(punto) &&
			(!mejor || p.caja.width() * p.caja.height() < mejor->caja.width() * mejor->caja.height()))
			mejor = &p;
	if (mejor)
		tomar(*mejor, ahora);
	return mejor;
}

bool Objetivo::elegirSola(const QList<Persona> &personas, double limiteCaptacion, qint64 ahora)
{
	const Persona *mejor = nullptr;
	double nota = 0;
	for (const Persona &p : personas) {
		if (p.caja.top() + 0.1 * p.caja.height() > limiteCaptacion)
			continue;
		const double n = p.caja.height() * (1 - std::abs(p.caja.center().x() - 0.5));
		if (n > nota) {
			nota = n;
			mejor = &p;
		}
	}
	if (mejor)
		tomar(*mejor, ahora);
	return mejor;
}

// De 0 a 1: cuánto se parece a la elegida. Negativa: no puede ser ella.
double Objetivo::nota(const Persona &p, qint64 ahora) const
{
	const double s = std::max(0.0, double(ahora - visto_) / 1000);
	const double color = parecido(firma_, p.firma);
	// Donde estaría si hubiera seguido igual, sin extrapolar más de un segundo.
	const QPointF esperado = caja_.center() + velocidad_ * std::min(s, 1.0);
	const double lejos = distancia(esperado, p.caja.center());
	const double tamano = razonDeTamano(caja_, p.caja);
	if (s <= 2) {
		// Recién perdida: cerca, de un tamaño parecido y con la misma ropa.
		if (lejos > 0.15 + 0.2 * s || tamano < 0.55 || color < 0.55)
			return -1;
		return color * 0.6 + (1 - std::min(lejos / 0.55, 1.0)) * 0.3 + tamano * 0.1;
	}
	// Mucho después solo vale una ropa casi igual.
	return color < 0.75 || tamano < 0.4 ? -1 : color;
}

std::optional<Persona> Objetivo::actualizar(const QList<Persona> &personas, qint64 ahora)
{
	if (!hay_)
		return std::nullopt;
	const Persona *elegida = nullptr;
	for (const Persona &p : personas)
		if (id_ && p.id == id_)
			elegida = &p;
	// Al cruzarse, los números se pueden intercambiar: si la del número ya no lleva esa
	// ropa y otra sí, es la otra.
	if (elegida && parecido(firma_, elegida->firma) < 0.4) {
		const Persona *otra = nullptr;
		for (const Persona &p : personas)
			if (&p != elegida && parecido(firma_, p.firma) > 0.7 && distancia(p.caja.center(), caja_.center()) < 0.3)
				otra = &p;
		elegida = otra;
	}
	if (!elegida) {
		double mejor = 0, segunda = 0;
		for (const Persona &p : personas) {
			const double n = nota(p, ahora);
			if (n > mejor) {
				segunda = mejor;
				mejor = n;
				elegida = &p;
			} else {
				segunda = std::max(segunda, n);
			}
		}
		// Con dos casi iguales no se adivina.
		if (mejor - segunda < 0.08)
			elegida = nullptr;
	}
	if (!elegida) {
		id_ = 0;
		return std::nullopt;
	}

	const double s = double(ahora - visto_) / 1000;
	if (s > 0 && s < 1 && elegida->id == id_) {
		const QPointF v = (elegida->caja.center() - caja_.center()) / s;
		velocidad_ = velocidad_ * 0.7 + v * 0.3;
	} else if (s >= 1) {
		velocidad_ = {};
	}
	// La ropa de referencia se actualiza despacio, y nunca con otra persona encima.
	const bool tapada = std::ranges::any_of(personas, [&](const Persona &p) {
		return &p != elegida && p.caja.intersects(elegida->caja);
	});
	if (!tapada && parecido(firma_, elegida->firma) > 0.6)
		for (size_t i = 0; i < firma_.size(); ++i)
			firma_[i] = firma_[i] * 0.97f + elegida->firma[i] * 0.03f;
	id_ = elegida->id;
	caja_ = elegida->caja;
	visto_ = ahora;
	return *elegida;
}

// ---- Conductor ----------------------------------------------------------------

double Conductor::Eje::avanzar(double error, double media, double maxima, double ganancia, double aceleracion, double dt, bool frenar)
{
	// Arranca al salir de la zona quieta y no para hasta volver cerca del centro: así no
	// se queda en el borde arrancando y parando.
	const double fin = media * 0.35;
	const double lejos = std::abs(error);
	if (moviendo && (lejos < fin || error * velocidad < 0))
		moviendo = false;
	if (!moviendo && lejos > media)
		moviendo = true;
	double meta = 0;
	if (moviendo && !frenar) {
		const double cuanto = std::clamp((lejos - fin) / (0.5 - fin) * ganancia, 0.0, 1.0);
		meta = std::copysign(std::max(1.0, maxima * std::pow(cuanto, 1.25)), error);
	}
	// Arranque y frenado progresivos; frenar puede ser más brusco que arrancar.
	const bool bajando = std::abs(meta) < std::abs(velocidad) || meta * velocidad < 0;
	const double paso = aceleracion * (bajando ? (frenar ? 1.2 : 3.0) : 1.0) * dt;
	velocidad += std::clamp(meta - velocidad, -paso, paso);
	return velocidad;
}

void Conductor::detener()
{
	*this = Conductor();
}

Mando Conductor::avanzar(const std::optional<Persona> &persona, const Ajustes &ajustes, const Camara &camara,
						 qint64 ahora)
{
	const double dt = antes_ < 0 ? 0.05 : std::clamp(double(ahora - antes_) / 1000, 0.0, 0.2);
	antes_ = ahora;
	Mando orden;

	const double suave = std::clamp(ajustes.movimiento, 0.0, 1.0);
	const double zoom = std::clamp(camara.zoom.value_or(0.3), 0.0, 1.0);
	// Con mucho acercamiento, el mismo giro se ve mucho más brusco.
	const double maxima = std::max(1.0, ajustes.velocidadMaxima * (1 - 0.8 * zoom));
	const double aceleracion = (45 - 33 * suave) * std::max(0.25, 1 - 0.8 * zoom);
	const double media = ajustes.mediaZona();
	// Con la cámara y el video con retraso, cuanto más suave, menos prisa cerca del centro.
	const double ganancia = 1.5 - 0.6 * suave;

	bool frenar = false;
	double objetivoY = 0.5;
	if (persona) {
		const QRectF &c = persona->caja;
		// El centro de la cabeza: por el alto de la persona o, si la imagen la corta, por
		// el ancho de los hombros.
		const double cabeza = c.top() + std::min(0.13 * c.height(), 0.35 * c.width() * 16 / 9);
		QPointF medida(c.center().x(), cabeza);
		if (ajustes.perfil == Perfil::Cuerpo)
			medida.setY(c.bottom() > 0.98 ? cabeza + 0.27 : c.center().y());
		if (!punto_) {
			punto_ = medida;
		} else {
			const double tau = 0.04 + 0.18 * suave;
			*punto_ += (medida - *punto_) * (1 - std::exp(-dt / tau));
		}
		vista_ = ahora;
		perdida_ = false;
		vuelta_ = false;
	} else {
		const qint64 sin = vista_ < 0 ? -1 : ahora - vista_;
		if (sin < 0 || sin >= qint64(ajustes.esperaPerdidaS * 1000)) {
			// Perdida del todo.
			perdida_ = vista_ >= 0;
			x_ = {};
			y_ = {};
			punto_.reset();
			zoom_ = 0;
			zoomDesde_ = -1;
			if (perdida_ && !vuelta_ && ajustes.alPerder == AlPerder::Volver && ajustes.posicionAlPerder >= 0 &&
				camara.responde && sin >= qint64(ajustes.esperaPerdidaS * 1000) + 2000) {
				orden.volverA = ajustes.posicionAlPerder;
				vuelta_ = true;
			}
			return orden;
		}
		// Un cuadro sin verla no es nada: se sigue igual un momento y luego se frena.
		frenar = sin > margenMs;
		zoom_ = 0;
		zoomDesde_ = -1;
	}
	if (!punto_)
		return orden;
	objetivoY = (ajustes.perfil == Perfil::Rostro ? 0.36 : 0.5) - ajustes.altura;
	const double errorX = punto_->x() - 0.5;
	const double errorY = objetivoY - punto_->y();

	double vx = x_.velocidad, vy = y_.velocidad;
	if (persona || frenar) {
		vx = x_.avanzar(errorX, media, maxima, ganancia, aceleracion, dt, frenar);
		vy = y_.avanzar(errorY, media, maxima * 20 / 24, ganancia, aceleracion, dt, frenar);
	}
	orden.pan = int(std::lround(vx));
	orden.tilt = int(std::lround(vy));

	if (persona && ajustes.zoomAutomatico) {
		const double tamano = ajustes.perfil == Perfil::Rostro ? persona->caja.width() : persona->caja.height();
		const double razon = tamano / (ajustes.perfil == Perfil::Rostro ? 0.34 : 0.74);
		// Solo con la persona bien encuadrada, y tras un segundo fuera de medida.
		const bool centrada = std::abs(errorX) <= media * 1.2 && std::abs(errorY) <= media * 1.5;
		const int quiere = razon < 0.75 ? 1 : razon > 1.3 ? -1 : 0;
		if (zoom_ && (!centrada || (zoom_ > 0 ? razon > 0.92 : razon < 1.1))) {
			zoom_ = 0;
			zoomDesde_ = -1;
		} else if (!zoom_ && centrada && quiere) {
			if (zoomDesde_ < 0)
				zoomDesde_ = ahora;
			if (ahora - zoomDesde_ >= 1000)
				zoom_ = quiere;
		} else if (!zoom_) {
			zoomDesde_ = -1;
		}
		orden.zoom = zoom_;
	}

	// Zonas límite: no se gira más allá del escenario.
	if (camara.posicion) {
		const QPoint p = *camara.posicion;
		// Sin haber aprendido el sentido, dos límites enfrentados ya lo dicen.
		const auto sentido = [](int aprendido, const std::optional<int> &menor, const std::optional<int> &mayor) {
			return aprendido ? aprendido : menor && mayor && *menor != *mayor ? (*mayor > *menor ? 1 : -1) : 0;
		};
		const int sx = sentido(ajustes.signoPan, ajustes.limiteIzquierdo, ajustes.limiteDerecho);
		const int sy = sentido(ajustes.signoTilt, ajustes.limiteAbajo, ajustes.limiteArriba);
		if (sx && ((orden.pan < 0 && ajustes.limiteIzquierdo && sx * p.x() <= sx * *ajustes.limiteIzquierdo) ||
				   (orden.pan > 0 && ajustes.limiteDerecho && sx * p.x() >= sx * *ajustes.limiteDerecho))) {
			orden.pan = 0;
			x_ = {};
		}
		if (sy && ((orden.tilt > 0 && ajustes.limiteArriba && sy * p.y() >= sy * *ajustes.limiteArriba) ||
				   (orden.tilt < 0 && ajustes.limiteAbajo && sy * p.y() <= sy * *ajustes.limiteAbajo))) {
			orden.tilt = 0;
			y_ = {};
		}
	}
	return orden;
}

} // namespace Seguimiento
