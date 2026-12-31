#pragma once

#include <QImage>
#include <QString>

// Una foto de otro no se guarda tal como llega: se decodifica con límites y se vuelve a
// escribir. Así no pasa nada que no sea una imagen.

inline constexpr int ladoMaximoRecibido = 16000;
inline constexpr qint64 puntosMaximosRecibidos = 60'000'000;
inline constexpr qint64 bytesMaximosDeFoto = 30'000'000;

// Guarda la imagen de «origen» como «destino» + «.jpg» o «.png», reducida a 3840×2160 si
// es mayor. Devuelve la ruta, o vacío y el motivo.
QString limpiarImagen(const QString &origen, const QString &destino, QString *motivo);
// Lo mismo desde una imagen ya leída (la pegada en el PC).
QString guardarImagen(const QImage &imagen, const QString &destino);

// «.mp4», «.mov», «.webm» o «.mkv» según los primeros bytes; vacío si no es un video.
QString extensionDeVideo(const QByteArray &principio);
