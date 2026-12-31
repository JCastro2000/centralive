#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QUuid>

#include <optional>

// Lo que ha llegado (de un teléfono o pegado en el PC) y espera a que el operador lo
// acepte o lo descarte. Nunca sale al aire desde aquí.

struct Recibido {
	enum class Tipo { Foto, Video, Enlace };
	QUuid id;
	Tipo tipo = Tipo::Foto;
	QString archivo; // Dentro de la carpeta de recibidos; vacío en un enlace.
	QString enlace;
	QString titulo; // Para mostrar. Nunca se usa como ruta.
	QString quien;
	QDateTime cuando;
};

class Recibidos {
public:
	static constexpr int maximo = 100;
	static constexpr qint64 bytesMaximos = qint64(8) * 1000 * 1000 * 1000;

	// En «carpeta»/recibidos van los archivos y la lista.
	explicit Recibidos(const QString &carpeta);
	QString carpeta() const { return carpeta_; }
	const QList<Recibido> &lista() const { return lista_; }
	std::optional<Recibido> buscar(const QUuid &id) const;
	// Falso si no caben más.
	bool hayHueco() const;
	// Devuelve el id; nulo si no cabe o el archivo no está en la carpeta.
	QUuid agregar(Recibido recibido);
	// Sale de la lista y el archivo se queda: ya es de la bóveda.
	void aceptar(const QUuid &id);
	// Sale de la lista y se borra su archivo.
	void descartar(const QUuid &id);
	// El nombre que puso quien lo envió, limpio y corto, solo para mostrar.
	static QString tituloLimpio(const QString &texto);

private:
	bool esPropio(const QString &archivo) const;
	void cargar();
	void guardar() const;

	QString carpeta_;
	QList<Recibido> lista_;
};
