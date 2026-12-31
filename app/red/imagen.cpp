#include "imagen.h"

#include <QFile>
#include <QImageReader>

using namespace Qt::StringLiterals;

QString guardarImagen(const QImage &original, const QString &destino)
{
	if (original.isNull())
		return {};
	QImage imagen = original;
	if (imagen.width() > 3840 || imagen.height() > 2160)
		imagen = imagen.scaled(3840, 2160, Qt::KeepAspectRatio, Qt::SmoothTransformation);
	const bool conFondo = !imagen.hasAlphaChannel();
	const QString ruta = destino + (conFondo ? u".jpg"_s : u".png"_s);
	return imagen.save(ruta, conFondo ? "jpg" : "png", conFondo ? 92 : -1) ? ruta : QString();
}

QString limpiarImagen(const QString &origen, const QString &destino, QString *motivo)
{
	QFile archivo(origen);
	const QByteArray principio = archivo.open(QIODevice::ReadOnly) ? archivo.read(12) : QByteArray();
	archivo.close();
	if (principio.mid(4, 4) == "ftyp") {
		for (const char *marca : {"heic", "heix", "hevc", "mif1", "msf1"})
			if (principio.mid(8, 4) == marca) {
				*motivo = u"Es una foto HEIC de iPhone y el PC no la puede leer. En el iPhone: Ajustes, Cámara, "
						  u"Formatos, «Más compatible», y repite la foto; o envía una captura de pantalla de ella."_s;
				return {};
			}
	}
	QImageReader lector(origen);
	// Lo que es lo dice el contenido, no el nombre.
	lector.setDecideFormatFromContent(true);
	lector.setAutoTransform(true); // Las fotos de teléfono vienen giradas en sus datos.
	const QByteArray formato = lector.format();
	if (formato != "jpeg" && formato != "png" && formato != "webp" && formato != "gif" && formato != "bmp") {
		*motivo = u"Ese archivo no es una foto que se pueda usar (JPG, PNG, WebP, GIF o BMP)."_s;
		return {};
	}
	const QSize medida = lector.size();
	if (!medida.isValid() || medida.width() > ladoMaximoRecibido || medida.height() > ladoMaximoRecibido ||
		qint64(medida.width()) * medida.height() > puntosMaximosRecibidos) {
		*motivo = u"La foto es demasiado grande."_s;
		return {};
	}
	const QImage imagen = lector.read();
	if (imagen.isNull()) {
		*motivo = u"La foto está dañada y no se puede abrir."_s;
		return {};
	}
	const QString ruta = guardarImagen(imagen, destino);
	if (ruta.isEmpty())
		*motivo = u"No se pudo guardar la foto en el PC."_s;
	return ruta;
}

QString extensionDeVideo(const QByteArray &principio)
{
	if (principio.size() >= 12 && principio.mid(4, 4) == "ftyp") {
		const QByteArray marca = principio.mid(8, 4);
		// Las fotos HEIC y AVIF usan el mismo envoltorio.
		for (const char *foto : {"heic", "heix", "mif1", "msf1", "avif", "avis"})
			if (marca == foto)
				return {};
		return marca == "qt  " ? u".mov"_s : u".mp4"_s;
	}
	if (principio.startsWith("\x1A\x45\xDF\xA3"))
		return principio.contains("webm") ? u".webm"_s : u".mkv"_s;
	return {};
}
