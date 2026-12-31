#pragma once

#include <QString>

// Los ajustes que dejó el programa con su nombre anterior («Transmision») se copian una sola
// vez a la carpeta nueva. La anterior no se toca.
namespace Anteriores {

inline constexpr auto nombreAnterior = "Transmision";

// Si la carpeta nueva todavía no tiene ajustes y la anterior existe.
bool hacenFalta(const QString &nueva, const QString &anterior);

// Copia todo a una carpeta temporal y solo al final le pone el nombre nuevo: si se corta a
// mitad, la próxima vez empieza de cero. Las rutas guardadas que apuntaban a la carpeta
// anterior pasan a la nueva. Devuelve por qué no se pudo, o nada si salió bien.
QString traer(const QString &nueva, const QString &anterior);

} // namespace Anteriores
