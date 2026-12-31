#pragma once

#include "enlace.h"
#include "seguimiento.h"

#include <QElapsedTimer>
#include <QMutex>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>

class QProcess;

namespace Seguimiento {

// El ayudante que analiza la imagen, en otro proceso. Si se cierra o se cuelga, se
// reinicia esperando cada vez más. Muere con el programa.
class Ayudante {
public:
	struct Tiempos {
		int arranqueMs = 30000; // Cargar el modelo puede tardar.
		int colgadoMs = 3000;   // Sin latido.
		int esperaMs = 500;     // Antes del primer reinicio; se dobla hasta «topeMs».
		int topeMs = 30000;
		int sanoMs = 30000; // Tras esto funcionando, la espera vuelve al principio.
		int caidasMs = 60000; // Dos caídas con la tarjeta en este rato: al procesador.
	};
	enum class Estado { NoInstalado, Parado, Arrancando, Listo, Reiniciando };

	// «argumentos» se pasan además del nombre del canal y del número del programa.
	Ayudante(const QString &programa, const QStringList &argumentos, const Tiempos &tiempos);
	Ayudante(const QString &programa, const QStringList &argumentos);
	~Ayudante();

	void arrancar(qint64 ahora);
	void parar();
	// Vigila: hay que llamarla a menudo.
	void atender(qint64 ahora);
	Estado estado() const { return estado_; }
	// Sube con cada arranque: los números de las personas vuelven a empezar.
	int generacion() const { return generacion_; }
	bool usaTarjeta() const;
	// Con la tarjeta se caía: desde entonces, y mientras siga abierto el programa, se
	// arranca con «--sin-tarjeta».
	bool procesadorPorFallo() const { return sinTarjeta_; }
	bool ponerCuadro(const uchar *bgra, int ancho, int alto, int paso, qint64 marca);
	bool leer(Enlace::Resultado &resultado);
	qint64 proceso() const;
	void ponerArgumentos(const QStringList &argumentos) { argumentos_ = argumentos; }
	// Otro programa (las pruebas ponen uno sin detector).
	void ponerPrograma(const QString &programa);
	const QString &programa() const { return programa_; }

private:
	void lanzar(qint64 ahora);
	void matar();
	void caido(qint64 ahora);
	// El ayudante, ya en marcha el proceso, se cerró, falló o dejó de contestar.
	void murio(qint64 ahora);

	QString programa_;
	QStringList argumentos_;
	Tiempos tiempos_;
	Estado estado_ = Estado::Parado;
	std::unique_ptr<QProcess> proceso_;
	std::unique_ptr<Enlace::Canal> canal_;
	void *trabajo_ = nullptr;
	quint32 latido_ = 0;
	quint32 visto_ = 0;
	qint64 latidoEn_ = 0;
	qint64 lanzadoEn_ = 0;
	qint64 reintentarEn_ = 0;
	int espera_ = 0;
	int generacion_ = 0;
	bool conTarjeta_ = true; // Cómo se lanzó el que hay.
	bool sinTarjeta_ = false;
	qint64 caidaEn_ = -1;
};

// Lo que pasa, para decírselo a quien opera.
enum class Situacion {
	NoInstalado,
	Pausado,
	Preparando,     // El ayudante está arrancando.
	SinAnalisis,    // Se cayó o no contesta; se está reiniciando.
	SinVideo,       // No llega imagen, o está congelada.
	SinCamara,      // La cámara no responde.
	ElegirPersona,  // Siguiendo, pero sin nadie elegido.
	Siguiendo,
	Buscando,       // No se la ve.
	Perdida,
};
QString textoDe(Situacion situacion);

// Lo que se dibuja encima de la imagen.
struct Vista {
	QList<Persona> personas;
	int elegida = 0;
	double mediaZona = 0.1;
	bool siguiendo = false;
};

// Une todo: recibe los cuadros y el estado de la cámara y da las órdenes por «alOrdenar».
// La orden se repite en cada vuelta mientras haya movimiento (la cámara se para si no se
// renueva) y la parada se manda una vez. Pausado no manda nada: la cámara es de quien la
// mueve a mano.
class Seguidor {
public:
	static constexpr int cuadroCadaMs = 80;
	static constexpr int analisisViejoMs = 700;
	static constexpr int videoViejoMs = 1000; // Imagen congelada.
	static constexpr int sinCuadrosMs = 600;

	Seguidor(const QString &programa, const QStringList &argumentos, const Ayudante::Tiempos &tiempos);
	Seguidor(const QString &programa, const QStringList &argumentos = {});
	// Para la cámara.
	~Seguidor();

	std::function<void(const Mando &)> alOrdenar;
	std::function<Camara()> camara;

	const Ajustes &ajustes() const { return ajustes_; }
	void ponerAjustes(const Ajustes &ajustes);
	// «Siguiendo» o «Pausado». Pausar para la cámara en el acto; hay que hacerlo antes de
	// moverla a mano, ir a una posición o «Detener cámara».
	void seguir(bool si);
	void pausar() { seguir(false); }
	bool siguiendo() const { return siguiendo_; }
	// Analizar aunque esté pausado: mientras se ve la página de la cámara, para poder
	// elegir a una persona. Sin esto y sin seguir, el ayudante no corre.
	void mirar(bool si);
	// Clic sobre la imagen: se pasa a seguir a quien haya ahí. Falso si no hay nadie.
	bool elegir(const QPointF &punto);

	// Verdadero si toca dar otro cuadro (no más de unos 12 por segundo).
	bool quiereCuadro(qint64 ahora) const;
	void cuadro(const uchar *bgra, int ancho, int alto, int paso, qint64 ahora);
	// Cada 50 ms.
	void atender(qint64 ahora);

	Situacion situacion() const { return situacion_; }
	// Se puede llamar desde el hilo de gráficos.
	Vista vista() const;
	Ayudante &ayudante() { return ayudante_; }
	double msAnalisis() const { return msAnalisis_; }
	// Cuántos análisis han llegado.
	quint64 analisis() const { return analisis_; }

private:
	void ordenar(const Mando &orden);
	void publicar();
	void encender();

	Ayudante ayudante_;
	Ajustes ajustes_;
	Objetivo objetivo_;
	Conductor conductor_;
	bool siguiendo_ = false;
	bool mirando_ = false;
	Situacion situacion_ = Situacion::Pausado;
	QList<Persona> personas_;
	std::optional<Persona> ultima_;
	qint64 ahora_ = 0;
	qint64 analizado_ = -1;
	qint64 cuadroEn_ = -1;
	qint64 cambioEn_ = -1;
	quint64 huella_ = 0;
	double msAnalisis_ = 0;
	quint64 analisis_ = 0;
	int generacion_ = 0;
	bool mandando_ = false;
	mutable QMutex mutex_;
	Vista vista_;
};

} // namespace Seguimiento
