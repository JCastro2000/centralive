#pragma once

#include "proyecto.h"

#include <QTime>

// Las cuentas de los tipos de entrada que lleva el programa: fotos, listas,
// cuenta regresiva, reloj y títulos.

// El elemento activo que sigue a «desde» avanzando «paso» (1 o -1). Con «desde»
// -1 y paso 1, el primero. Sin «vuelta» no pasa de los extremos. -1 si no hay.
int siguienteElemento(const QList<Elemento> &elementos, int desde, int paso, bool vuelta);

// «5:00», «1:02:03». Los segundos se redondean hacia arriba: 0 solo al acabar.
QString textoCuenta(qint64 ms);
// «11:00» o «11:00:30».
QTime horaDe(const QString &texto);
// Lo que falta hasta esa hora de hoy; 0 si ya pasó.
qint64 restanteHasta(const QTime &ahora, const QTime &hora);

// Ajustes de una cuenta regresiva: «modo» («duracion» u «hora»), «segundos»,
// «hora» (HH:mm) y «textoFinal».
inline constexpr int cuentaPredeterminadaS = 300;
qint64 duracionDeCuenta(const QJsonObject &ajustes);
QString textoDeCuenta(const QJsonObject &ajustes, qint64 restanteMs);

// Una dirección de red partida: lo que se puede guardar y mostrar, y lo secreto.
struct Direccion {
	QString limpia;
	QString usuario;
	QString clave; // La contraseña de «usuario:clave@», o la frase de SRT escrita aparte.
	// Los parámetros secretos (token, password, passphrase…): nombre y valor tal como
	// venían. En «limpia» queda «***» en su lugar.
	QList<QPair<QString, QString>> secretos;
};
// «anteriores» son los secretos que ya se tenían, para los «***» que no se tocaron.
Direccion separarDireccion(const QString &direccion, const QList<QPair<QString, QString>> &anteriores = {});
QString conCredenciales(const Direccion &direccion);
// Los secretos, para guardarlos juntos en un texto que luego se cifra.
QString textoDeSecretos(const QList<QPair<QString, QString>> &secretos);
QList<QPair<QString, QString>> secretosDeTexto(const QString &texto);

struct Persona {
	QString nombre;
	QString cargo;
	bool operator==(const Persona &) const = default;
};

// Las personas guardadas en un título y cuál se muestra.
QList<Persona> personas(const QJsonObject &ajustes);
int personaActual(const QJsonObject &ajustes);
QJsonObject conPersonas(QJsonObject ajustes, const QList<Persona> &lista, int actual);
