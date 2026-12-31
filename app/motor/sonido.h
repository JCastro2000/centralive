#pragma once

#include <QString>
#include <QStringList>

#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>

// La subida y bajada del sonido de un archivo, en un filtro propio de su fuente. Las
// transiciones de libobs no bastan: al acabar dejan pasar un bloque a todo volumen, y un
// archivo que arranca trae un trozo, un hueco y lo demás.
void registrarFundido();
struct obs_source;
// Pone el filtro a la fuente, que se lo queda.
obs_source *ponerFundido(obs_source *fuente);
bool esFundido(obs_source *filtro);
// Lleva el sonido a entero o a nada en «ms»; con «desdeCero» empieza callado.
void fundir(obs_source *filtro, bool encender, int ms, bool desdeCero = false);

// Las salidas propias hacia la mesa y los audífonos. libobs solo tiene un dispositivo de
// monitorización y aquí hacen falta dos.

// Llena «destino» con «cuadros» cuadros estéreo (intercalados) a 48 kHz.
using Rellenar = std::function<void(float *destino, size_t cuadros)>;

// Una salida hacia un dispositivo. Nada de ella hace esperar a quien la usa: se abre, se
// escribe y se cierra en un hilo propio.
class SalidaDeAudio {
public:
	enum class Estado { Abriendo, Viva, Fallo };
	virtual ~SalidaDeAudio() = default;
	virtual Estado estado() const = 0;
};

// El aparato en sí. Abrirlo, escribirle o cerrarlo puede tardar, o colgarse si el
// controlador falla: solo se toca desde su hilo.
class Aparato {
public:
	virtual ~Aparato() = default; // Cerrar.
	virtual bool abrir(const QString &id) = 0;
	// Una vuelta: pide audio si cabe y espera un poco. Falso si se perdió.
	virtual bool vuelta(const Rellenar &rellenar) = 0;
};

using CrearAparato = std::function<std::unique_ptr<Aparato>()>;

std::unique_ptr<SalidaDeAudio> abrirEnHilo(std::unique_ptr<Aparato> aparato, const QString &id, Rellenar rellenar);

// El de verdad: WASAPI compartido. Nunca abre otro dispositivo en lugar del pedido.
std::unique_ptr<Aparato> crearWasapi();

// Los dispositivos de entrada conectados («default» si hay predeterminado).
QStringList entradasWasapi();
// El dispositivo de salida que hay detrás de «id»: el predeterminado de ahora si es
// «default». Vacío si no hay ninguno.
QString idRealDeSalida(const QString &id);

// Pregunta en otro hilo qué hay en el equipo, porque preguntar puede tardar.
class Consultas {
public:
	using Entradas = std::function<QStringList()>;
	using IdReal = std::function<QString(const QString &)>;
	Consultas(Entradas entradas, IdReal idReal);
	~Consultas();
	// Las salidas que hay que resolver.
	void interesan(const QStringList &salidas);
	// Sin valor mientras no se sepa.
	std::optional<QStringList> entradas() const;
	std::optional<QString> idReal(const QString &salida) const;

private:
	struct Compartido;
	std::shared_ptr<Compartido> c_;
};

// Lo que va a un dispositivo: la suma de varias fuentes, cada una con su ganancia, su
// retraso y su colchón. El reloj de la fuente y el del dispositivo no son el mismo, así
// que cada colchón se lee algo más rápido o más lento según cuánto tenga.
class Bus {
public:
	static constexpr int frecuencia = 48000;
	// Lo mínimo que se guarda por delante para que no se corte; con fuentes que entregan a
	// trozos grandes, más.
	static constexpr int colchonMs = 60;

	// Ganancia a la que hay que llegar en «rampaMs»; con 0, silencio. «retrasoMs» se
	// suma al colchón. Se llama desde el hilo de la interfaz.
	void poner(const void *fuente, float ganancia, int rampaMs, int retrasoMs);
	void quitar(const void *fuente);
	// Al abrir una salida: lo que hubiera guardado ya es viejo.
	void vaciar();
	// Desde el hilo de audio de la fuente; dos canales planos a la frecuencia del motor.
	void entregar(const void *fuente, const float *izquierda, const float *derecha, size_t cuadros, int hz);
	// Desde el hilo del dispositivo.
	void sacar(float *destino, size_t cuadros);
	// Lo que suena ahora en este bus (pico desde la última vez que se preguntó).
	float pico() { return pico_.exchange(0); }

private:
	struct Pista {
		std::deque<float> muestras; // Intercaladas.
		double posicion = 0;        // Fracción dentro del primer cuadro.
		float ganancia = 0, objetivo = 0, paso = 0;
		int retrasoMs = 0;
		bool cebada = false;
		size_t bloque = 0; // El mayor trozo que ha entregado.
	};
	std::mutex mutex_;
	std::map<const void *, Pista> pistas_;
	std::atomic<float> pico_ = 0;
};
