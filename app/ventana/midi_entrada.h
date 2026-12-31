#pragma once

#include <QObject>
#include <QStringList>

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

// Los aparatos MIDI de entrada. Solo se toca desde el hilo de «EntradaMidi».
class AparatosMidi {
public:
	// Lo que llega, desde el hilo que sea.
	using Recibir = std::function<void(quint32)>;
	virtual ~AparatosMidi() = default;
	// Los que hay conectados ahora.
	virtual QStringList lista() = 0;
	virtual bool abrir(const QString &nombre, Recibir recibir) = 0;
	virtual void cerrar(const QString &nombre) = 0;
};

// Los de verdad (winmm).
std::unique_ptr<AparatosMidi> aparatosWinmm();

// Abre en un hilo propio todo lo que haya, sigue lo que se conecta y desconecta, y
// entrega cada mensaje en el hilo de quien la creó.
class EntradaMidi : public QObject {
public:
	EntradaMidi(std::unique_ptr<AparatosMidi> aparatos, int cadaMs = 1000);
	~EntradaMidi() override;

	std::function<void(quint32)> alMensaje;
	std::function<void()> alCambiarAparatos;
	// Los abiertos.
	QStringList conectados() const;

private:
	void correr(int cadaMs);
	void publicar(const QStringList &abiertos);

	std::unique_ptr<AparatosMidi> aparatos_;
	mutable std::mutex mutex_;
	std::condition_variable despertar_;
	bool parar_ = false;
	QStringList conectados_;
	std::thread hilo_;
};
