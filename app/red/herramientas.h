#pragma once

#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QUrl>

#include <functional>

// yt-dlp y Deno: cuáles hay y cómo se instalan o actualizan desde sus publicaciones
// oficiales en GitHub, comprobando su SHA-256. Nunca durante una transmisión.

struct Publicado {
	QString version;
	QUrl url;
	QByteArray sha256; // En hexadecimal, en minúsculas.
	qint64 bytes = 0;
};

// De la respuesta de la API de publicaciones de GitHub, el archivo de ese nombre.
std::optional<Publicado> leerPublicacion(const QByteArray &json, const QString &nombre);
// La suma de «nombre» en un archivo «SHA2-256SUMS».
QByteArray sumaDe(const QByteArray &sumas, const QString &nombre);

class Herramientas : public QObject {
public:
	// «carpeta» es donde se instalan.
	explicit Herramientas(const QString &carpeta);

	QString ytdlp() const; // Vacío si no está.
	QString deno() const;
	QString versionInstalada(const QString &cual) const; // «yt-dlp» o «deno».

	// No se toca nada mientras esto sea verdadero.
	std::function<bool()> ocupado;
	// Para las pruebas: otra API (en 127.0.0.1).
	QUrl api = QUrl(QStringLiteral("https://api.github.com/repos/"));
	bool enMarcha() const { return enMarcha_; }

	// Mira si hay versiones nuevas; «listo» recibe un texto, vacío si está todo al día.
	void revisar(const std::function<void(const QString &nuevo, const QString &error)> &listo);
	// Instala o actualiza lo que haga falta. «avance» va contando y «listo» recibe el error
	// o vacío.
	void instalar(const std::function<void(const QString &)> &avance,
				  const std::function<void(const QString &error)> &listo);

private:
	struct Pieza {
		QString nombre;     // «yt-dlp» o «deno».
		QString repositorio;
		QString archivo;    // El de la publicación.
		QString ejecutable;
		std::optional<Publicado> nuevo;
	};
	static QList<Pieza> piezas();
	void pedir(const QUrl &url, qint64 maximo, const std::function<void(const QByteArray &, const QString &)> &listo);
	void consultar(int i, std::shared_ptr<QList<Pieza>> lista,
				   const std::function<void(const QString &)> &listo);
	void bajar(int i, std::shared_ptr<QList<Pieza>> lista, const std::function<void(const QString &)> &avance,
			   const std::function<void(const QString &)> &listo);
	QString colocar(const Pieza &pieza, const QByteArray &datos);
	bool admitida(const QUrl &url) const;

	const QString carpeta_;
	QNetworkAccessManager red_;
	bool enMarcha_ = false;
};
