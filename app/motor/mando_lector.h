#pragma once

#include "mando.h"
#include "mando_ensenar.h"

#include <QJsonObject>
#include <QList>
#include <QString>

#include <memory>

// Los controles de juego conectados, leídos en un hilo propio: la ventana solo mira la
// última foto. El archivo de cabecera de la lógica es nucleo/mando.h.

struct MandoConectado {
	quint64 id = 0;  // Cambia con cada conexión.
	QString clave;   // Su identificador: se conserva al reconectar.
	QString guid;    // El de SDL, para las asignaciones.
	QString nombre;
	Mando::Tipo tipo = Mando::Tipo::Otro;
	bool reconocido = false; // Tiene asignación: los botones se sabe cuáles son.
	bool virtual_ = false;
	int bateria = -1; // En %; -1: no la dice.
	bool cargando = false;
	bool conDatos = false; // Algo ha cambiado desde que se conectó.
	Mando::Estado estado;
	quint32 pulsados = 0; // Toques desde la foto anterior.
	Mando::Crudo crudo;
};

struct FotoMandos {
	qint64 cuando = 0; // «relojMandos» de la última vuelta del hilo.
	bool listo = false; // La lectura arrancó.
	QString error;      // Por qué no hay lectura o no se pudo abrir un control.
	QList<MandoConectado> mandos;
};

qint64 relojMandos();

class FuenteMandos {
public:
	virtual ~FuenteMandos() = default;
	// La última. Los toques se entregan una sola vez.
	virtual FotoMandos foto() = 0;
	// Las asignaciones enseñadas: por identificador (guid) la cadena de SDL.
	virtual void ensenados(const QJsonObject &asignaciones) = 0;
};

// Los de verdad, con SDL 3.
class FuenteSdl : public FuenteMandos {
public:
	struct Opciones {
		// Para las pruebas: ningún control de este PC, solo los virtuales de SDL.
		bool soloVirtuales = false;
		QString dll; // Vacía: SDL3.dll junto al programa.
	};
	FuenteSdl() : FuenteSdl(Opciones()) {}
	explicit FuenteSdl(const Opciones &opciones);
	~FuenteSdl() override;
	FotoMandos foto() override;
	void ensenados(const QJsonObject &asignaciones) override;
	// Solo para las pruebas: el hilo se queda parado ese tiempo.
	void colgar(int ms);

private:
	struct Compartido;
	static void correr(const std::shared_ptr<Compartido> &c);
	static void leer(Compartido &c);
	std::shared_ptr<Compartido> c_;
};
