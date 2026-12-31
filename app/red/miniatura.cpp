#include "miniatura.h"

#include <QBuffer>
#include <QColorSpace>
#include <QFile>
#include <QImageReader>
#include <QLocale>
#include <QPainter>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincodec.h>

using namespace Qt::StringLiterals;

namespace {

// Que el archivo no esté cortado: Qt abre a medias un JPG al que le falta el final.
bool entero(const QByteArray &d, const QByteArray &formato)
{
	const auto u8 = [&d](qsizetype i) { return quint8(d.at(i)); };
	if (formato == "jpeg") {
		qsizetype i = 2;
		// Los segmentos hasta los datos; la miniatura de la cámara queda dentro de uno.
		while (i + 4 <= d.size() && u8(i) == 0xFF) {
			const int marca = u8(i + 1);
			if (marca == 0xFF) {
				++i;
				continue;
			}
			const qsizetype largo = (u8(i + 2) << 8) | u8(i + 3);
			if (marca == 0xDA)
				return d.indexOf(QByteArray("\xFF\xD9", 2), i + 2 + largo) >= 0;
			i += 2 + largo;
		}
		return false;
	}
	if (formato == "png")
		return d.indexOf("IEND") >= 0;
	if (formato == "webp" || formato == "bmp") {
		const qsizetype en = formato == "webp" ? 4 : 2;
		if (d.size() < en + 4)
			return false;
		const quint64 dice = u8(en) | (u8(en + 1) << 8) | (u8(en + 2) << 16) | (quint64(u8(en + 3)) << 24);
		return dice + (formato == "webp" ? 8 : 0) <= quint64(d.size());
	}
	return true;
}

template<class T> struct Com {
	T *p = nullptr;
	~Com()
	{
		if (p)
			p->Release();
	}
};

// HEIC y lo demás que solo sepa leer Windows.
QImage leerConWindows(const QString &ruta)
{
	const HRESULT iniciado = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	QImage imagen;
	{
		Com<IWICImagingFactory> fabrica;
		Com<IWICBitmapDecoder> lector;
		Com<IWICBitmapFrameDecode> cuadro;
		Com<IWICFormatConverter> paso;
		UINT w = 0, h = 0;
		if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
									   IID_PPV_ARGS(&fabrica.p))) &&
			SUCCEEDED(fabrica.p->CreateDecoderFromFilename(reinterpret_cast<const wchar_t *>(ruta.utf16()), nullptr,
														   GENERIC_READ, WICDecodeMetadataCacheOnDemand, &lector.p)) &&
			SUCCEEDED(lector.p->GetFrame(0, &cuadro.p)) && SUCCEEDED(cuadro.p->GetSize(&w, &h)) && w && h &&
			qint64(w) * h <= LimitesMiniatura::puntosMaximos && SUCCEEDED(fabrica.p->CreateFormatConverter(&paso.p)) &&
			SUCCEEDED(paso.p->Initialize(cuadro.p, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0,
										 WICBitmapPaletteTypeCustom))) {
			QImage leida(int(w), int(h), QImage::Format_ARGB32);
			if (!leida.isNull() && SUCCEEDED(paso.p->CopyPixels(nullptr, UINT(leida.bytesPerLine()),
																UINT(leida.sizeInBytes()), leida.bits())))
				imagen = leida;
		}
	}
	if (SUCCEEDED(iniciado))
		CoUninitialize();
	return imagen;
}

bool es169(const QSize &t)
{
	return t.height() > 0 && std::abs(double(t.width()) / t.height() - 16.0 / 9.0) < 0.018;
}

bool tieneTransparencia(const QImage &imagen)
{
	if (!imagen.hasAlphaChannel())
		return false;
	const QImage a = imagen.convertToFormat(QImage::Format_ARGB32);
	for (int y = 0; y < a.height(); ++y) {
		const QRgb *fila = reinterpret_cast<const QRgb *>(a.constScanLine(y));
		for (int x = 0; x < a.width(); ++x)
			if (qAlpha(fila[x]) < 250)
				return true;
	}
	return false;
}

QByteArray comoJpg(const QImage &imagen, int calidad)
{
	QByteArray datos;
	QBuffer buffer(&datos);
	buffer.open(QIODevice::WriteOnly);
	return imagen.save(&buffer, "JPG", calidad) ? datos : QByteArray();
}

} // namespace

