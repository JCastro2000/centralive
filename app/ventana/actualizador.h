#pragma once

#include "actualizacion.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QSaveFile>
#include <QTimer>

#include <functional>
#include <memory>

class QNetworkReply;

// Busca, descarga y comprueba versiones nuevas; se instalan al cerrar el programa. Nunca
// trabaja mientras «ocupado» diga que se transmite o se graba.
class Actualizador : public QObject {
public:
	enum class Estado { SinDireccion, Reposo, Buscando, AlDia, Disponible, Descargando, Lista, Error };

	// Los instaladores se guardan en «carpeta»/actualizaciones: los descargados, y el de
	// la versión puesta, para poder volver.
	Actualizador(const QString &carpeta, const QString &version);
	~Actualizador() override;

	std::function<bool()> ocupado;
	std::function<void()> alCambiar;
	// Arranca el instalador y devuelve si pudo. Las pruebas lo sustituyen.
	std::function<bool(const QString &programa, const QStringList &argumentos)> lanzar;
	// Con la que tiene que venir firmado version.json. Vacía: no se descarga ni se instala.
	QByteArray clavePublica;
	// Cuánto espera sin recibir nada antes de dar la descarga por cortada.
	int esperaMs = 20000;

	// Vacía o no permitida: no se conecta a nada.
	void ponerDireccion(const QString &direccion);
	Estado estado() const { return estado_; }
	// Lo que hay que decirle a la persona.
	QString texto() const;
	QString version() const { return version_; }
	const Manifiesto &disponible() const { return manifiesto_; }
	void buscar();
	void descargar();
	// Corta lo que se esté descargando si se empezó a transmitir o grabar.
	void revisar();

	// La versión anterior guardada en este PC, o vacía.
	QString anterior() const;
	// La deja lista para instalar al cerrar. Devuelve el motivo del fallo, o vacío.
	QString volverAAnterior();
	// La versión que se instalará al cerrar, o vacía.
	QString pendiente() const { return pendiente_.isEmpty() ? QString() : versionDeInstalador(pendiente_.section(u'/', -1)); }
	void cancelarPendiente();
	// Al cerrar el programa. Vuelve a comprobar el archivo antes de ejecutarlo.
	bool instalarPendiente();
	QString carpetaInstaladores() const { return carpeta_; }

private:
	void cambiar(Estado estado, const QString &detalle = {});
	bool libre();
	QNetworkReply *pedir(const QUrl &url);
	void recibido(QNetworkReply *respuesta);
	void firmado(QNetworkReply *respuesta, const QByteArray &manifiesto);
	bool consultaFallida(QNetworkReply *respuesta);
	QByteArray huellaAnotada(const QString &instalador) const;
	void terminarDescarga(QNetworkReply *respuesta);
	void abortar(const QString &motivo);
	QString ruta(const QString &version) const;
	void limpiar();

	QString carpeta_;
	QString version_;
	QUrl direccion_;
	Estado estado_ = Estado::SinDireccion;
	QString detalle_;
	Manifiesto manifiesto_;
	QString pendiente_;
	QByteArray huellaPendiente_;
	QNetworkAccessManager red_;
	QPointer<QNetworkReply> respuesta_;
	std::unique_ptr<QSaveFile> archivo_;
	qint64 recibidos_ = 0;
	QString motivoAborto_;
};
