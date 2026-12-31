#pragma once

#include <QRect>
#include <QSize>

// Rectángulo centrado donde cabe todo el contenido sin deformarse.
// Vacío si algún tamaño no es positivo.
QRect encajar(const QSize &tamano, const QSize &lienzo = {1920, 1080});
