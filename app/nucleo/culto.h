#pragma once

#include <QDate>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QUuid>

// El orden del culto, los roles y las automatizaciones. Se guardan con el proyecto.

// A dónde va un punto del orden o un paso. «Habitual» es el de la entrada o, en la letra,
// las casillas del panel; «Pantalla» es la salida con el rol de pantalla principal.
enum class DestinoCulto { Habitual, YouTube, Sala, Ambas, Pantalla };

enum class TipoPunto { Texto, Himno, Lectura, Entrada, Automatizacion };

struct Punto {
	QUuid id;
	TipoPunto tipo = TipoPunto::Texto;
	// El texto de un punto sin contenido, o la cita tal como se escribió. En los demás,
	// el nombre que tenía lo elegido, para poder decir qué falta.
	QString texto;
	int himno = 0;
	QUuid entrada;
	// En «Automatizacion», la que se ejecuta. En «Himno», si la lleva, se ejecuta al
	// llegar y es ella la que muestra la letra.
	QUuid automatizacion;
	DestinoCulto destino = DestinoCulto::Habitual;
	QString nota;
	bool operator==(const Punto &) const = default;
};

struct OrdenCulto {
	QUuid id;
	QDate fecha;
	QString nombre;
	QList<Punto> puntos;
	bool operator==(const OrdenCulto &) const = default;
};

enum class Rol { Ninguno, General, Ptz };

// Se asignan una sola vez y las automatizaciones usan el rol. Qué entrada es la cámara
// PTZ y cuál la general lo guarda el proyecto (camaraPtz y camaraGeneral).
struct Roles {
	QUuid pantalla; // Una salida. Nulo: la sala.
	bool operator==(const Roles &) const = default;
};

// Iniciar o detener la transmisión no es un paso: no se ofrece a propósito.
enum class TipoPaso {
	Lanzar,
	Himno,
	Versiculo,
	QuitarLetra,
	Patente,
	Video,
	Volumen,
	Silencio,
	Negro,
	Logo,
	Grabar,
	Ptz,
	Esperar,
	EsperarCamara,
	Seguimiento,
	Automatizacion,
	Alternar, // El botón «General / PTZ».
	// Al final: los guardados se leen por su nombre.
	RetornoPrevio,
	RetornoIgual,
	RetornoNegro,
};

struct Paso {
	TipoPaso tipo = TipoPaso::Esperar;
	// Con rol, manda sobre «entrada».
	Rol rol = Rol::Ninguno;
	QUuid entrada; // En video, volumen y silencio, nula: lo que está al aire o todo.
	DestinoCulto destino = DestinoCulto::Habitual;
	bool corte = false;
	// Poner o quitar; reproducir o pausar; silenciar o activar; reanudar o pausar.
	bool activar = true;
	int numero = 0;  // Himno; 0: el del orden o el elegido.
	QString texto;   // Cita o posición de la cámara.
	int volumen = 100;
	int ms = 1000;
	QUuid automatizacion;
	bool operator==(const Paso &) const = default;
};

struct Automatizacion {
	QUuid id;
	QString nombre;
	// Su atajo es el de la acción «automatizacion:N»; 0: sin casilla.
	int casilla = 0;
	QList<Paso> pasos;
	bool operator==(const Automatizacion &) const = default;
};

struct Culto {
	static constexpr int casillas = 9;

	QList<OrdenCulto> ordenes;
	QList<Automatizacion> automatizaciones;
	Roles roles;
	// El orden que se está usando.
	QUuid actual;

	bool operator==(const Culto &) const = default;
	const OrdenCulto *orden(const QUuid &id) const;
	OrdenCulto *orden(const QUuid &id);
	const Automatizacion *automatizacion(const QUuid &id) const;
	// La primera casilla libre; 0 si no quedan.
	int casillaLibre() const;
	// El nuevo queda como actual. «origen» nulo: vacío; si no, con sus puntos.
	QUuid agregarOrden(const QDate &fecha, const QString &nombre, const QUuid &origen = {});

	QJsonObject aJson() const;
	// Lo que no valga se descarta.
	static Culto deJson(const QJsonObject &o);
};

// La plantilla «Himno»: cámara general, PTZ a los músicos, esperar, PTZ y letra.
Automatizacion plantillaHimno();
