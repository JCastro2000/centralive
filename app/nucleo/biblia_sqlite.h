#pragma once

#include "biblia.h"

#include <optional>

// Biblias guardadas en una base SQLite: MyBible (.SQLite3), MySword (.bbl.mybible) y
// e-Sword sin cifrar (.bblx, .bbli). El archivo no es de fiar: se abre solo para leer,
// sin vistas, funciones ni extensiones, y con límites de tamaño y de tiempo.

// Lo dicen sus primeros bytes, no el nombre.
bool esSqlite(const QString &ruta);
std::optional<Biblia> importarBibliaSqlite(const QString &ruta, QString *motivo);
// El texto de un versículo sin números de Strong, notas, títulos ni marcas (etiquetas o RTF).
QString limpiarVersiculo(const QString &texto);
