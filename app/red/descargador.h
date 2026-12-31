#pragma once

#include "descarga.h"
#include "proxy.h"

#include <QList>
#include <QObject>
#include <QProcess>
#include <QUuid>

#include <functional>
#include <memory>

// Las descargas con yt-dlp, de una en una y por detrás. Se usa desde el hilo de la
// ventana y nada de lo que hace la detiene.

struct RutasDescarga {
	QString ytdlp;
	QString deno;
	QString ffmpeg; // Carpeta.
};

struct Descarga {
	enum class Estado { EnCola, Bajando, Uniendo, Lista, Fallo, Cancelada };
	QUuid id;
	QString enlace;
	QString titulo;
	Estado estado = Estado::EnCola;
	Avance avance;
	QString error;
	QString archivo; // Cuando está lista.
};

class Descargador : public QObject {
public:
	static constexpr qint64 discoMinimo = qint64(3) * 1000 * 1000 * 1000;

	// «carpeta» es donde quedan los videos.
	explicit Descargador(const QString &carpeta);
	~Descargador() override;

	std::function<RutasDescarga()> rutas;
	std::function<qint64(const QString &)> discoLibre;
	std::function<void()> alCambiar;
	std::function<void(const Descarga &)> alTerminar; // Solo las que quedan listas.
	// En las pruebas, sin filtro de salida.
	bool conProxy = true;
	int calidad = calidadPredeterminada;

	// Devuelve el motivo si no se admite; si no, queda en la cola.
	QString agregar(const QUuid &id, const QString &enlace);
	void cancelar(const QUuid &id);
	void reintentar(const QUuid &id);
	void quitar(const QUuid &id);
	const QList<Descarga> &lista() const { return lista_; }
	const Descarga *buscar(const QUuid &id) const;
	bool ocupado() const { return proceso_ != nullptr; }

private:
	void seguir();
	void empezar(Descarga &d);
	void leer();
	void terminar(int codigo, QProcess::ExitStatus estado);
	void matar();
	void limpiar();
	Descarga *editable(const QUuid &id);
	void cambio();

	const QString carpeta_;
	QList<Descarga> lista_;
	std::unique_ptr<ProxyFiltro> proxy_;
	QProcess *proceso_ = nullptr;
	// El grupo de Windows: al cerrarlo se van yt-dlp y lo que haya lanzado.
	void *grupo_ = nullptr;
	QUuid actual_;
	QString prefijo_;
	QByteArray sobrante_;
	QString errores_;
};
