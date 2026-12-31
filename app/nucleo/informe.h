#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

// El informe para soporte: quitar lo que no debe salir de este PC y meterlo en un ZIP.
namespace Informe {

struct Archivo {
	QString nombre;
	QByteArray datos;
};

struct Privado {
	QStringList secretos; // Claves, usuarios, direcciones, títulos, patentes…
	QString carpetaPersonal;
	QString usuario; // El de Windows.
};

// Además de lo que se le dice, quita las direcciones de red y las carpetas de cualquier
// usuario.
QString limpiar(QString texto, const Privado &privado);

// Toda ruta absoluta (también las de red) fuera de «carpetaPrograma» queda en «<ruta>»
// con su extensión.
QString sinRutas(const QString &texto, const QString &carpetaPrograma);

// Para los registros, que pueden nombrar cosas de otro proyecto o ya borradas y que no
// se pueden buscar una por una: quita, además de lo de limpiar(), los nombres que el
// motor de OBS escribe entre comillas y las rutas. Los tipos de fuente, los códigos de
// error y los nombres de los dispositivos de sonido quedan.
QString limpiarRegistro(const QString &registro, const Privado &privado, const QString &carpetaPrograma);

QByteArray zip(const QList<Archivo> &archivos);

} // namespace Informe
