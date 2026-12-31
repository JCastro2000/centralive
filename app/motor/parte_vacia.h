#pragma once

#include <QFile>
#include <QString>

// Un MKV con la cabecera y nada más: no tiene ningún grupo de cuadros («cluster»). OBS deja
// uno así cuando la detención cae justo en el corte entre dos partes: abre la siguiente y se
// detiene antes de escribir en ella.
// Solo se juzga un «.mkv»: de otro formato no se sabe qué es estar vacío.
inline bool parteVacia(const QString &ruta)
{
	QFile archivo(ruta);
	return ruta.endsWith(QLatin1StringView(".mkv"), Qt::CaseInsensitive) && archivo.size() < 64 * 1024 && archivo.open(QIODevice::ReadOnly) &&
		   !archivo.readAll().contains(QByteArray("\x1f\x43\xb6\x75", 4));
}
