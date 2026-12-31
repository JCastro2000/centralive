#include "sonido.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <obs-module.h>

#include <audioclient.h>
#include <avrt.h>
#include <mmdeviceapi.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <thread>
#include <vector>

// ---------------------------------------------------------------- fundido

namespace {

constexpr const char *idFundido = "transmision_fundido";

struct Fundido {
	std::atomic<bool> encendido = true;
	std::atomic<bool> desdeCero = false;
	std::atomic<int> ms = 10;
	float ganancia = 1; // Solo la toca el hilo de audio.
};

struct obs_audio_data *fundirAudio(void *datos, struct obs_audio_data *audio)
{
	auto *f = static_cast<Fundido *>(datos);
	if (f->desdeCero.exchange(false))
		f->ganancia = 0;
	const float objetivo = f->encendido ? 1.0f : 0.0f;
	if (f->ganancia == 1 && objetivo == 1)
		return audio;
	// Se cuenta en muestras: un hueco no gasta rampa.
	const float paso = 1000.0f / (float(std::max(10, f->ms.load())) * float(audio_output_get_sample_rate(obs_get_audio())));
	const size_t canales = audio_output_get_channels(obs_get_audio());
	for (uint32_t i = 0; i < audio->frames; ++i) {
		f->ganancia = objetivo > f->ganancia ? std::min(objetivo, f->ganancia + paso)
											 : std::max(objetivo, f->ganancia - paso);
		for (size_t c = 0; c < canales; ++c)
			if (audio->data[c])
				reinterpret_cast<float *>(audio->data[c])[i] *= f->ganancia;
	}
	return audio;
}

} // namespace

void registrarFundido()
{
	static obs_source_info info = {};
	info.id = idFundido;
	info.type = OBS_SOURCE_TYPE_FILTER;
	info.output_flags = OBS_SOURCE_AUDIO;
	info.get_name = [](void *) { return "Fundido del sonido"; };
	info.create = [](obs_data_t *, obs_source_t *) -> void * { return new Fundido; };
	info.destroy = [](void *datos) { delete static_cast<Fundido *>(datos); };
	info.filter_audio = fundirAudio;
	obs_register_source(&info);
}

obs_source_t *ponerFundido(obs_source_t *fuente)
{
	obs_source_t *filtro = obs_source_create_private(idFundido, "fundido", nullptr);
	obs_source_filter_add(fuente, filtro);
	obs_source_release(filtro);
	return filtro;
}

bool esFundido(obs_source_t *filtro)
{
	return std::strcmp(obs_source_get_id(filtro), idFundido) == 0;
}

void fundir(obs_source_t *filtro, bool encender, int ms, bool desdeCero)
{
	if (!filtro)
		return;
	auto *f = static_cast<Fundido *>(obs_obj_get_data(filtro));
	f->ms = ms;
	f->encendido = encender;
	if (desdeCero)
		f->desdeCero = true;
}

// ---------------------------------------------------------------- Bus

void Bus::poner(const void *fuente, float ganancia, int rampaMs, int retrasoMs)
{
	const std::lock_guard bloqueo(mutex_);
	Pista &p = pistas_[fuente];
	if (retrasoMs != p.retrasoMs) {
		p.retrasoMs = retrasoMs;
		p.cebada = false;
	}
	if (ganancia == p.objetivo)
		return;
	p.objetivo = ganancia;
	// Aunque no se pida rampa, unos milisegundos para que no chasquee.
	p.paso = std::abs(ganancia - p.ganancia) / (std::max(rampaMs, 10) * frecuencia / 1000.0f);
}

void Bus::quitar(const void *fuente)
{
	const std::lock_guard bloqueo(mutex_);
	pistas_.erase(fuente);
}