QString comoMB(qint64 bytes)
{
	const QLocale es(QLocale::Spanish, QLocale::Chile);
	return bytes >= 1'000'000 ? es.toString(bytes / 1e6, 'f', 1) + u" MB"_s
							  : es.toString(std::max<qint64>(1, bytes / 1000)) + u" KB"_s;
}

MiniaturaLeida leerMiniatura(const QString &ruta)
{
	MiniaturaLeida m;
	QFile archivo(ruta);
	if (!archivo.open(QIODevice::ReadOnly)) {
		m.motivo = u"No se pudo abrir el archivo."_s;
		return m;
	}
	m.peso = archivo.size();
	if (m.peso > LimitesMiniatura::archivoMaximo) {
		m.motivo = u"El archivo pesa %1: es demasiado para una miniatura."_s.arg(comoMB(m.peso));
		return m;
	}
	m.bytes = archivo.readAll();
	QBuffer buffer(&m.bytes);
	buffer.open(QIODevice::ReadOnly);
	QImageReader lector(&buffer);
	lector.setDecideFormatFromContent(true);
	lector.setAutoTransform(true);
	const QByteArray formato = lector.format();
	const bool conocido =
		formato == "jpeg" || formato == "png" || formato == "webp" || formato == "bmp" || formato == "gif";
	bool derecha = true;
	if (conocido) {
		const QSize medida = lector.size();
		if (!medida.isValid() || qint64(medida.width()) * medida.height() > LimitesMiniatura::puntosMaximos) {
			m.motivo = medida.isValid() ? u"La imagen tiene demasiados píxeles."_s
										: u"La imagen está dañada y no se puede abrir."_s;
			return m;
		}
		if (!entero(m.bytes, formato)) {
			m.motivo = u"La imagen está dañada o incompleta."_s;
			return m;
		}
		derecha = lector.transformation() == QImageIOHandler::TransformationNone;
		m.imagen = lector.read();
	} else {
		const QByteArray marca = m.bytes.mid(4, 8);
		const bool heic = marca.startsWith("ftyp") &&
						  (marca.endsWith("heic") || marca.endsWith("heix") || marca.endsWith("mif1") ||
						   marca.endsWith("hevc") || marca.endsWith("msf1"));
		if (heic)
			m.imagen = leerConWindows(ruta);
		if (m.imagen.isNull()) {
			m.motivo = heic ? u"Es una foto HEIC y este PC no la puede leer. Guárdala como JPG y vuelve a elegirla."_s
							: u"Ese archivo no es una imagen que se pueda usar (JPG, PNG, WebP, BMP, GIF o HEIC)."_s;
			return m;
		}
		derecha = false;
	}
	if (m.imagen.isNull()) {
		m.motivo = u"La imagen está dañada y no se puede abrir."_s;
		return m;
	}
	const bool otroColor = m.imagen.format() == QImage::Format_CMYK8888 ||
						   (m.imagen.colorSpace().isValid() && m.imagen.colorSpace() != QColorSpace(QColorSpace::SRgb));
	if (m.imagen.colorSpace().isValid() && m.imagen.colorSpace() != QColorSpace(QColorSpace::SRgb) &&
		m.imagen.format() != QImage::Format_CMYK8888)
		m.imagen.convertToColorSpace(QColorSpace::SRgb);
	m.transparente = tieneTransparencia(m.imagen);
	m.apaisada = es169(m.imagen.size());
	const bool deYoutube = formato == "jpeg" || formato == "png";
	m.sirve = deYoutube && derecha && !otroColor && !m.transparente && m.apaisada && m.peso <= LimitesMiniatura::bytes;
	if (m.sirve)
		m.extension = formato == "png" ? u"png"_s : u"jpg"_s;
	if (m.imagen.width() < LimitesMiniatura::anchoMinimo)
		m.aviso = u"La imagen es muy pequeña (%1 x %2): se verá borrosa."_s.arg(m.imagen.width()).arg(m.imagen.height());
	return m;
}

