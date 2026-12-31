#pragma once

#include "descargador.h"
#include "direcciones.h"
#include "herramientas.h"
#include "mandos.h"
#include "servidor.h"

#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QSettings>

#include <functional>
#include <memory>

class QDialog;
class Ventana;

// Lo que haya copiado quien opera.
struct Portapapeles {
	QImage imagen;
	QString texto;
	QStringList archivos;
};

// La cámara PTZ y el seguimiento los pone quien los tenga. Lo que no esté puesto, no
// aparece en los teléfonos.
struct CamaraRemota {
	std::function<bool()> hay; // Configurada.
	std::function<QList<std::pair<int, QString>>()> posiciones; // Memoria y nombre.
	std::function<QString(int)> ir; // Por memoria. Vacío si fue bien; si no, el motivo.
	std::function<int()> ultima;    // La memoria a la que se fue; -1 si ninguna.
	std::function<QString()> estado;
	std::function<void()> detener;
	// El botón «General / PTZ». Vacío si fue bien; si no, el motivo.
	std::function<QString()> alternar;
	std::function<bool()> generalPuesta;
	std::function<bool()> seguimientoPausado;
	// Pausar (true) o reanudar. Vacío si fue bien; si no, el motivo.
	std::function<QString(bool)> pausarSeguimiento;
};

// Los teléfonos, lo recibido y las descargas: lo que une el servidor con la ventana.
class Telefonos : public QObject, public MandosRemotos {
public:
	static constexpr quint16 puertoPredeterminado = 8737;
	// Sin nadie en este tiempo, los ajustes dicen qué revisar. Las pruebas lo acortan.
	int ayudaMs = 120'000;

	Telefonos(Ventana &ventana, const QString &carpeta, QSettings &ajustes);
	~Telefonos() override;

	CamaraRemota camara;

	// Lo que pide la página (MandosRemotos).
	QJsonObject estado(Acceso nivel) override;
	QJsonObject consultar(const QString &consulta, const QString &texto) override;
	QByteArray miniatura(const QUuid &entrada) override;
	Resultado ordenar(const QString &orden, const QJsonObject &datos, const QString &quien) override;
	Resultado recibir(const Recibido &recibido) override;
	void conectadosCambiaron() override;

	// El servidor. Vacío si quedó encendido; si no, el motivo.
	QString encender();
	void apagar();
	ServidorTelefonos &servidor() { return *servidor_; }
	quint16 puerto() const;
	void ponerPuerto(int puerto);
	QList<Red> redes() const;
	// La elegida o, si ya no está, la mejor. Nula sin red.
	QHostAddress red() const;
	void ponerRed(const QString &ip);
	QString clave(Acceso nivel) const;
	// Vacío si se guardaron.
	QString ponerClaves(const QString &ayudante, const QString &operador);

	// Recibidos.
	const Recibidos &recibidos() const { return recibidos_; }
	// Ctrl+V: una foto o un enlace copiados van a «Recibidos».
	void pegar();
	void aceptar(const QUuid &id);
	void descartar(const QUuid &id);
	// Una foto recibida como programa: abre la revisión de siempre; nada se agrega solo.
	void leerComoOrden(const QUuid &id);
	Descargador &descargador() { return descargador_; }
	Herramientas &herramientas() { return herramientas_; }
	void ponerCalidad(int alto);

	void mostrarAjustes();
	void mostrarRecibidos();
	// Instala o actualiza yt-dlp y Deno, contando cómo va.
	void instalarHerramientas();
	QString avisoHerramientas() const { return avisoHerramientas_; }

private:
	void revisarHerramientas();
	void cambiaronRecibidos();
	void terminoDescarga(const Descarga &descarga);
	QString claveEn(Acceso nivel) const;
	// Las órdenes del culto. Vacío si se hizo; si no, el motivo; «que», lo hecho.
	QString ordenDelCulto(const QString &orden, const QJsonObject &datos, QString *que);

	Ventana &ventana_;
	const QString carpeta_;
	QSettings &ajustes_;
	Recibidos recibidos_;
	Descargador descargador_;
	Herramientas herramientas_;
	QString avisoHerramientas_;
	std::unique_ptr<ServidorTelefonos> servidor_;
	QElapsedTimer encendidoHace_;
	std::unique_ptr<QDialog> dialogoAjustes_;
	std::unique_ptr<QDialog> dialogoRecibidos_;
	std::function<void()> pintarAjustes_;
	std::function<void()> pintarRecibidos_;
};
