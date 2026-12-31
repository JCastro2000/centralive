#include "detector.h"

#define NOMINMAX
#include <onnxruntime_cxx_api.h>
#include <dml_provider_factory.h>
#include <windows.h>

#include <QString>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

constexpr float confianzaMinima = 0.45f;
constexpr float solapeMaximo = 0.45f;

// Cambia el tamaño sin deformar, arriba a la izquierda y con relleno gris: como se
// entrenó YOLOX. Tres planos (azul, verde, rojo) con valores de 0 a 255.
float preparar(const uchar *bgra, int ancho, int alto, int paso, int lado, std::vector<float> &entrada)
{
	const float escala = std::min(float(lado) / ancho, float(lado) / alto);
	const int w = std::min(lado, int(std::lround(ancho * escala))), h = std::min(lado, int(std::lround(alto * escala)));
	entrada.assign(size_t(3) * lado * lado, 114.0f);
	for (int y = 0; y < h; ++y) {
		const float fy = std::clamp((y + 0.5f) / escala - 0.5f, 0.0f, float(alto - 1));
		const int y0 = int(fy), y1 = std::min(y0 + 1, alto - 1);
		const float dy = fy - y0;
		const uchar *a = bgra + qsizetype(y0) * paso, *b = bgra + qsizetype(y1) * paso;
		for (int x = 0; x < w; ++x) {
			const float fx = std::clamp((x + 0.5f) / escala - 0.5f, 0.0f, float(ancho - 1));
			const int x0 = int(fx), x1 = std::min(x0 + 1, ancho - 1);
			const float dx = fx - x0;
			for (int c = 0; c < 3; ++c) {
				const float arriba = a[x0 * 4 + c] + (a[x1 * 4 + c] - a[x0 * 4 + c]) * dx;
				const float abajo = b[x0 * 4 + c] + (b[x1 * 4 + c] - b[x0 * 4 + c]) * dx;
				entrada[size_t(c) * lado * lado + size_t(y) * lado + x] = arriba + (abajo - arriba) * dy;
			}
		}
	}
	return escala;
}

// ORT carga DirectML.dll la primera vez que la usa (carga diferida) y le pide su función
// número 2. Si falta o es antigua, eso no llega como excepción de C++ y el ayudante moriría.
bool directmlSirve()
{
	const HMODULE biblioteca = LoadLibraryW(L"DirectML.dll");
	return biblioteca && GetProcAddress(biblioteca, MAKEINTRESOURCEA(2));
}

struct Caja {
	float x0, y0, x1, y1, confianza;
};

float solape(const Caja &a, const Caja &b)
{
	const float w = std::min(a.x1, b.x1) - std::max(a.x0, b.x0), h = std::min(a.y1, b.y1) - std::max(a.y0, b.y0);
	if (w <= 0 || h <= 0)
		return 0;
	const float comun = w * h;
	return comun / ((a.x1 - a.x0) * (a.y1 - a.y0) + (b.x1 - b.x0) * (b.y1 - b.y0) - comun);
}

} // namespace

struct Detector::Dentro {
	Ort::Env entorno{ORT_LOGGING_LEVEL_ERROR, "seguimiento"};
	std::unique_ptr<Ort::Session> sesion;
	std::wstring modelo;
	int hilos = 2;
	int lado = 416;
	bool tarjeta = false;
	std::string nombreEntrada, nombreSalida;
	std::vector<float> entrada;

	bool abrir(bool conTarjeta)
	{
		try {
			Ort::SessionOptions opciones;
			opciones.SetIntraOpNumThreads(hilos);
			opciones.SetInterOpNumThreads(1);
			opciones.SetExecutionMode(ORT_SEQUENTIAL);
			// Los hilos en espera activa gastarían procesador sin analizar nada.
			opciones.AddConfigEntry("session.intra_op.allow_spinning", "0");
			opciones.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
			if (conTarjeta) {
				opciones.DisableMemPattern();
				Ort::ThrowOnError(OrtSessionOptionsAppendExecutionProvider_DML(opciones, 0));
			}
			sesion = std::make_unique<Ort::Session>(entorno, modelo.c_str(), opciones);
			Ort::AllocatorWithDefaultOptions memoria;
			nombreEntrada = sesion->GetInputNameAllocated(0, memoria).get();
			nombreSalida = sesion->GetOutputNameAllocated(0, memoria).get();
			const auto forma = sesion->GetInputTypeInfo(0).GetTensorTypeAndShapeInfo().GetShape();
			if (forma.size() != 4 || forma[2] <= 0 || forma[2] != forma[3])
				return false;
			lado = int(forma[2]);
			tarjeta = conTarjeta;
			return true;
		} catch (const Ort::Exception &) {
			sesion.reset();
			return false;
		}
	}

