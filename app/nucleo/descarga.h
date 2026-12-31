#pragma once

#include <QString>
#include <QStringList>

#include <optional>

// Lo que se le pide a yt-dlp y lo que contesta. Sin red ni procesos.

inline constexpr int calidadPredeterminada = 1080;

struct PedidoDescarga {
	QString enlace;
	QString carpeta;
	QString nombre; // Del archivo, sin extensión; lo pone el programa.
	int calidad = calidadPredeterminada;
	QString proxy;  // Del filtro local que impide ir a direcciones de la casa.
	QString deno;   // Vacío: sin motor de JavaScript.
	QString ffmpeg; // Carpeta donde están ffmpeg y ffprobe.
};

// El enlace va al final, detrás de «--», como un argumento más: sin intérprete de órdenes.
QStringList argumentosDeDescarga(const PedidoDescarga &pedido);

struct Avance {
	qint64 bajado = 0;
	qint64 total = 0; // 0 si no se sabe.
	double porSegundo = 0;
	int porcentaje() const { return total > 0 ? int(qBound(qint64(0), bajado * 100 / total, qint64(100))) : -1; }
};

// Las líneas de la salida que el programa pide con sus propias marcas.
std::optional<Avance> leerAvance(const QString &linea);
std::optional<QString> leerTitulo(const QString &linea);
std::optional<QString> leerArchivo(const QString &linea);
// El error de yt-dlp dicho en palabras corrientes.
QString explicarError(const QString &salida);
// «2,3 MB/s», «450 KB/s».
QString textoDeVelocidad(double porSegundo);
