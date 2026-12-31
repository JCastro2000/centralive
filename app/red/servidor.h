#pragma once

#include "mandos.h"

#include <QHostAddress>
#include <QObject>
#include <QStringList>
#include <QThread>

#include <memory>

class Oyente;

// Los límites de lo que se acepta de un teléfono.
struct Limites {
	int cabeceraMs = 10'000;    // Para terminar de mandar la petición.
	int silencioMs = 20'000;    // Sin recibir nada a mitad de un envío.
	int envioMs = 30 * 60'000;  // Un envío entero.
	int conexiones = 48;
	int porEquipo = 16;
	int envios = 3; // Archivos a la vez.
	qint64 foto = 30'000'000;
	qint64 video = qint64(2) * 1000 * 1000 * 1000;
	qint64 discoLibre = qint64(2) * 1000 * 1000 * 1000; // Lo que se deja sin ocupar.
	// Una orden que la ventana no pudo atender en este tiempo ya no se hace.
	int ordenMs = 5000;
};

// El servidor web de los teléfonos, en su propio hilo. Nada de lo que hace detiene la
// ventana: lo que hay que preguntarle al programa se le encola y la respuesta vuelve
// cuando está. Sin HTTPS: solo para una red de confianza.
class ServidorTelefonos : public QObject {
public:
	// «carpeta» es donde se dejan los archivos que llegan.
	ServidorTelefonos(MandosRemotos &mandos, const QString &carpeta, const Limites &limites = {});
	~ServidorTelefonos() override;

	// Vacío si quedó encendido; si no, el motivo en palabras corrientes.
	QString encender(const QHostAddress &direccion, quint16 puerto, const QString &claveAyudante,
					 const QString &claveOperador);
	void apagar();
	bool encendido() const { return oyente_ != nullptr; }
	quint16 puerto() const { return puerto_; }
	QString direccion() const; // «http://192.168.1.5:8737/»; vacía apagado.

	void ponerClaves(const QString &ayudante, const QString &operador);
	QList<Conectado> conectados() const;
	void expulsar(quint64 id);
	void bloquear(const QString &ip);
	void desbloquear(const QString &ip);
	QStringList bloqueados() const { return bloqueados_; }
	// Cuántas veces se ha conectado algún equipo desde que se encendió.
	int visitas() const;

private:
	MandosRemotos &mandos_;
	const QString carpeta_;
	const Limites limites_;
	QThread hilo_;
	Oyente *oyente_ = nullptr;
	// Donde llegan los encargos al hilo de la ventana; al apagar se descartan.
	std::unique_ptr<QObject> ventana_;
	QHostAddress donde_;
	quint16 puerto_ = 0;
	// Sobreviven a apagar y encender.
	QStringList bloqueados_;
};
