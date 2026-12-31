#pragma once

#include <QHostAddress>
#include <QList>
#include <QString>

// Las direcciones de la red: cuál dar al teléfono y a cuáles no se puede ir.

struct Red {
	QString nombre; // «Wi-Fi», «Ethernet»…
	QHostAddress ip;
	bool inalambrica = false;
	bool cable = false;
};

// De mejor a peor para un teléfono del mismo lugar: primero el Wi-Fi y el cable con
// direcciones de casa; las redes de máquinas virtuales y VPN, al final.
QList<Red> ordenarRedes(QList<Red> redes);
// Las del equipo, ordenadas. Sin la interna ni las que no tienen IPv4.
QList<Red> redesDelEquipo();

// Verdadero si es una dirección de internet: ni de este equipo, ni de la red local, ni
// reservada.
bool direccionPublica(const QHostAddress &ip);
// Vacío si el enlace se puede descargar: http o https, sin usuario ni clave, y que no
// apunte de entrada a la red local. Si no, el motivo.
QString motivoDeEnlace(const QString &enlace);
