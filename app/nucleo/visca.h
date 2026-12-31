#pragma once

#include <QByteArray>
#include <QList>
#include <QPoint>

#include <optional>

// VISCA, el protocolo de control de cámaras PTZ que comparten muchas marcas: formar y leer
// mensajes, y decidir cuándo se manda cada orden de movimiento. Sin red.
namespace Visca {

inline constexpr int memorias = 16; // De 0 a 15.
inline constexpr int velocidadPanMaxima = 24;
inline constexpr int velocidadTiltMaxima = 20;

// Lo que se le pide a la cámara. «pan»: -1 izquierda, 1 derecha. «tilt»: 1 arriba, -1
// abajo. «zoom»: 1 acercar, -1 alejar.
struct Movimiento {
	int pan = 0;
	int tilt = 0;
	int zoom = 0;
	int velPan = 12;
	int velTilt = 10;
	int velZoom = -1; // De 0 a 7; -1, la velocidad de siempre.
	bool quieto() const { return !pan && !tilt && !zoom; }
	bool operator==(const Movimiento &) const = default;
};

QByteArray mover(int pan, int tilt, int velPan, int velTilt);
QByteArray detener();
// «sentido» 0: parar. «velocidad» de 0 a 7; -1, la orden sin velocidad.
QByteArray zoom(int sentido, int velocidad = -1);
QByteArray leerZoom();
QByteArray fijarZoom(int posicion); // De 0 a 0xFFFF.
QByteArray guardarMemoria(int memoria);
QByteArray recordarMemoria(int memoria);
QByteArray leerPosicion();

enum class Tipo { Confirmacion, Fin, Datos, Error };

struct Respuesta {
	Tipo tipo = Tipo::Error;
	int socket = 0;
	int error = 0; // Solo en los errores.
	QByteArray datos; // Solo en las respuestas a una consulta.
};

// Nada si no es una respuesta de cámara bien formada.
std::optional<Respuesta> leer(const QByteArray &mensaje);
// De las respuestas a «leerZoom» y «leerPosicion».
std::optional<int> zoomDe(const Respuesta &respuesta);
std::optional<QPoint> posicionDe(const Respuesta &respuesta);

// VISCA sobre IP: cabecera de 8 bytes (tipo, largo y secuencia).
inline constexpr quint16 tipoOrden = 0x0100;
inline constexpr quint16 tipoConsulta = 0x0110;
inline constexpr quint16 tipoRespuesta = 0x0111;
inline constexpr quint16 tipoControl = 0x0200;

struct Paquete {
	quint16 tipo = 0;
	quint32 secuencia = 0;
	QByteArray datos;
};

QByteArray conCabecera(quint16 tipo, quint32 secuencia, const QByteArray &datos);
std::optional<Paquete> sinCabecera(const QByteArray &datagrama);
// Separa los mensajes completos (acaban en FF) de lo llegado por TCP; el resto queda.
QList<QByteArray> cortar(QByteArray &bufer);

// Qué orden de movimiento toca mandar y cuándo. Los tiempos son milisegundos de un reloj
// que solo avanza. Giro y zoom van por separado.
class Ordenes {
public:
	static constexpr int separacionMs = 50;
	static constexpr int repeticionMs = 300;
	// Sin renovar la orden en este tiempo, se para: la ventana puede haberse colgado.
	static constexpr int topeMs = 500;
	static constexpr int paradas = 3;
	static constexpr int separacionParadaMs = 70;

	// Empieza o cambia un movimiento. Uno quieto para lo que se estuviera moviendo.
	void mover(const Movimiento &movimiento, qint64 ahora);
	// El operador sigue pidiendo lo mismo. Falso si ya no hay movimiento que renovar.
	bool renovar(qint64 ahora);
	// Parada de todo, se esté moviendo o no.
	void detener();
	// El mensaje que toca mandar ahora, si toca alguno.
	std::optional<QByteArray> siguiente(qint64 ahora);
	// Anota que se ha mandado otra cosa: también cuenta para la separación mínima.
	void enviado(qint64 ahora) { ultimo_ = ahora; }
	bool puede(qint64 ahora) const { return ahora - ultimo_ >= separacionMs; }
	bool moviendo() const { return canales_[0].activo || canales_[1].activo; }
	bool parando() const { return canales_[0].paradas > 0 || canales_[1].paradas > 0; }

private:
	struct Canal {
		bool activo = false;
		bool cambiado = false;
		bool urgente = false; // La primera parada no espera.
		int paradas = 0;
		QByteArray orden;
		qint64 enviado = -100000;
	};
	void parar(Canal &canal);

	Canal canales_[2]; // Giro y zoom.
	qint64 renovado_ = 0;
	qint64 ultimo_ = -100000;
};

} // namespace Visca
