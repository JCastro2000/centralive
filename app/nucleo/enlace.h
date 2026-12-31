#pragma once

#include "seguimiento.h"

#include <QString>

#include <memory>

// La memoria compartida entre el programa y el ayudante que analiza la imagen. El programa
// deja cuadros reducidos (BGRA) y el ayudante siempre coge el último: tres huecos que se
// intercambian sin esperas ni copias de más. El ayudante deja lo que ve y un latido.
namespace Enlace {

inline constexpr int anchoMaximo = 640;
inline constexpr int altoMaximo = 360;
inline constexpr int personasMaximas = 16;

enum class Estado : quint32 { Arrancando, Listo, SinModelo, Fallo };

struct Cuadro {
	const uchar *datos = nullptr; // Con «ancho» * 4 bytes por fila.
	int ancho = 0;
	int alto = 0;
	qint64 marca = 0;
};

struct Resultado {
	quint32 numero = 0; // Sube con cada análisis.
	qint64 marca = 0;   // La del cuadro analizado.
	float msAnalisis = 0;
	QList<Seguimiento::Persona> personas;
};

struct Compartido;

// Un extremo. El programa crea y el ayudante abre por el mismo nombre.
class Canal {
public:
	static std::unique_ptr<Canal> crear(const QString &nombre);
	static std::unique_ptr<Canal> abrir(const QString &nombre);
	~Canal();
	Canal(const Canal &) = delete;
	Canal &operator=(const Canal &) = delete;

	// Programa. Copia el cuadro (filas de «paso» bytes) y avisa. Falso si no cabe.
	bool poner(const uchar *bgra, int ancho, int alto, int paso, qint64 marca);
	// El último análisis, si es posterior a «visto».
	bool leer(Resultado &resultado, quint32 visto) const;
	quint32 latido() const;
	Estado estado() const;
	bool usaTarjeta() const;

	// Ayudante. Espera un cuadro nuevo (o «ms», o a que termine el proceso «padre»).
	// Falso si el padre ha terminado.
	bool esperar(int ms, void *padre) const;
	// El último cuadro, si hay uno nuevo. Vale hasta la siguiente llamada.
	bool tomar(Cuadro &cuadro);
	void publicar(const Resultado &resultado);
	void latir();
	void ponerEstado(Estado estado, bool tarjeta = false);

private:
	Canal() = default;
	static std::unique_ptr<Canal> mapear(const QString &nombre, bool crearlo);

	void *mapa_ = nullptr;
	void *evento_ = nullptr;
	Compartido *c_ = nullptr;
	unsigned hueco_ = 0; // El que es de este extremo.
};

} // namespace Enlace