void Bus::entregar(const void *fuente, const float *izquierda, const float *derecha, size_t cuadros, int hz)
{
	const std::lock_guard bloqueo(mutex_);
	const auto it = pistas_.find(fuente);
	if (it == pistas_.end())
		return;
	Pista &p = it->second;
	// Callada del todo: no se guarda nada, así al volver no suena lo viejo.
	if (p.ganancia == 0 && p.objetivo == 0) {
		p.muestras.clear();
		p.cebada = false;
		return;
	}
	// El motor mezcla a 48 kHz o a 44,1; el dispositivo siempre recibe 48.
	const double paso = double(hz) / frecuencia;
	p.bloque = std::max(p.bloque, size_t(double(cuadros) / paso));
	for (double i = 0; i < double(cuadros); i += paso) {
		const size_t a = size_t(i), b = std::min(a + 1, cuadros - 1);
		const float t = float(i - double(a));
		p.muestras.push_back(izquierda[a] + (izquierda[b] - izquierda[a]) * t);
		p.muestras.push_back(derecha[a] + (derecha[b] - derecha[a]) * t);
	}
	// Si nadie lo saca (la salida no está abierta) no crece sin fin.
	const size_t tope = size_t(colchonMs + p.retrasoMs) * frecuencia / 1000 + p.bloque * 2 + frecuencia;
	if (p.muestras.size() / 2 > tope)
		p.muestras.erase(p.muestras.begin(), p.muestras.end() - ptrdiff_t(tope * 2));
}

void Bus::vaciar()
{
	const std::lock_guard bloqueo(mutex_);
	for (auto &[fuente, p] : pistas_) {
		p.muestras.clear();
		p.posicion = 0;
		p.cebada = false;
	}
}

void Bus::sacar(float *destino, size_t cuadros)
{
	std::fill(destino, destino + cuadros * 2, 0.0f);
	const std::lock_guard bloqueo(mutex_);
	for (auto &[fuente, p] : pistas_) {
		const size_t objetivo = std::max<size_t>(colchonMs * frecuencia / 1000, p.bloque * 3 / 2) +
								size_t(p.retrasoMs) * frecuencia / 1000;
		size_t hay = p.muestras.size() / 2;
		if (!p.cebada) {
			if (hay < objetivo)
				continue;
			p.cebada = true;
			// Lo que se juntó sin que nadie lo sacara (la salida abriéndose) no se oye tarde.
			if (hay > objetivo + frecuencia / 10) {
				p.muestras.erase(p.muestras.begin(), p.muestras.begin() + ptrdiff_t((hay - objetivo) * 2));
				hay = objetivo;
			}
			// Tras un hueco se vuelve subiendo, no de golpe.
			p.paso = std::max(p.paso, p.objetivo / (frecuencia / 100.0f));
			p.ganancia = 0;
		}
		// Si se acumuló demasiado (un tirón), se salta al colchón normal.
		if (hay > objetivo + frecuencia / 2) {
			p.muestras.erase(p.muestras.begin(), p.muestras.begin() + ptrdiff_t((hay - objetivo) * 2));
			hay = objetivo;
		}
		// Hasta un 0,5 %: inaudible, y de sobra para la diferencia entre relojes.
		const double error = (double(hay) - double(objetivo)) / double(objetivo);
		const double paso = 1.0 + std::clamp(error * 0.02, -0.005, 0.005);
		double posicion = p.posicion;
		size_t i = 0;
		for (; i < cuadros; ++i, posicion += paso) {
			const size_t a = size_t(posicion);
			if (a + 1 >= hay) {
				p.cebada = false;
				break;
			}
			const float t = float(posicion - double(a));
			if (p.ganancia < p.objetivo)
				p.ganancia = std::min(p.objetivo, p.ganancia + p.paso);
			else
				p.ganancia = std::max(p.objetivo, p.ganancia - p.paso);
			// Los últimos 5 ms que quedan se apagan: si no llega más, no chasquea.
			const float cola = std::min(1.0f, float(double(hay - 1) - posicion) / 240.0f);
			for (int c = 0; c < 2; ++c) {
				const float x = p.muestras[a * 2 + c], y = p.muestras[(a + 1) * 2 + c];
				destino[i * 2 + c] += (x + (y - x) * t) * p.ganancia * cola;
			}
		}
		const size_t usados = std::min(size_t(posicion), hay);
		p.posicion = posicion - double(usados);
		p.muestras.erase(p.muestras.begin(), p.muestras.begin() + ptrdiff_t(usados * 2));
	}
	float pico = 0;
	for (size_t i = 0; i < cuadros * 2; ++i) {
		destino[i] = std::clamp(destino[i], -1.0f, 1.0f);
		pico = std::max(pico, std::abs(destino[i]));
	}
	if (pico > pico_)
		pico_ = pico;
}

// ---------------------------------------------------------------- la salida en su hilo

