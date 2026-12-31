#include "rotulo.h"

#include <obs-module.h>

#include <QDateTime>
#include <QFileInfo>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QTextLayout>

#include <algorithm>
#include <atomic>

using namespace Qt::StringLiterals;

namespace {

constexpr int ancho = 1920, alto = 1080;
constexpr int tamanoMinimo = 30;

struct Renglon {
	QString texto;
	int ancho;
};

// Respeta los cortes de línea del texto y parte las que no caben.
QList<Renglon> renglones(const QString &texto, const QFont &fuente, int maximo)
{
	const QFontMetrics medida(fuente);
	QList<Renglon> lista;
	for (const QString &linea : texto.split(u'\n', Qt::SkipEmptyParts)) {
		QTextLayout reparto(linea, fuente);
		QTextOption opcion;
		opcion.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
		reparto.setTextOption(opcion);
		reparto.beginLayout();
		for (QTextLine l = reparto.createLine(); l.isValid(); l = reparto.createLine()) {
			l.setLineWidth(maximo);
			const QString trozo = linea.mid(l.textStart(), l.textLength()).trimmed();
			lista.append({trozo, medida.horizontalAdvance(trozo)});
		}
		reparto.endLayout();
	}
	return lista;
}

// El fondo de imagen ya escalado: leerlo y reducirlo en cada parte del himno cuesta
// demasiado en el hilo de la ventana. Se guardan los últimos, uno por salida y alguno más.
QImage fondoEscalado(const QString &ruta)
{
	struct Guardado {
		QString ruta;
		QDateTime fecha;
		qint64 bytes;
		QImage imagen;
	};
	static QList<Guardado> ultimos;
	const QFileInfo archivo(ruta);
	const QDateTime fecha = archivo.lastModified();
	const qint64 bytes = archivo.size();
	for (const Guardado &g : std::as_const(ultimos))
		if (g.ruta == ruta && g.fecha == fecha && g.bytes == bytes)
			return g.imagen;
	QImageReader lector(ruta);
	lector.setAutoTransform(true);
	// Llena la pantalla sin deformarse; lo que sobra se recorta.
	if (const QSize s = lector.size(); s.isValid())
		lector.setScaledSize(s.scaled(ancho, alto, Qt::KeepAspectRatioByExpanding));
	const QImage cargada = lector.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
	if (!cargada.isNull()) {
		ultimos.prepend({ruta, fecha, bytes, cargada});
		while (ultimos.size() > 3)
			ultimos.removeLast();
	}
	return cargada;
}

void escribir(QPainter &p, const EstiloLetra &e, const QFont &fuente, const QList<Renglon> &lista, int arriba)
{
	const QFontMetrics medida(fuente);
	QPainterPath camino;
	int y = arriba + medida.ascent();
	for (const Renglon &r : lista) {
		camino.addText((ancho - r.ancho) / 2.0, y, fuente, r.texto);
		y += medida.lineSpacing();
	}
	if (e.sombra)
		p.fillPath(camino.translated(4, 4), QColor(0, 0, 0, 170));
	if (e.contorno > 0)
		p.strokePath(camino, QPen(Qt::black, e.contorno * 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	const QColor color(e.color);
	p.fillPath(camino, color.isValid() ? color : QColor(Qt::white));
}

} // namespace

QImage pintarLetra(const EstiloLetra &e, const Letra &letra, const QSize &tamano, bool conFondo)
{
	QImage imagen(tamano, QImage::Format_ARGB32_Premultiplied);
	imagen.fill(Qt::transparent);
	QPainter p(&imagen);
	p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
	p.scale(double(tamano.width()) / ancho, double(tamano.height()) / alto);

	QColor fondo(e.colorFondo);
	if (!fondo.isValid())
		fondo = Qt::black;
	if (!e.franja && conFondo && e.fondo != u"video"_s) {
		p.fillRect(0, 0, ancho, alto, fondo);
		if (e.fondo == u"imagen"_s) {
			const QImage cargada = fondoEscalado(e.archivoFondo);
			if (!cargada.isNull())
				p.drawImage(QPoint((ancho - cargada.width()) / 2, (alto - cargada.height()) / 2), cargada);
		}
	}
	if (letra.texto.trimmed().isEmpty())
		return imagen;

	const bool conPie = e.referencia && !letra.pie.isEmpty();
	const int lados = e.franja ? std::max(60, e.margen) : e.margen;
	const int anchoTexto = ancho - 2 * lados;
	const int relleno = 24; // De la franja, encima y debajo del texto.
	const int maximo = e.franja ? alto * 45 / 100 : alto - 2 * e.margen;
	QFont fuente(e.fuente);
	fuente.setBold(e.negrita);
	QFont pie(e.fuente);
	QList<Renglon> lista;
	int altoTexto = 0, altoPie = 0;
	for (int px = e.tamano;; px -= 2) {
		fuente.setPixelSize(std::max(px, tamanoMinimo));
		pie.setPixelSize(std::max(22, fuente.pixelSize() * 2 / 5));
		lista = renglones(letra.texto, fuente, anchoTexto);
		altoTexto = int(lista.size()) * QFontMetrics(fuente).lineSpacing();
		altoPie = conPie ? QFontMetrics(pie).lineSpacing() + 12 : 0;
		const int total = altoTexto + (e.franja ? altoPie + 2 * relleno : 2 * altoPie);
		if (total <= maximo || px <= tamanoMinimo)
			break;
	}

	if (e.franja) {
		const int altoFranja = altoTexto + altoPie + 2 * relleno;
		const int y = e.posicion == u"arriba"_s   ? e.margen
					  : e.posicion == u"centro"_s ? (alto - altoFranja) / 2
												  : alto - e.margen - altoFranja;
		fondo.setAlpha(e.opacidad * 255 / 100);
		p.fillRect(0, y, ancho, altoFranja, fondo);
		escribir(p, e, fuente, lista, y + relleno);
		if (conPie)
			escribir(p, e, pie, renglones(letra.pie, pie, anchoTexto), y + relleno + altoTexto + 12);
	} else {
		// La referencia va abajo; el texto se centra en la pantalla, no en lo que queda.
		const int y = e.posicion == u"arriba"_s  ? e.margen
					  : e.posicion == u"abajo"_s ? alto - e.margen - altoPie - altoTexto
												 : (alto - altoTexto) / 2;
		escribir(p, e, fuente, lista, y);
		if (conPie)
			escribir(p, e, pie, renglones(letra.pie, pie, anchoTexto),
					 alto - std::max(30, e.margen / 2) - QFontMetrics(pie).lineSpacing());
	}
	return imagen;
}

namespace {

std::atomic<int> vivas = 0;

struct DeImagen {
	QImage imagen;
	gs_texture_t *textura = nullptr;
};

void *crearImagen(obs_data_t *ajustes, obs_source_t *)
{
	// El puntero solo vale mientras se crea: aquí se copia la imagen.
	const auto *imagen = reinterpret_cast<const QImage *>(static_cast<intptr_t>(obs_data_get_int(ajustes, "imagen")));
	++vivas;
	return new DeImagen{imagen ? *imagen : QImage(), nullptr};
}

void destruirImagen(void *datos)
{
	auto *d = static_cast<DeImagen *>(datos);
	obs_enter_graphics();
	gs_texture_destroy(d->textura);
	obs_leave_graphics();
	delete d;
	--vivas;
}

void dibujarImagen(void *datos, gs_effect_t *)
{
	auto *d = static_cast<DeImagen *>(datos);
	if (d->imagen.isNull())
		return;
	if (!d->textura) {
		const uint8_t *bits = d->imagen.constBits();
		d->textura = gs_texture_create(uint32_t(d->imagen.width()), uint32_t(d->imagen.height()), GS_BGRA, 1, &bits, 0);
		if (!d->textura)
			return;
	}
	gs_effect_t *efecto = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	gs_effect_set_texture(gs_effect_get_param_by_name(efecto, "image"), d->textura);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	while (gs_effect_loop(efecto, "Draw"))
		gs_draw_sprite(d->textura, 0, 0, 0);
	gs_blend_state_pop();
}

} // namespace

int imagenesDeLetraVivas()
{
	return vivas;
}

void registrarFuenteDeImagen()
{
	static obs_source_info info = {};
	info.id = "rotulo_imagen";
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_CAP_DISABLED;
	info.get_name = [](void *) { return "Letra"; };
	info.create = crearImagen;
	info.destroy = destruirImagen;
	info.video_render = dibujarImagen;
	info.get_width = [](void *datos) { return uint32_t(static_cast<DeImagen *>(datos)->imagen.width()); };
	info.get_height = [](void *datos) { return uint32_t(static_cast<DeImagen *>(datos)->imagen.height()); };
	obs_register_source(&info);
}

obs_source_t *crearFuenteDeImagen(const QImage &imagen)
{
	obs_data_t *datos = obs_data_create();
	obs_data_set_int(datos, "imagen", static_cast<long long>(reinterpret_cast<intptr_t>(&imagen)));
	obs_source_t *fuente = obs_source_create_private("rotulo_imagen", "letra", datos);
	obs_data_release(datos);
	return fuente;
}