QImage componerMiniatura(const QImage &original, const Encuadre &e, int anchoPedido)
{
	if (original.isNull())
		return {};
	const double w = original.width(), h = original.height();
	const double razon = 16.0 / 9.0;
	QRectF recorte(0, 0, w, h);
	QSizeF lienzo(w, h);
	if (!es169(original.size())) {
		if (e.recortar) {
			const QSizeF t = w / h > razon ? QSizeF(h * razon, h) : QSizeF(w, w / razon);
			recorte = QRectF(QPointF((w - t.width()) * std::clamp(e.x, 0.0, 1.0),
									 (h - t.height()) * std::clamp(e.y, 0.0, 1.0)),
							 t);
			lienzo = t;
		} else {
			lienzo = w / h > razon ? QSizeF(w, w / razon) : QSizeF(h * razon, h);
		}
	}
	const double ancho = anchoPedido > 0 ? anchoPedido
										 : std::min<double>(lienzo.width(), LimitesMiniatura::anchoMaximo);
	const QSize final(std::max(1, qRound(ancho)), std::max(1, qRound(ancho / razon)));
	QImage salida(final, QImage::Format_RGB32);
	// Las transparencias quedan sobre negro.
	salida.fill(Qt::black);
	QPainter p(&salida);
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	const double escala = ancho / lienzo.width();
	const QSize puesta(std::max(1, qRound(recorte.width() * escala)), std::max(1, qRound(recorte.height() * escala)));
	if (!es169(original.size()) && !e.recortar) {
		// El fondo: la misma imagen cubriendo, muy achicada y vuelta a agrandar.
		const QImage chico = original.scaled(48, 27, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)
								 .convertToFormat(QImage::Format_RGB32);
		const QImage centro = chico.copy((chico.width() - 48) / 2, (chico.height() - 27) / 2, 48, 27);
		p.drawImage(QRect(QPoint(), final), centro);
		p.fillRect(QRect(QPoint(), final), QColor(0, 0, 0, 90));
	}
	const QImage parte = recorte.size() == original.size() ? original : original.copy(recorte.toAlignedRect());
	p.drawImage(QPoint((final.width() - puesta.width()) / 2, (final.height() - puesta.height()) / 2),
				parte.scaled(puesta, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
	return salida;
}

MiniaturaHecha hacerMiniatura(const MiniaturaLeida &o, const Encuadre &encuadre, qint64 tope)
{
	MiniaturaHecha h;
	h.aviso = o.aviso;
	if (o.imagen.isNull())
		return h;
	if (o.sirve && o.peso <= tope) {
		h.datos = o.bytes;
		h.extension = o.extension;
		h.nota = u"Lista: se usa tal cual (%1)."_s.arg(comoMB(o.peso));
		return h;
	}
	const QImage entera = componerMiniatura(o.imagen, encuadre);
	// Sin bajar de 1280 salvo que la original sea menor.
	const int minimo = std::min(entera.width(), LimitesMiniatura::ancho);
	QImage puesta = entera;
	// Primero la calidad, después el tamaño.
	for (int calidad : {95, 90, 85, 80, 75}) {
		h.datos = comoJpg(puesta, calidad);
		if (h.datos.size() <= tope)
			break;
	}
	for (double ancho = entera.width() * 0.85; h.datos.size() > tope && puesta.width() > minimo; ancho *= 0.85) {
		puesta = entera.scaledToWidth(std::max(minimo, qRound(ancho)), Qt::SmoothTransformation);
		for (int calidad : {88, 82, 75}) {
			h.datos = comoJpg(puesta, calidad);
			if (h.datos.size() <= tope)
				break;
		}
	}
	for (int calidad = 68; h.datos.size() > tope && calidad >= 5; calidad -= 9)
		h.datos = comoJpg(puesta, calidad);
	if (h.datos.isEmpty() || h.datos.size() > tope) {
		h.datos.clear();
		return h;
	}
	h.extension = u"jpg"_s;
	// Se dice lo que se hizo: comprimir solo si pesaba de más.
	h.nota = o.peso > tope  ? u"Ajustada: de %1 a %2"_s.arg(comoMB(o.peso), comoMB(h.datos.size()))
			 : !o.apaisada  ? u"Ajustada solo la forma, a 16:9: no hizo falta comprimirla"_s
							: u"Convertida a lo que pide YouTube: no hizo falta comprimirla"_s;
	return h;
}