namespace {

struct Estados {
	std::atomic<bool> parar = false;
	std::atomic<SalidaDeAudio::Estado> estado = SalidaDeAudio::Estado::Abriendo;
};

class EnHilo : public SalidaDeAudio {
public:
	EnHilo(std::unique_ptr<Aparato> aparato, const QString &id, Rellenar rellenar)
	{
		std::thread([c = c_, aparato = std::move(aparato), id, rellenar = std::move(rellenar)]() mutable {
			// Cerrada ya, no saca nada más del bus.
			const Rellenar mientras = [&](float *destino, size_t cuadros) {
				if (c->parar)
					std::fill(destino, destino + cuadros * 2, 0.0f);
				else
					rellenar(destino, cuadros);
			};
			if (!c->parar && aparato->abrir(id) && !c->parar) {
				c->estado = Estado::Viva;
				while (!c->parar && aparato->vuelta(mientras))
					;
			}
			c->estado = Estado::Fallo;
			aparato.reset();
		}).detach();
	}
	// No espera: el hilo cierra cuando pueda y solo toca lo suyo.
	~EnHilo() override { c_->parar = true; }
	Estado estado() const override { return c_->estado; }

private:
	std::shared_ptr<Estados> c_ = std::make_shared<Estados>();
};

} // namespace

std::unique_ptr<SalidaDeAudio> abrirEnHilo(std::unique_ptr<Aparato> aparato, const QString &id, Rellenar rellenar)
{
	return std::make_unique<EnHilo>(std::move(aparato), id, std::move(rellenar));
}

// ---------------------------------------------------------------- WASAPI

namespace {

template<class T> struct Com {
	T *p = nullptr;
	~Com()
	{
		if (p)
			p->Release();
	}
	T *operator->() const { return p; }
};

// COM, mientras viva en este hilo.
struct ComEnHilo {
	const bool puesto = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
	~ComEnHilo()
	{
		if (puesto)
			CoUninitialize();
	}
};

bool enumerador(Com<IMMDeviceEnumerator> &lista)
{
	return SUCCEEDED(
		CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&lista.p)));
}

QString idDe(IMMDevice *dispositivo)
{
	wchar_t *id = nullptr;
	if (FAILED(dispositivo->GetId(&id)))
		return {};
	const QString texto = QString::fromWCharArray(id);
	CoTaskMemFree(id);
	return texto;
}

class Wasapi : public Aparato {
public:
	~Wasapi() override
	{
		if (cliente_.p)
			cliente_->Stop();
		if (prioridad_)
			AvRevertMmThreadCharacteristics(prioridad_);
		escritor_.reset();
		cliente_.reset();
		com_.reset();
	}
	bool abrir(const QString &id) override
	{
		com_ = std::make_unique<ComEnHilo>();
		Com<IMMDeviceEnumerator> lista;
		Com<IMMDevice> dispositivo;
		if (!enumerador(lista))
			return false;
		DWORD estado = 0;
		if (FAILED(lista->GetDevice(reinterpret_cast<const wchar_t *>(id.utf16()), &dispositivo.p)) ||
			FAILED(dispositivo->GetState(&estado)) || estado != DEVICE_STATE_ACTIVE ||
			FAILED(dispositivo->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
										 reinterpret_cast<void **>(&cliente_.p))))
			return false;
		WAVEFORMATEX formato = {WAVE_FORMAT_IEEE_FLOAT, 2, Bus::frecuencia, Bus::frecuencia * 8, 8, 32, 0};
		// Windows convierte al formato del dispositivo. 40 ms de búfer.
		const DWORD opciones = AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
		if (FAILED(cliente_->Initialize(AUDCLNT_SHAREMODE_SHARED, opciones, 400000, 0, &formato, nullptr)) ||
			FAILED(cliente_->GetBufferSize(&total_)) || FAILED(cliente_->GetService(IID_PPV_ARGS(&escritor_.p))) ||
			FAILED(cliente_->Start()))
			return false;
		DWORD tarea = 0;
		prioridad_ = AvSetMmThreadCharacteristicsW(L"Pro Audio", &tarea);
		return true;
	}
	bool vuelta(const Rellenar &rellenar) override
	{
		UINT32 pendientes = 0;
		// Al desenchufarlo, estas llamadas fallan.
		if (FAILED(cliente_->GetCurrentPadding(&pendientes)))
			return false;
		if (const UINT32 caben = total_ - pendientes) {
			BYTE *datos = nullptr;
			if (FAILED(escritor_->GetBuffer(caben, &datos)))
				return false;
			rellenar(reinterpret_cast<float *>(datos), caben);
			escritor_->ReleaseBuffer(caben, 0);
		}
		Sleep(8);
		return true;
	}

