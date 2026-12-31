#pragma once

#include <QByteArray>
#include <QString>
#include <QUrl>

#include <optional>

// Las cuentas de las actualizaciones (docs/ACTUALIZACIONES.md), sin red.

// «1.2.3», de uno a cuatro números.
bool versionValida(const QString &version);
// Negativo si «a» es anterior a «b», 0 si son la misma, positivo si es posterior.
int compararVersiones(const QString &a, const QString &b);

// Solo HTTPS. HTTP se admite hacia este mismo equipo, para las pruebas.
bool direccionPermitida(const QUrl &url);

// Lo que publica el repositorio:
// {"version":"1.2.0","url":"Centralive-1.2.0-instalador.exe","sha256":"…","tamano":123,"notas":"…"}
struct Manifiesto {
	QString version;
	QUrl url;
	QByteArray sha256; // En hexadecimal y minúsculas.
	qint64 tamano = 0;
	QString notas;

	static constexpr qint64 tamanoMaximo = 1024LL * 1024 * 1024;
	// «base» es la dirección del propio manifiesto. Vacío y el motivo si no vale.
	static std::optional<Manifiesto> leer(const QByteArray &datos, const QUrl &base, QString *motivo);
};

// El nombre con el que se guarda cada instalador.
QString nombreDeInstalador(const QString &version);
// La versión de ese nombre, o vacío si no es de un instalador.
QString versionDeInstalador(const QString &nombre);
// Verdadero si el archivo tiene ese tamaño (si se da) y ese SHA-256.
bool archivoCoincide(const QString &ruta, const QByteArray &sha256, qint64 tamano = 0);
QByteArray sha256DeArchivo(const QString &ruta);