	// Un fallo de Windows o del controlador no es una excepción de C++. Aquí no puede
	// haber objetos con destructor: lo pide «__try».
	bool abrirConTarjeta()
	{
		constexpr DWORD excepcionDeCpp = 0xE06D7363;
		__try {
			return abrir(true);
		} __except (GetExceptionCode() == excepcionDeCpp ? EXCEPTION_CONTINUE_SEARCH : EXCEPTION_EXECUTE_HANDLER) {
			return false;
		}
	}

	std::vector<Ort::Value> ejecutar()
	{
		const int64_t forma[] = {1, 3, lado, lado};
		const auto memoria = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
		Ort::Value tensor = Ort::Value::CreateTensor<float>(memoria, entrada.data(), entrada.size(), forma, 4);
		const char *entradas[] = {nombreEntrada.c_str()}, *salidas[] = {nombreSalida.c_str()};
		return sesion->Run(Ort::RunOptions{nullptr}, entradas, &tensor, 1, salidas, 1);
	}
};

Detector::Detector(std::unique_ptr<Dentro> dentro) : d_(std::move(dentro)) {}
Detector::~Detector() = default;

std::unique_ptr<Detector> Detector::cargar(const QString &modelo, bool tarjeta, int hilos)
{
	auto d = std::make_unique<Dentro>();
	d->modelo = modelo.toStdWString();
	d->hilos = hilos;
	if (!(tarjeta && directmlSirve() && d->abrirConTarjeta()) && !d->abrir(false))
		return nullptr;
	return std::unique_ptr<Detector>(new Detector(std::move(d)));
}

bool Detector::usaTarjeta() const
{
	return d_->tarjeta;
}

QList<Seguimiento::Persona> Detector::buscar(const uchar *bgra, int ancho, int alto, int paso)
{
	const float escala = preparar(bgra, ancho, alto, paso, d_->lado, d_->entrada);
	std::vector<Ort::Value> salida;
	try {
		salida = d_->ejecutar();
	} catch (const Ort::Exception &) {
		// La tarjeta puede fallar en marcha (controlador reiniciado): se sigue sin ella.
		if (!d_->tarjeta || !d_->abrir(false))
			throw;
		salida = d_->ejecutar();
	}

	const float *datos = salida[0].GetTensorData<float>();
	const auto forma = salida[0].GetTensorTypeAndShapeInfo().GetShape();
	const int filas = int(forma[1]), columnas = int(forma[2]);
	std::vector<Caja> cajas;
	int fila = 0;
	// El modelo publicado entrega las casillas sin descifrar: tres rejillas.
	for (const int salto : {8, 16, 32}) {
		const int celdas = d_->lado / salto;
		for (int gy = 0; gy < celdas; ++gy)
			for (int gx = 0; gx < celdas && fila < filas; ++gx, ++fila) {
				const float *f = datos + size_t(fila) * columnas;
				const float confianza = f[4] * f[5]; // La clase 0 es «persona».
				if (confianza < confianzaMinima)
					continue;
				const float cx = (f[0] + gx) * salto, cy = (f[1] + gy) * salto;
				const float w = std::exp(f[2]) * salto, h = std::exp(f[3]) * salto;
				cajas.push_back({(cx - w / 2) / escala / ancho, (cy - h / 2) / escala / alto,
								 (cx + w / 2) / escala / ancho, (cy + h / 2) / escala / alto, confianza});
			}
	}
	std::ranges::sort(cajas, std::greater<>(), &Caja::confianza);
	std::vector<Caja> elegidas;
	for (const Caja &c : cajas)
		if (std::ranges::none_of(elegidas, [&c](const Caja &e) { return solape(c, e) > solapeMaximo; }))
			elegidas.push_back(c);

	QList<Seguimiento::Persona> personas;
	for (const Caja &c : elegidas) {
		const QRectF caja = QRectF(QPointF(c.x0, c.y0), QPointF(c.x1, c.y1)).intersected(QRectF(0, 0, 1, 1));
		// Lo diminuto (un cartel, alguien al fondo) no se sigue.
		if (caja.height() >= 0.12)
			personas.append({0, caja, c.confianza, {}});
	}
	return personas;
}
