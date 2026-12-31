#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

// Los atajos de teclado. En el perfil solo se guarda lo que se aparta de lo de fábrica:
// por acción, su lista de teclas. Las teclas van como las escribe Qt («Ctrl+Z», «F1»).
struct Atajo {
	QString teclas;
	bool global = false; // También con el programa en segundo plano.
	bool operator==(const Atajo &) const = default;
};

// Qué dijo Windows al pedirle un atajo global.
enum class RegistroGlobal { Puesto, Ocupado, Rechazado };

namespace Atajos {

inline constexpr int porAccion = 2;
// Cuántas entradas de la bóveda tienen su acción.
inline constexpr int entradas = 12;

// Con el programa en segundo plano la tecla deja de llegar a los demás: solo se admite
// con Ctrl, Alt o Windows, o con F1 a F24. Una tecla suelta dejaría sin ella a todo el PC.
bool valeEnSegundoPlano(const QString &teclas);
QList<Atajo> deFabrica(const QString &accion);
QList<Atajo> de(const QJsonObject &cambios, const QString &accion);
void poner(QJsonObject &cambios, const QString &accion, const QList<Atajo> &atajos);
// Qué acción de «acciones», aparte de «menos», usa ya esas teclas. Vacío si ninguna.
QString usadoPor(const QJsonObject &cambios, const QStringList &acciones, const QString &teclas, const QString &menos);

} // namespace Atajos
