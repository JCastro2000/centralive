#pragma once

#include <QString>

// El programa ante Windows, y el paso desde su nombre anterior.

// Identidad propia en la barra de tareas; la misma que pone el instalador en sus accesos.
void ponerIdentidad();

// Copia una sola vez los ajustes del nombre anterior a «carpeta», avisando si no se puede.
// Falso: la persona prefirió cerrar; no hay que arrancar.
bool traerAjustesAnteriores(const QString &carpeta);
