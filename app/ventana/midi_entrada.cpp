#include "midi_entrada.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

#include <chrono>
#include <map>

namespace {

class Winmm : public AparatosMidi {
public:
	~Winmm() override
	{
		while (!abiertos_.empty())
			cerrar(abiertos_.begin()->first);
	}
	QStringList lista() override
	{
		QStringList nombres;
		const UINT cuantos = midiInGetNumDevs();
		for (UINT i = 0; i < cuantos; ++i) {
			MIDIINCAPSW datos{};
			if (midiInGetDevCapsW(i, &datos, sizeof(datos)) != MMSYSERR_NOERROR)
				continue;
			QString nombre = QString::fromWCharArray(datos.szPname);
			// Dos iguales: se distinguen por el orden.
			for (int n = 2; nombres.contains(nombre); ++n)
				nombre = QString::fromWCharArray(datos.szPname) + QStringLiteral(" (%1)").arg(n);
			nombres.append(nombre);
		}
		return nombres;
	}
	bool abrir(const QString &nombre, Recibir recibir) override
	{
		const int i = int(lista().indexOf(nombre));
		if (i < 0)
			return false;
		auto a = std::make_unique<Abierto>();
		a->recibir = std::move(recibir);
		if (midiInOpen(&a->puerto, UINT(i), reinterpret_cast<DWORD_PTR>(&Winmm::llega),
					   reinterpret_cast<DWORD_PTR>(a.get()), CALLBACK_FUNCTION) != MMSYSERR_NOERROR)
			return false;
		if (midiInStart(a->puerto) != MMSYSERR_NOERROR) {
			midiInClose(a->puerto);
			return false;
		}
		abiertos_.emplace(nombre, std::move(a));
		return true;
	}
	void cerrar(const QString &nombre) override
	{
		const auto it = abiertos_.find(nombre);
		if (it == abiertos_.end())
			return;
		midiInStop(it->second->puerto);
		midiInReset(it->second->puerto);
		midiInClose(it->second->puerto);
		abiertos_.erase(it);
	}

private:
	struct Abierto {
		HMIDIIN puerto = nullptr;
		Recibir recibir;
	};
	static void CALLBACK llega(HMIDIIN, UINT mensaje, DWORD_PTR datos, DWORD_PTR primero, DWORD_PTR)
	{
		if (mensaje == MIM_DATA)
			reinterpret_cast<Abierto *>(datos)->recibir(quint32(primero));
	}
	std::map<QString, std::unique_ptr<Abierto>> abiertos_;
};

} // namespace

std::unique_ptr<AparatosMidi> aparatosWinmm()
{
	return std::make_unique<Winmm>();
}

EntradaMidi::EntradaMidi(std::unique_ptr<AparatosMidi> aparatos, int cadaMs) : aparatos_(std::move(aparatos))
{
	hilo_ = std::thread([this, cadaMs] { correr(cadaMs); });
}

EntradaMidi::~EntradaMidi()
{
	{
		const std::lock_guard bloqueo(mutex_);
		parar_ = true;
	}
	despertar_.notify_all();
	hilo_.join();
}

QStringList EntradaMidi::conectados() const
{
	const std::lock_guard bloqueo(mutex_);
	return conectados_;
}

void EntradaMidi::publicar(const QStringList &abiertos)
{
	{
		const std::lock_guard bloqueo(mutex_);
		if (abiertos == conectados_)
			return;
		conectados_ = abiertos;
	}
	QMetaObject::invokeMethod(
		this,
		[this] {
			if (alCambiarAparatos)
				alCambiarAparatos();
		},
		Qt::QueuedConnection);
}

void EntradaMidi::correr(int cadaMs)
{
	const AparatosMidi::Recibir recibir = [this](quint32 crudo) {
		QMetaObject::invokeMethod(
			this,
			[this, crudo] {
				if (alMensaje)
					alMensaje(crudo);
			},
			Qt::QueuedConnection);
	};
	QStringList abiertos;
	std::unique_lock bloqueo(mutex_);
	while (!parar_) {
		bloqueo.unlock();
		const QStringList hay = aparatos_->lista();
		for (qsizetype i = abiertos.size() - 1; i >= 0; --i)
			if (!hay.contains(abiertos.at(i))) {
				aparatos_->cerrar(abiertos.at(i));
				abiertos.removeAt(i);
			}
		// Lo que no se deja abrir se vuelve a intentar en la siguiente vuelta.
		for (const QString &nombre : hay)
			if (!abiertos.contains(nombre) && aparatos_->abrir(nombre, recibir))
				abiertos.append(nombre);
		publicar(abiertos);
		bloqueo.lock();
		despertar_.wait_for(bloqueo, std::chrono::milliseconds(cadaMs), [this] { return parar_; });
	}
	bloqueo.unlock();
	for (const QString &nombre : abiertos)
		aparatos_->cerrar(nombre);
}