private:
	struct Cliente : Com<IAudioClient> {
		void reset()
		{
			if (p)
				p->Release();
			p = nullptr;
		}
	};
	struct Escritor : Com<IAudioRenderClient> {
		void reset()
		{
			if (p)
				p->Release();
			p = nullptr;
		}
	};
	std::unique_ptr<ComEnHilo> com_;
	Cliente cliente_;
	Escritor escritor_;
	UINT32 total_ = 0;
	HANDLE prioridad_ = nullptr;
};

} // namespace

std::unique_ptr<Aparato> crearWasapi()
{
	return std::make_unique<Wasapi>();
}

QStringList entradasWasapi()
{
	const ComEnHilo com;
	QStringList ids;
	Com<IMMDeviceEnumerator> lista;
	Com<IMMDeviceCollection> todos;
	Com<IMMDevice> predeterminado;
	if (!enumerador(lista))
		return ids;
	UINT cuantos = 0;
	if (SUCCEEDED(lista->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &todos.p)) &&
		SUCCEEDED(todos->GetCount(&cuantos)))
		for (UINT i = 0; i < cuantos; ++i) {
			Com<IMMDevice> uno;
			if (SUCCEEDED(todos->Item(i, &uno.p)))
				ids.append(idDe(uno.p));
		}
	if (SUCCEEDED(lista->GetDefaultAudioEndpoint(eCapture, eConsole, &predeterminado.p)))
		ids.append(QStringLiteral("default"));
	return ids;
}

QString idRealDeSalida(const QString &id)
{
	if (id != QStringLiteral("default"))
		return id;
	const ComEnHilo com;
	Com<IMMDeviceEnumerator> lista;
	Com<IMMDevice> predeterminado;
	if (!enumerador(lista) || FAILED(lista->GetDefaultAudioEndpoint(eRender, eConsole, &predeterminado.p)))
		return {};
	return idDe(predeterminado.p);
}

// ---------------------------------------------------------------- las consultas

struct Consultas::Compartido {
	std::mutex mutex;
	std::condition_variable aviso;
	bool parar = false;
	bool terminado = false;
	QStringList interesan;
	std::optional<QStringList> entradas;
	std::map<QString, QString> reales;
};

Consultas::Consultas(Entradas entradas, IdReal idReal) : c_(std::make_shared<Compartido>())
{
	std::thread([c = c_, entradas = std::move(entradas), idReal = std::move(idReal)] {
		std::unique_lock bloqueo(c->mutex);
		while (!c->parar) {
			const QStringList salidas = c->interesan;
			bloqueo.unlock();
			const QStringList hay = entradas();
			std::map<QString, QString> reales;
			for (const QString &id : salidas)
				reales[id] = idReal(id);
			bloqueo.lock();
			c->entradas = hay;
			c->reales = std::move(reales);
			if (c->interesan == salidas)
				c->aviso.wait_for(bloqueo, std::chrono::milliseconds(500),
								  [&] { return c->parar || c->interesan != salidas; });
		}
		c->terminado = true;
		c->aviso.notify_all();
	}).detach();
}

Consultas::~Consultas()
{
	std::unique_lock bloqueo(c_->mutex);
	c_->parar = true;
	c_->aviso.notify_all();
	// Si está colgado preguntando, se deja: solo toca lo suyo.
	c_->aviso.wait_for(bloqueo, std::chrono::milliseconds(100), [this] { return c_->terminado; });
}

void Consultas::interesan(const QStringList &salidas)
{
	const std::lock_guard bloqueo(c_->mutex);
	if (c_->interesan == salidas)
		return;
	c_->interesan = salidas;
	c_->aviso.notify_all();
}

std::optional<QStringList> Consultas::entradas() const
{
	const std::lock_guard bloqueo(c_->mutex);
	return c_->entradas;
}

std::optional<QString> Consultas::idReal(const QString &salida) const
{
	const std::lock_guard bloqueo(c_->mutex);
	const auto it = c_->reales.find(salida);
	if (it == c_->reales.end())
		return std::nullopt;
	return it->second;
}
