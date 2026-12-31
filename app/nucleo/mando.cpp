#include "mando.h"

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace Mando {

QString nombreDeBoton(int boton, Tipo tipo)
{
	const bool ps = tipo == Tipo::PlayStation;
	const bool nin = tipo == Tipo::Nintendo;
	switch (boton) {
	case Sur: return ps ? u"Cruz (✕)"_s : nin ? u"Botón B"_s : u"Botón A"_s;
	case Este: return ps ? u"Círculo (○)"_s : nin ? u"Botón A"_s : u"Botón B"_s;
	case Oeste: return ps ? u"Cuadrado (□)"_s : nin ? u"Botón Y"_s : u"Botón X"_s;
	case Norte: return ps ? u"Triángulo (△)"_s : nin ? u"Botón X"_s : u"Botón Y"_s;
	case Atras: return ps ? u"Share / Select"_s : nin ? u"Botón −"_s : u"Vista (Back)"_s;
	case Guia: return ps ? u"Botón PS"_s : nin ? u"Botón Home"_s : u"Botón Xbox"_s;
	case Inicio: return ps ? u"Options / Start"_s : nin ? u"Botón +"_s : u"Menú (Start)"_s;
	case PalancaIzquierda: return ps ? u"Pulsar palanca izquierda (L3)"_s : u"Pulsar palanca izquierda"_s;
	case PalancaDerecha: return ps ? u"Pulsar palanca derecha (R3)"_s : u"Pulsar palanca derecha"_s;
	case HombroIzquierdo: return ps ? u"L1"_s : nin ? u"L"_s : u"LB"_s;
	case HombroDerecho: return ps ? u"R1"_s : nin ? u"R"_s : u"RB"_s;
	case CrucetaArriba: return u"Cruceta arriba"_s;
	case CrucetaAbajo: return u"Cruceta abajo"_s;
	case CrucetaIzquierda: return u"Cruceta izquierda"_s;
	case CrucetaDerecha: return u"Cruceta derecha"_s;
	case Extra1: return u"Botón extra"_s;
	case Paleta1: return u"Paleta trasera 1"_s;
	case Paleta2: return u"Paleta trasera 2"_s;
	case Paleta3: return u"Paleta trasera 3"_s;
	case Paleta4: return u"Paleta trasera 4"_s;
	case Tactil: return u"Panel táctil"_s;
	}
	return u"Botón %1"_s.arg(boton);
}

bool deMantener(const QString &accion)
{
	return accion.startsWith(u"mando:"_s);
}

QMap<int, QString> Ajustes::deFabrica()
{
	// Solo dos cambian lo que está al aire, y las pidió el operador: L1 intercambia lo
	// que está al aire con el Previo y R1 la cámara general y la PTZ.
	return {{Sur, u"ptz:1"_s},
			{Este, u"ptz:2"_s},
			{Oeste, u"ptz:3"_s},
			{Norte, u"ptz:4"_s},
			{HombroIzquierdo, u"lanzar"_s},
			{HombroDerecho, u"ptz:alternar"_s},
			{Inicio, u"ptz:seguir"_s},
			{Atras, u"ptz:detener"_s},
			{PalancaIzquierda, accionLento},
			{CrucetaArriba, accionArriba},
			{CrucetaAbajo, accionAbajo},
			{CrucetaIzquierda, accionIzquierda},
			{CrucetaDerecha, accionDerecha}};
}

void Ajustes::quitar(const QString &accion)
{
	acciones.removeIf([&accion](const auto &it) { return it.value() == accion; });
}

void Ajustes::asignar(int boton, const QString &accion)
{
	quitar(accion);
	if (accion.isEmpty())
		acciones.remove(boton);
	else
		acciones.insert(boton, accion);
}

QList<int> Ajustes::botonesDe(const QString &accion) const
{
	return acciones.keys(accion);
}

QJsonObject Ajustes::aJson() const
{
	// Los botones, solo lo que se aparta de lo de fábrica.
	const QMap<int, QString> fabrica = deFabrica();
	QJsonObject cambios;
	for (int b = 0; b < botones; ++b)
		if (acciones.value(b) != fabrica.value(b))
			cambios.insert(QString::number(b), acciones.value(b));
	return {{u"segundoPlano"_s, segundoPlano},
			{u"elegido"_s, elegido},
			{u"zonaMuerta"_s, zonaMuerta},
			{u"curva"_s, curva},
			{u"invertirVertical"_s, invertirVertical},
			{u"invertirHorizontal"_s, invertirHorizontal},
			{u"palancaDerecha"_s, palancaDerecha},
			{u"cambiarGatillos"_s, cambiarGatillos},
			{u"velocidad"_s, velocidad},
			{u"velocidadLenta"_s, velocidadLenta},
			{u"velocidadZoom"_s, velocidadZoom},
			{u"botones"_s, cambios},
			{u"ensenados"_s, ensenados}};
}

Ajustes Ajustes::deJson(const QJsonObject &o)
{
	Ajustes a;
	a.segundoPlano = o[u"segundoPlano"_s].toBool(a.segundoPlano);
	a.elegido = o[u"elegido"_s].toString();
	a.zonaMuerta = std::clamp(o[u"zonaMuerta"_s].toInt(a.zonaMuerta), 3, 50);
	a.curva = std::clamp(o[u"curva"_s].toDouble(a.curva), 1.0, 4.0);
	a.invertirVertical = o[u"invertirVertical"_s].toBool();
	a.invertirHorizontal = o[u"invertirHorizontal"_s].toBool();
	a.palancaDerecha = o[u"palancaDerecha"_s].toBool();
	a.cambiarGatillos = o[u"cambiarGatillos"_s].toBool();
	a.velocidad = std::clamp(o[u"velocidad"_s].toInt(a.velocidad), 1, Visca::velocidadPanMaxima);
	a.velocidadLenta = std::clamp(o[u"velocidadLenta"_s].toInt(a.velocidadLenta), 1, Visca::velocidadPanMaxima);
	a.velocidadZoom = std::clamp(o[u"velocidadZoom"_s].toInt(a.velocidadZoom), 0, 7);
	const QJsonObject cambios = o[u"botones"_s].toObject();
	for (auto it = cambios.constBegin(); it != cambios.constEnd(); ++it) {
		bool bien = false;
		const int b = it.key().toInt(&bien);
		if (!bien || b < 0 || b >= botones)
			continue;
		if (it.value().toString().isEmpty())
			a.acciones.remove(b);
		else
			a.acciones.insert(b, it.value().toString());
	}
	a.ensenados = o[u"ensenados"_s].toObject();
	return a;
}

namespace {

// La velocidad entera de un nivel continuo: la anterior se mantiene mientras el nivel no
// se aleje claramente de ella.
int escalon(double nivel, int anterior, int minimo, int maximo)
{
	if (anterior >= minimo && anterior <= maximo && std::abs(nivel - anterior) <= 0.7)
		return anterior;
	return std::clamp(int(std::lround(nivel)), minimo, maximo);
}

constexpr double gatilloEntra = 0.12;
constexpr double gatilloSale = 0.08;
constexpr double gatilloReposo = 0.15;

} // namespace

bool sinMover(const Estado &e, const Ajustes &a)
{
	const double radio = a.palancaDerecha ? std::hypot(e.rx, e.ry) : std::hypot(e.lx, e.ly);
	if (radio > a.zonaMuerta / 100.0 || e.zi > gatilloReposo || e.zd > gatilloReposo)
		return false;
	for (auto it = a.acciones.constBegin(); it != a.acciones.constEnd(); ++it)
		if (e.pulsado(it.key()) && it.value() != accionLento && deMantener(it.value()))
			return false;
	return true;
}

bool enReposo(const Estado &e, const Ajustes &a)
{
	return !e.pulsados && sinMover(e, a);
}

Visca::Movimiento Conversor::convertir(const Estado &e, const Ajustes &a)
{
	bool lento = false, arriba = false, abajo = false, izquierda = false, derecha = false;
	for (auto it = a.acciones.constBegin(); it != a.acciones.constEnd(); ++it) {
		if (!e.pulsado(it.key()))
			continue;
		lento |= it.value() == accionLento;
		arriba |= it.value() == accionArriba;
		abajo |= it.value() == accionAbajo;
		izquierda |= it.value() == accionIzquierda;
		derecha |= it.value() == accionDerecha;
	}
	const double x = a.palancaDerecha ? e.rx : e.lx;
	const double y = a.palancaDerecha ? e.ry : e.ly;
	const double r = std::hypot(x, y);
	const double zm = a.zonaMuerta / 100.0;
	// Para salir del reposo hay que pasar la zona muerta; para volver, bajar un poco más.
	girando_ = r > (girando_ ? zm * 0.85 : zm);

	int pan = 0, tilt = 0;
	double nivelPan = 0, nivelTilt = 0;
	const double aTilt = double(Visca::velocidadTiltMaxima) / Visca::velocidadPanMaxima;
	if (girando_) {
		const double n = std::clamp((r - zm) / (1 - zm), 0.0, 1.0);
		const double fuerza = std::pow(n, a.curva);
		const double ux = x / r, uy = y / r;
		// Casi en horizontal o vertical, el otro eje no se arrastra.
		const auto entra = [](double parte, bool ya) { return std::abs(parte) > (ya ? 0.17 : 0.24); };
		pan = entra(ux, pan_ != 0) ? (ux > 0 ? 1 : -1) : 0;
		tilt = entra(uy, tilt_ != 0) ? (uy < 0 ? 1 : -1) : 0;
		const int maximo = lento ? std::min(a.velocidadLenta, a.velocidad) : a.velocidad;
		nivelPan = std::abs(ux) * fuerza * maximo;
		nivelTilt = std::abs(uy) * fuerza * maximo * aTilt;
	} else if (izquierda || derecha || arriba || abajo) {
		pan = int(derecha) - int(izquierda);
		tilt = int(arriba) - int(abajo);
		nivelPan = a.velocidadLenta;
		nivelTilt = a.velocidadLenta * aTilt;
	}
	// Se guarda sin invertir: la histéresis mira la palanca.
	pan_ = pan;
	tilt_ = tilt;
	if (a.invertirHorizontal)
		pan = -pan;
	if (a.invertirVertical)
		tilt = -tilt;

	const double neto = (e.zd - e.zi) * (a.cambiarGatillos ? -1 : 1);
	const bool zoomea = std::abs(neto) > (zoom_ ? gatilloSale : gatilloEntra);
	const int zoom = zoomea ? (neto > 0 ? 1 : -1) : 0;
	zoom_ = zoom;
	velPan_ = pan ? escalon(nivelPan, velPan_, 1, Visca::velocidadPanMaxima) : 0;
	velTilt_ = tilt ? escalon(nivelTilt, velTilt_, 1, Visca::velocidadTiltMaxima) : 0;
	const int maximoZoom = lento ? std::min(a.velocidadZoom, 1) : a.velocidadZoom;
	const double nivelZoom = std::clamp((std::abs(neto) - 0.1) / 0.85, 0.0, 1.0) * maximoZoom;
	velZoom_ = zoom ? escalon(nivelZoom, velZoom_, 0, 7) : -1;

	Visca::Movimiento m;
	m.pan = pan;
	m.tilt = tilt;
	m.zoom = zoom;
	// Sin giro, velocidades fijas: así dos órdenes quietas son iguales.
	if (pan || tilt) {
		m.velPan = std::max(1, velPan_);
		m.velTilt = std::max(1, velTilt_);
	}
	m.velZoom = velZoom_;
	return m;
}

Reparto::Turno Reparto::mirar(const QList<Lectura> &controles, const Ajustes &a, qint64 ahora)
{
	Turno turno;
	const quint64 antes = activo_;
	// Los que ya no están se olvidan.
	vistos_.removeIf([&controles](const auto &it) {
		return std::ranges::none_of(controles, [&it](const Lectura &l) { return l.id == it.key(); });
	});
	const auto admite = [&a](const Lectura &l) { return a.elegido.isEmpty() || l.clave == a.elegido; };
	if (std::ranges::none_of(controles, [&](const Lectura &l) { return l.id == activo_ && admite(l); }))
		activo_ = 0;

	quint64 relevo = 0;
	QHash<quint64, quint32> nuevos;
	for (const Lectura &l : controles) {
		auto it = vistos_.find(l.id);
		if (it == vistos_.end())
			it = vistos_.insert(l.id, {ahora});
		Visto &v = *it;
		Estado e = l.estado;
		e.pulsados |= l.pulsadosDesde;
		const bool reposo = enReposo(e, a);
		if (!reposo)
			v.reposoDesde = -1;
		else if (v.reposoDesde < 0)
			v.reposoDesde = ahora;
		if (!v.listo) {
			v.listo = reposo && ahora - v.llego >= asientoMs && ahora - v.reposoDesde >= centroMs;
		} else {
			nuevos.insert(l.id, e.pulsados & ~v.antes);
			if (!reposo && !v.tocado && admite(l))
				relevo = l.id;
			v.tocado = !reposo;
		}
		v.antes = l.estado.pulsados;
	}
	if (relevo && relevo != activo_) {
		const auto v = vistos_.constFind(activo_);
		const bool libre = v == vistos_.constEnd() || (v->reposoDesde >= 0 && ahora - v->reposoDesde >= relevoMs);
		if (libre)
			activo_ = relevo;
	}
	turno.activo = activo_;
	turno.cambio = activo_ != antes;
	for (const Lectura &l : controles)
		if (l.id == activo_) {
			turno.estado = l.estado;
			turno.nuevos = nuevos.value(l.id);
		}
	return turno;
}

} // namespace Mando
