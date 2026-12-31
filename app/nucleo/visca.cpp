#include "visca.h"

#include <QtEndian>

#include <algorithm>

namespace Visca {

namespace {

QByteArray mensaje(std::initializer_list<int> cuerpo)
{
	QByteArray m(1, '\x81');
	for (const int b : cuerpo)
		m.append(char(b));
	m.append('\xFF');
	return m;
}

int byte(const QByteArray &m, qsizetype i)
{
	return static_cast<unsigned char>(m.at(i));
}

// Cada byte lleva cuatro bits, del más alto al más bajo.
std::optional<int> numero(const QByteArray &datos, qsizetype desde, qsizetype cuantos)
{
	int v = 0;
	for (qsizetype i = desde; i < desde + cuantos; ++i) {
		if (byte(datos, i) > 0x0F)
			return {};
		v = v << 4 | byte(datos, i);
	}
	return v;
}

} // namespace

QByteArray mover(int pan, int tilt, int velPan, int velTilt)
{
	return mensaje({0x01, 0x06, 0x01, std::clamp(velPan, 1, velocidadPanMaxima),
					std::clamp(velTilt, 1, velocidadTiltMaxima), pan < 0 ? 1 : pan > 0 ? 2 : 3,
					tilt > 0 ? 1 : tilt < 0 ? 2 : 3});
}

QByteArray detener()
{
	return mensaje({0x01, 0x06, 0x01, 0x03, 0x03, 0x03, 0x03});
}

QByteArray zoom(int sentido, int velocidad)
{
	int orden = sentido > 0 ? 0x02 : sentido < 0 ? 0x03 : 0x00;
	// Con velocidad son «2p» (acercar) y «3p» (alejar).
	if (sentido && velocidad >= 0)
		orden = orden << 4 | std::min(velocidad, 7);
	return mensaje({0x01, 0x04, 0x07, orden});
}

QByteArray leerZoom()
{
	return mensaje({0x09, 0x04, 0x47});
}

QByteArray fijarZoom(int posicion)
{
	const int p = std::clamp(posicion, 0, 0xFFFF);
	return mensaje({0x01, 0x04, 0x47, p >> 12 & 0x0F, p >> 8 & 0x0F, p >> 4 & 0x0F, p & 0x0F});
}

QByteArray guardarMemoria(int memoria)
{
	return mensaje({0x01, 0x04, 0x3F, 0x01, std::clamp(memoria, 0, memorias - 1)});
}

QByteArray recordarMemoria(int memoria)
{
	return mensaje({0x01, 0x04, 0x3F, 0x02, std::clamp(memoria, 0, memorias - 1)});
}

QByteArray leerPosicion()
{
	return mensaje({0x09, 0x06, 0x12});
}

std::optional<Respuesta> leer(const QByteArray &m)
{
	// «y0 … FF», con y de 9 a F según la dirección de la cámara.
	if (m.size() < 3 || byte(m, 0) < 0x90 || (byte(m, 0) & 0x0F) || byte(m, m.size() - 1) != 0xFF)
		return {};
	Respuesta r;
	const int clase = byte(m, 1) >> 4;
	r.socket = byte(m, 1) & 0x0F;
	if (clase == 4 && m.size() == 3) {
		r.tipo = Tipo::Confirmacion;
	} else if (clase == 5 && m.size() == 3) {
		r.tipo = Tipo::Fin;
	} else if (clase == 5) {
		r.tipo = Tipo::Datos;
		r.datos = m.mid(2, m.size() - 3);
	} else if (clase == 6 && m.size() == 4) {
		r.tipo = Tipo::Error;
		r.error = byte(m, 2);
	} else {
		return {};
	}
	return r;
}

std::optional<int> zoomDe(const Respuesta &r)
{
	return r.tipo == Tipo::Datos && r.datos.size() == 4 ? numero(r.datos, 0, 4) : std::nullopt;
}

std::optional<QPoint> posicionDe(const Respuesta &r)
{
	// Cuatro bytes por eje; algunas cámaras dan el giro con cinco.
	if (r.tipo != Tipo::Datos || (r.datos.size() != 8 && r.datos.size() != 9))
		return {};
	const qsizetype largo = r.datos.size() - 4;
	const std::optional<int> pan = numero(r.datos, 0, largo), tilt = numero(r.datos, largo, 4);
	if (!pan || !tilt)
		return {};
	const auto conSigno = [](int v, int bits) { return v >= 1 << (bits - 1) ? v - (1 << bits) : v; };
	return QPoint(conSigno(*pan, int(largo) * 4), conSigno(*tilt, 16));
}

QByteArray conCabecera(quint16 tipo, quint32 secuencia, const QByteArray &datos)
{
	QByteArray c(8, '\0');
	qToBigEndian(tipo, c.data());
	qToBigEndian(quint16(datos.size()), c.data() + 2);
	qToBigEndian(secuencia, c.data() + 4);
	return c + datos;
}

std::optional<Paquete> sinCabecera(const QByteArray &d)
{
	if (d.size() < 8 || qFromBigEndian<quint16>(d.constData() + 2) != d.size() - 8)
		return {};
	return Paquete{qFromBigEndian<quint16>(d.constData()), qFromBigEndian<quint32>(d.constData() + 4), d.mid(8)};
}

QList<QByteArray> cortar(QByteArray &bufer)
{
	QList<QByteArray> lista;
	for (qsizetype fin; (fin = bufer.indexOf('\xFF')) >= 0;) {
		lista.append(bufer.left(fin + 1));
		bufer.remove(0, fin + 1);
	}
	// Basura sin fin: ningún mensaje es tan largo.
	if (bufer.size() > 64)
		bufer.clear();
	return lista;
}

void Ordenes::parar(Canal &c)
{
	c.activo = false;
	c.cambiado = false;
	c.urgente = true;
	c.paradas = paradas;
}

void Ordenes::mover(const Movimiento &m, qint64 ahora)
{
	renovado_ = ahora;
	const QByteArray ordenes[2] = {
		m.pan || m.tilt ? Visca::mover(m.pan, m.tilt, m.velPan, m.velTilt) : QByteArray(),
		m.zoom ? zoom(m.zoom, m.velZoom) : QByteArray()};
	for (int i = 0; i < 2; ++i) {
		Canal &c = canales_[i];
		if (ordenes[i].isEmpty()) {
			if (c.activo)
				parar(c);
			continue;
		}
		c.cambiado = c.cambiado || !c.activo || c.orden != ordenes[i];
		c.orden = ordenes[i];
		c.activo = true;
		c.urgente = false;
		c.paradas = 0;
	}
}

bool Ordenes::renovar(qint64 ahora)
{
	if (!moviendo() || ahora - renovado_ > topeMs)
		return false;
	renovado_ = ahora;
	return true;
}

void Ordenes::detener()
{
	for (Canal &c : canales_)
		parar(c);
}

std::optional<QByteArray> Ordenes::siguiente(qint64 ahora)
{
	if (moviendo() && ahora - renovado_ > topeMs)
		for (Canal &c : canales_)
			if (c.activo)
				parar(c);
	const QByteArray parada[2] = {Visca::detener(), zoom(0)};
	const auto mandar = [this, ahora](Canal &c, const QByteArray &m) {
		c.enviado = ultimo_ = ahora;
		c.cambiado = false;
		return m;
	};
	for (int i = 0; i < 2; ++i) {
		Canal &c = canales_[i];
		if (c.urgente) {
			c.urgente = false;
			--c.paradas;
			return mandar(c, parada[i]);
		}
	}
	if (!puede(ahora))
		return {};
	for (int i = 0; i < 2; ++i) {
		Canal &c = canales_[i];
		if (c.paradas > 0 && ahora - c.enviado >= separacionParadaMs) {
			--c.paradas;
			return mandar(c, parada[i]);
		}
	}
	// Primero lo nuevo; después, repetir lo que sigue: compensa los paquetes perdidos.
	for (Canal &c : canales_)
		if (c.activo && c.cambiado)
			return mandar(c, c.orden);
	for (Canal &c : canales_)
		if (c.activo && ahora - c.enviado >= repeticionMs)
			return mandar(c, c.orden);
	return {};
}

} // namespace Visca
