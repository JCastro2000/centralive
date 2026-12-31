#pragma once

#include "visca.h"

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>

// El control de juego (Xbox, PlayStation u otro) que mueve la cámara PTZ: ajustes,
// cómo se convierte la palanca en velocidades, qué control manda y desde cuándo se le
// hace caso. Sin SDL ni pantalla: los tiempos son milisegundos de un reloj que avanza.
namespace Mando {

// En el orden de los botones de mando de SDL (SDL_GamepadButton).
enum Boton {
	Sur,
	Este,
	Oeste,
	Norte,
	Atras,
	Guia,
	Inicio,
	PalancaIzquierda,
	PalancaDerecha,
	HombroIzquierdo,
	HombroDerecho,
	CrucetaArriba,
	CrucetaAbajo,
	CrucetaIzquierda,
	CrucetaDerecha,
	Extra1,
	Paleta1,
	Paleta2,
	Paleta3,
	Paleta4,
	Tactil,
	botones
};

enum class Tipo { Otro, Xbox, PlayStation, Nintendo };

QString nombreDeBoton(int boton, Tipo tipo);

// Las acciones propias del control; el resto son las de los atajos de teclado.
inline const QString accionLento = QStringLiteral("mando:lento");
inline const QString accionArriba = QStringLiteral("mando:arriba");
inline const QString accionAbajo = QStringLiteral("mando:abajo");
inline const QString accionIzquierda = QStringLiteral("mando:izquierda");
inline const QString accionDerecha = QStringLiteral("mando:derecha");
// Las que van manteniendo el botón: no se «ejecutan».
bool deMantener(const QString &accion);

// La posición del control. Palancas de -1 a 1 (Y positiva hacia abajo) y gatillos de 0 a 1.
struct Estado {
	double lx = 0, ly = 0, rx = 0, ry = 0;
	double zi = 0, zd = 0;
	quint32 pulsados = 0; // Un bit por Boton.
	bool pulsado(int boton) const { return pulsados >> boton & 1u; }
	bool operator==(const Estado &) const = default;
};

struct Ajustes {
	bool segundoPlano = true;
	QString elegido;      // La clave de un control; vacía: automático.
	int zonaMuerta = 15;  // En %, radial.
	double curva = 2.0;   // Exponente: 1 lineal; más, más fino cerca del centro.
	bool invertirVertical = false;
	bool invertirHorizontal = false;
	bool palancaDerecha = false;
	bool cambiarGatillos = false;
	int velocidad = 24;     // Máxima del giro, de 1 a 24.
	int velocidadLenta = 3; // Con la cruceta o el botón de ir lento.
	int velocidadZoom = 7;  // Máxima del zoom, de 0 a 7.
	// Qué hace cada botón; sin entrada, nada.
	QMap<int, QString> acciones = deFabrica();
	// Los controles que se enseñaron: por su identificador, la asignación de SDL.
	QJsonObject ensenados;

	static QMap<int, QString> deFabrica();
	QString accion(int boton) const { return acciones.value(boton); }
	// El botón deja de hacer lo que hacía y la acción deja de estar en otros.
	void asignar(int boton, const QString &accion);
	void quitar(const QString &accion);
	QList<int> botonesDe(const QString &accion) const;

	QJsonObject aJson() const;
	static Ajustes deJson(const QJsonObject &objeto);
	bool operator==(const Ajustes &) const = default;
};

// La palanca, los gatillos y la cruceta, convertidos en velocidades de la cámara. Guarda
// lo anterior para no temblar entre dos velocidades ni en el borde de la zona muerta.
class Conversor {
public:
	Visca::Movimiento convertir(const Estado &estado, const Ajustes &ajustes);
	void reiniciar() { *this = {}; }

private:
	bool girando_ = false;
	int pan_ = 0, tilt_ = 0, zoom_ = 0;
	int velPan_ = 0, velTilt_ = 0, velZoom_ = 0;
};

// Nada que mueva: la palanca y los gatillos en el centro y ningún botón de mantener.
bool sinMover(const Estado &estado, const Ajustes &ajustes);
// Además, ningún botón pulsado.
bool enReposo(const Estado &estado, const Ajustes &ajustes);

// Lo que se sabe de cada control conectado.
struct Lectura {
	quint64 id = 0; // Cambia con cada conexión.
	QString clave;  // Se conserva al reconectar.
	Estado estado;
	quint32 pulsadosDesde = 0; // Toques desde la lectura anterior, aunque ya soltados.
};

// De varios controles, cuál manda, sin sumar nunca dos: el elegido o, en automático, el
// último que se tocó estando el que mandaba en reposo. Así, el mismo control repetido
// (real y virtual) no se pelea consigo mismo. A un control recién conectado no se le
// hace caso hasta que pasa por el centro.
class Reparto {
public:
	static constexpr int asientoMs = 400; // Los primeros datos pueden ser falsos.
	static constexpr int centroMs = 80;
	static constexpr int relevoMs = 200; // Lo que lleva en reposo el que se releva.

	struct Turno {
		quint64 activo = 0; // 0: ninguno.
		Estado estado;      // En reposo si no hay activo.
		quint32 nuevos = 0; // Botones recién pulsados del activo.
		bool cambio = false; // Cambió quién manda, o dejó de estar.
	};
	Turno mirar(const QList<Lectura> &controles, const Ajustes &ajustes, qint64 ahora);
	// Si ese control ya pasó por el centro.
	bool listo(quint64 id) const { return vistos_.value(id).listo; }

private:
	struct Visto {
		qint64 llego = 0;
		qint64 reposoDesde = -1;
		bool listo = false;
		bool tocado = false;
		quint32 antes = 0;
	};
	QHash<quint64, Visto> vistos_;
	quint64 activo_ = 0;
};

} // namespace Mando
