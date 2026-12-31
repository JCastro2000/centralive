#include "enlace.h"

#define NOMINMAX
#include <windows.h>

#include <atomic>
#include <cstring>

namespace Enlace {

namespace {

constexpr quint32 magia = 0x53454731; // «SEG1».
constexpr unsigned nuevo = 4;         // Marca en «medio»: nadie lo ha leído.

struct PersonaPlana {
	int id;
	float x, y, ancho, alto, confianza;
	float firma[12];
};

struct Hueco {
	int ancho, alto;
	qint64 marca;
	uchar datos[anchoMaximo * altoMaximo * 4];
};

} // namespace

struct Compartido {
	quint32 magia;
	// Triple hueco: el programa escribe en el suyo y lo cambia por el del medio; el
	// ayudante cambia el suyo por el del medio si es nuevo.
	std::atomic<unsigned> medio;
	std::atomic<quint32> latido;
	std::atomic<quint32> estado;
	std::atomic<quint32> tarjeta;
	// Impar mientras se escribe el resultado.
	std::atomic<quint32> secuencia;
	quint32 numero;
	qint64 marca;
	float msAnalisis;
	int cuantas;
	PersonaPlana personas[personasMaximas];
	Hueco huecos[3];
};

static_assert(std::atomic<unsigned>::is_always_lock_free);

std::unique_ptr<Canal> Canal::mapear(const QString &nombre, bool crearlo)
{
	std::unique_ptr<Canal> canal(new Canal);
	const std::wstring mapa = (QStringLiteral("Local\\") + nombre).toStdWString();
	const std::wstring evento = (QStringLiteral("Local\\") + nombre + QStringLiteral("-aviso")).toStdWString();
	if (crearlo) {
		canal->mapa_ = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Compartido),
										  mapa.c_str());
		canal->evento_ = CreateEventW(nullptr, FALSE, FALSE, evento.c_str());
	} else {
		canal->mapa_ = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, mapa.c_str());
		canal->evento_ = OpenEventW(EVENT_MODIFY_STATE | SYNCHRONIZE, FALSE, evento.c_str());
	}
	if (!canal->mapa_ || !canal->evento_)
		return nullptr;
	canal->c_ = static_cast<Compartido *>(MapViewOfFile(canal->mapa_, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Compartido)));
	if (!canal->c_)
		return nullptr;
	if (crearlo) {
		// La memoria nueva viene a ceros.
		canal->c_->medio = 1;
		canal->c_->magia = magia;
		canal->hueco_ = 0;
	} else {
		if (canal->c_->magia != magia)
			return nullptr;
		canal->hueco_ = 2;
	}
	return canal;
}

std::unique_ptr<Canal> Canal::crear(const QString &nombre)
{
	return mapear(nombre, true);
}

std::unique_ptr<Canal> Canal::abrir(const QString &nombre)
{
	return mapear(nombre, false);
}

Canal::~Canal()
{
	if (c_)
		UnmapViewOfFile(c_);
	if (mapa_)
		CloseHandle(mapa_);
	if (evento_)
		CloseHandle(evento_);
}

bool Canal::poner(const uchar *bgra, int ancho, int alto, int paso, qint64 marca)
{
	if (ancho <= 0 || alto <= 0 || ancho > anchoMaximo || alto > altoMaximo)
		return false;
	Hueco &h = c_->huecos[hueco_];
	h.ancho = ancho;
	h.alto = alto;
	h.marca = marca;
	for (int y = 0; y < alto; ++y)
		std::memcpy(h.datos + size_t(y) * ancho * 4, bgra + qsizetype(y) * paso, size_t(ancho) * 4);
	hueco_ = c_->medio.exchange(hueco_ | nuevo) & 3;
	SetEvent(evento_);
	return true;
}

bool Canal::tomar(Cuadro &cuadro)
{
	if (!(c_->medio.load() & nuevo))
		return false;
	hueco_ = c_->medio.exchange(hueco_) & 3;
	const Hueco &h = c_->huecos[hueco_];
	if (h.ancho <= 0 || h.alto <= 0 || h.ancho > anchoMaximo || h.alto > altoMaximo)
		return false;
	cuadro = {h.datos, h.ancho, h.alto, h.marca};
	return true;
}

bool Canal::esperar(int ms, void *padre) const
{
	const HANDLE cuales[] = {evento_, padre};
	return WaitForMultipleObjects(padre ? 2 : 1, cuales, FALSE, DWORD(ms)) != WAIT_OBJECT_0 + 1;
}

void Canal::publicar(const Resultado &r)
{
	c_->secuencia.fetch_add(1);
	std::atomic_thread_fence(std::memory_order_seq_cst);
	c_->numero = r.numero;
	c_->marca = r.marca;
	c_->msAnalisis = r.msAnalisis;
	c_->cuantas = int(std::min<qsizetype>(r.personas.size(), personasMaximas));
	for (int i = 0; i < c_->cuantas; ++i) {
		const Seguimiento::Persona &p = r.personas[i];
		PersonaPlana &d = c_->personas[i];
		d = {p.id, float(p.caja.x()), float(p.caja.y()), float(p.caja.width()), float(p.caja.height()), p.confianza, {}};
		std::copy(p.firma.begin(), p.firma.end(), d.firma);
	}
	std::atomic_thread_fence(std::memory_order_seq_cst);
	c_->secuencia.fetch_add(1);
}

bool Canal::leer(Resultado &r, quint32 visto) const
{
	for (int intento = 0; intento < 3; ++intento) {
		const quint32 antes = c_->secuencia.load();
		if (antes & 1)
			continue;
		std::atomic_thread_fence(std::memory_order_seq_cst);
		Resultado leido;
		leido.numero = c_->numero;
		leido.marca = c_->marca;
		leido.msAnalisis = c_->msAnalisis;
		const int n = std::clamp(c_->cuantas, 0, personasMaximas);
		for (int i = 0; i < n; ++i) {
			const PersonaPlana &p = c_->personas[i];
			Seguimiento::Persona persona{p.id, QRectF(p.x, p.y, p.ancho, p.alto), p.confianza, {}};
			std::copy(std::begin(p.firma), std::end(p.firma), persona.firma.begin());
			leido.personas.append(persona);
		}
		std::atomic_thread_fence(std::memory_order_seq_cst);
		if (c_->secuencia.load() != antes)
			continue;
		if (leido.numero == visto)
			return false;
		r = std::move(leido);
		return true;
	}
	return false;
}

quint32 Canal::latido() const
{
	return c_->latido.load();
}

void Canal::latir()
{
	c_->latido.fetch_add(1);
}

Estado Canal::estado() const
{
	return Estado(c_->estado.load());
}

bool Canal::usaTarjeta() const
{
	return c_->tarjeta.load() != 0;
}

void Canal::ponerEstado(Estado estado, bool tarjeta)
{
	c_->tarjeta = tarjeta;
	c_->estado = quint32(estado);
}

} // namespace Enlace
