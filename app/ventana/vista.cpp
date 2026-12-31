#include "vista.h"

#include "estilo.h"
#include "ventana.h"

#include <graphics/graphics.h>

#include <QApplication>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace {

const QColor fondo(0x17, 0x18, 0x1c), neutro(0x3a, 0x3d, 0x46), naranja(0xff, 0x9a, 0x1f), verde(0x21, 0x7a, 0x4b),
	azul(0x6c, 0xb2, 0xf0);

constexpr int margen = 12;
constexpr int borde = 4;

void cuadro(const QRect &r, const QColor &color)
{
	gs_effect_t *solido = obs_get_base_effect(OBS_EFFECT_SOLID);
	vec4 v;
	vec4_set(&v, float(color.redF()), float(color.greenF()), float(color.blueF()), 1.0f);
	gs_effect_set_vec4(gs_effect_get_param_by_name(solido, "color"), &v);
	gs_matrix_push();
	gs_matrix_translate3f(float(r.x()), float(r.y()), 0.0f);
	while (gs_effect_loop(solido, "Solid"))
		gs_draw_sprite(nullptr, 0, uint32_t(r.width()), uint32_t(r.height()));
	gs_matrix_pop();
}

QString reloj(qint64 ms)
{
	const qint64 s = ms / 1000;
	return u"%1:%2:%3"_s.arg(s / 3600, 2, 10, QChar(u'0')).arg(s / 60 % 60, 2, 10, QChar(u'0')).arg(s % 60, 2, 10, QChar(u'0'));
}

} // namespace

VistaEntradas::VistaEntradas(Ventana &ventana) : ventana_(ventana)
{
	setObjectName(u"vistaEntradas"_s);
	setAttribute(Qt::WA_StyledBackground);
	setStyleSheet(u"#vistaEntradas { background: #17181c; }"_s);
	setFocusPolicy(Qt::StrongFocus);
	auto *todo = new QVBoxLayout(this);
	todo->setContentsMargins(0, 0, 0, 0);
	todo->setSpacing(0);
	pantalla_ = new Pantalla([this] { dibujar(); });
	pantalla_->setObjectName(u"superficie"_s);
	pantalla_->ponerFondo(0xFF1C1817);
	pantalla_->installEventFilter(this);
	todo->addWidget(pantalla_, 1);

	auto *abajo = new QHBoxLayout;
	abajo->setContentsMargins(margen, 6, margen, 8);
	auto *pista = new QLabel(u"Un clic lo pone en previo, doble clic lo lanza."_s);
	pista->setProperty("tenue", true);
	abajo->addWidget(pista, 1);
	auto *que = Estilo::boton(u"Qué se ve"_s);
	que->setObjectName(u"queSeVe"_s);
	connect(que, &QPushButton::clicked, this, [this, que] {
		auto *menu = new QMenu(this);
		menu->setObjectName(u"menuVista"_s);
		menu->setAttribute(Qt::WA_DeleteOnClose);
		for (const bool solo : {false, true}) {
			QAction *a = menu->addAction(solo ? u"Solo las cámaras"_s : u"Cámaras y entradas"_s, this,
										 [this, solo] { ponerSoloCamaras(solo); });
			a->setCheckable(true);
			a->setChecked(solo == soloCamaras_);
		}
		if (menuDePantallas)
			menuDePantallas(*menu);
		menu->popup(que->mapToGlobal(QPoint(0, -menu->sizeHint().height())));
	});
	abajo->addWidget(que);
	paginar_ = Estilo::boton(u""_s);
	paginar_->setObjectName(u"paginar"_s);
	connect(paginar_, &QPushButton::clicked, this, [this] { siguientePagina(); });
	abajo->addWidget(paginar_);
	auto *cerrar = Estilo::boton(u"Cerrar"_s);
	cerrar->setObjectName(u"cerrarVista"_s);
	connect(cerrar, &QPushButton::clicked, this, [this] {
		if (alCerrar)
			alCerrar();
	});
	abajo->addWidget(cerrar);
	for (QPushButton *b : {que, paginar_, cerrar})
		b->setFocusPolicy(Qt::NoFocus);
	todo->addLayout(abajo);

	// El primer clic de un doble clic no debe cambiar el previo.
	esperaClic_.setSingleShot(true);
	connect(&esperaClic_, &QTimer::timeout, this, [this] {
		if (!pendiente_.isNull())
			ventana_.sesion().ponerEnPrevio(pendiente_);
		pendiente_ = {};
		actualizar();
	});
	connect(&reloj_, &QTimer::timeout, this, [this] {
		actualizar();
		nivel_ = float(std::clamp((ventana_.motor().picoRecienteDb() + 60) / 60, 0.0, 1.0));
	});
	reloj_.start(200);
	actualizar();
}

VistaEntradas::~VistaEntradas()
{
	pantalla_->soltar();
	for (obs_source_t *f : fuentes_)
		obs_source_release(f);
	obs_source_release(previo_);
	obs_enter_graphics();
	gs_texture_destroy(textura_);
	gs_timer_destroy(cronometro_);
	gs_timer_range_destroy(rango_);
	obs_leave_graphics();
}

QRect VistaEntradas::imagenDe(int i)
{
	if (i < arriba) {
		const int w = (1920 - margen * 4) / 3;
		return {margen + i * (w + margen), margen, w, w * 9 / 16};
	}
	const int w = (1920 - margen * 5) / 4;
	const int n = i - arriba;
	const int alto = w * 9 / 16;
	return {margen + (n % 4) * (w + margen), 421 + (n / 4) * (alto + 40 + margen), w, alto};
}

QRect VistaEntradas::franjaDe(int i)
{
	const QRect r = imagenDe(i);
	return {r.x(), r.y() + r.height(), r.width(), 40};
}

int VistaEntradas::recuadroEn(const QPoint &punto) const
{
	// La superficie dibuja siempre 16:9, centrado.
	const double escala = std::min(pantalla_->width() / 1920.0, pantalla_->height() / 1080.0);
	if (escala <= 0)
		return -1;
	const QPoint v(int((punto.x() - (pantalla_->width() - 1920 * escala) / 2) / escala),
				   int((punto.y() - (pantalla_->height() - 1080 * escala) / 2) / escala));
	for (int i = 0; i < arriba + visibles_.size(); ++i)
		if (imagenDe(i).united(franjaDe(i)).contains(v))
			return i;
	return -1;
}

QPoint VistaEntradas::centroDe(int i) const
{
	const double escala = std::min(pantalla_->width() / 1920.0, pantalla_->height() / 1080.0);
	const QPoint c = imagenDe(i).center();
	return {int((pantalla_->width() - 1920 * escala) / 2 + c.x() * escala),
			int((pantalla_->height() - 1080 * escala) / 2 + c.y() * escala)};
}

void VistaEntradas::ponerSoloCamaras(bool solo)
{
	soloCamaras_ = solo;
	pagina_ = 0;
	actualizar();
}

void VistaEntradas::siguientePagina()
{
	++pagina_;
	actualizar();
}

bool VistaEntradas::eventFilter(QObject *objeto, QEvent *evento)
{
	if (objeto != pantalla_ || (evento->type() != QEvent::MouseButtonPress && evento->type() != QEvent::MouseButtonDblClick))
		return false;
	auto *raton = static_cast<QMouseEvent *>(evento);
	if (raton->button() != Qt::LeftButton)
		return true;
	const int i = recuadroEn(raton->position().toPoint()) - arriba;
	const QUuid id = i >= 0 ? visibles_.value(i) : QUuid();
	if (evento->type() == QEvent::MouseButtonDblClick) {
		esperaClic_.stop();
		pendiente_ = {};
		if (!id.isNull()) {
			// Si el primer clic ya lo puso en previo, se deja como estaba.
			Sesion &s = ventana_.sesion();
			if (s.previo() == id && previoAntes_ != id)
				s.ponerEnPrevio(previoAntes_);
			s.lanzar(id);
		}
	} else if (!id.isNull()) {
		previoAntes_ = ventana_.sesion().previo();
		pendiente_ = id;
		esperaClic_.start(QApplication::doubleClickInterval() + 10);
	}
	actualizar();
	return true;
}

void VistaEntradas::keyPressEvent(QKeyEvent *evento)
{
	if (evento->key() == Qt::Key_Escape && alCerrar)
		alCerrar();
	else
		QWidget::keyPressEvent(evento);
}

void VistaEntradas::actualizar()
{
	const Proyecto &proyecto = ventana_.proyecto();
	const Sesion &sesion = ventana_.sesion();
	Motor &motor = ventana_.motor();

	QList<QUuid> todas;
	for (const Entrada &e : proyecto.entradas()) {
		const TipoContenido t = e.contenido.tipo;
		if (!soloAudio(e.contenido) && t != TipoContenido::EntradaAudio &&
			(!soloCamaras_ || t == TipoContenido::Camara || t == TipoContenido::CamaraRed))
			todas.append(e.id);
	}
	const int paginas = std::max(1, int((todas.size() + porPagina - 1) / porPagina));
	pagina_ %= paginas;
	visibles_ = todas.mid(pagina_ * porPagina, porPagina);
	paginar_->setVisible(paginas > 1);
	const int siguiente = (pagina_ + 1) % paginas * porPagina;
	paginar_->setText(u"%1 a %2"_s.arg(siguiente + 1).arg(std::min(siguiente + porPagina, int(todas.size()))));

	const auto nombre = [&](const QUuid &id) {
		const Entrada *e = proyecto.buscar(id);
		return e ? e->nombre : u"Nada"_s;
	};
	const auto deSalida = [&](const QUuid &salida) {
		return sesion.enNegro(salida) ? u"En negro"_s : nombre(sesion.alAire(salida));
	};
	const EstadoTransmision emision = ventana_.estadoTransmision();
	const QString tiempo = emision.activa     ? reloj(emision.tiempoMs)
						   : motor.grabando() ? reloj(motor.tiempoGrabacionMs())
											  : deSalida(Salidas::youtube);
	colores_ = {naranja, verde, azul};
	nombres_ = {u"Previo"_s, u"YouTube"_s, u"Sala"_s};
	detalles_ = {nombre(sesion.previo()), tiempo, deSalida(Salidas::sala)};
	for (const QUuid &id : visibles_) {
		colores_.append(sesion.alAire(Salidas::youtube) == id ? verde
						: sesion.alAire(Salidas::sala) == id  ? azul
						: sesion.previo() == id               ? naranja
															  : neutro);
		nombres_.append(u"%1  %2"_s.arg(proyecto.posicion(id)).arg(nombre(id)));
		const EstadoMedio m = motor.medio(id);
		detalles_.append(m.hay && m.duracionMs > 0
							 ? u"-"_s + Estilo::reloj(std::max<qint64>(0, m.duracionMs - m.posicionMs) + 999)
							 : QString());
	}

	QList<obs_source_t *> nuevas;
	for (const QUuid &id : visibles_)
		nuevas.append(motor.escenaDe(id));
	obs_source_t *previo = motor.fuentePrevio();
	{
		QMutexLocker b(&mutex_);
		nuevas.swap(fuentes_);
		std::swap(previo, previo_);
		base_ = {ventana_.configuracion().baseAncho, ventana_.configuracion().baseAlto};
	}
	// Las anteriores, ya sin que el dibujo las mire.
	for (obs_source_t *f : nuevas)
		obs_source_release(f);
	obs_source_release(previo);
	componer();
}

// Todo lo que no es imagen, en una capa que solo se rehace cuando cambia.
void VistaEntradas::componer()
{
	QString huella = nombres_.join(u'\n') + detalles_.join(u'\n');
	for (const QColor &c : colores_)
		huella += c.name();
	if (huella == huella_)
		return;
	huella_ = huella;
	QImage capa(1920, 1080, QImage::Format_ARGB32_Premultiplied);
	capa.fill(fondo);
	QPainter p(&capa);
	QFont letra(u"Segoe UI"_s);
	letra.setPixelSize(22);
	letra.setBold(true);
	p.setFont(letra);
	for (int i = 0; i < nombres_.size(); ++i) {
		const QRect imagen = imagenDe(i), franja = franjaDe(i);
		p.setCompositionMode(QPainter::CompositionMode_Source);
		p.fillRect(imagen, colores_.at(i));
		// El hueco por donde se ve la imagen.
		p.fillRect(imagen.adjusted(borde, borde, -borde, 0), Qt::transparent);
		p.setCompositionMode(QPainter::CompositionMode_SourceOver);
		p.fillRect(franja, colores_.at(i));
		p.setPen(colores_.at(i) == naranja || colores_.at(i) == azul ? fondo : QColor(Qt::white));
		const QRect texto = franja.adjusted(14, 0, -14, 0);
		const int ancho = detalles_.at(i).isEmpty()
							  ? 0
							  : std::min(p.fontMetrics().horizontalAdvance(detalles_.at(i)), texto.width() / 2);
		p.drawText(texto, Qt::AlignRight | Qt::AlignVCenter,
				   p.fontMetrics().elidedText(detalles_.at(i), Qt::ElideRight, ancho));
		p.drawText(texto, Qt::AlignLeft | Qt::AlignVCenter,
				   p.fontMetrics().elidedText(nombres_.at(i), Qt::ElideRight, texto.width() - ancho - 12));
	}
	p.end();
	QMutexLocker b(&mutex_);
	capa_ = capa;
	capaNueva_ = true;
}

void VistaEntradas::medir(bool si)
{
	nsDibujo_ = nsGrafica_ = 0;
	cuadros_ = medidosGrafica_ = 0;
	medir_ = si;
}

double VistaEntradas::msDeDibujo() const
{
	return cuadros_ ? nsDibujo_ / 1e6 / cuadros_ : 0;
}

double VistaEntradas::msDeGrafica() const
{
	return medidosGrafica_ ? nsGrafica_ / 1e6 / medidosGrafica_ : 0;
}

void VistaEntradas::dibujar()
{
	QElapsedTimer dura;
	dura.start();
	if (medir_) {
		if (!cronometro_) {
			cronometro_ = gs_timer_create();
			rango_ = gs_timer_range_create();
		}
		// El del cuadro anterior ya está listo.
		if (cronometrando_) {
			bool roto = false;
			uint64_t frecuencia = 0, pasos = 0;
			if (gs_timer_range_get_data(rango_, &roto, &frecuencia) && !roto && frecuencia &&
				gs_timer_get_data(cronometro_, &pasos)) {
				nsGrafica_ += qint64(double(pasos) * 1e9 / double(frecuencia));
				++medidosGrafica_;
			}
		}
		gs_timer_range_begin(rango_);
		gs_timer_begin(cronometro_);
	}

	gs_rect todo;
	gs_get_viewport(&todo);
	const double escala = todo.cx / 1920.0;
	const auto en = [&](const QRect &r, float ancho, float alto) {
		gs_set_viewport(todo.x + int(r.x() * escala), todo.y + int(r.y() * escala), int(r.width() * escala),
						int(r.height() * escala));
		gs_ortho(0.0f, ancho, 0.0f, alto, -100.0f, 100.0f);
	};
	QMutexLocker b(&mutex_);
	gs_viewport_push();
	gs_projection_push();
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	// Los tres de arriba: negro detrás y lo que haya.
	for (int i = 0; i < arriba + fuentes_.size(); ++i) {
		en(imagenDe(i), 1920.0f, 1080.0f);
		cuadro({0, 0, 1920, 1080}, Qt::black);
		if (i == 1 || i == 2) {
			ventana_.motor().dibujarSalida(i == 1 ? Salidas::youtube : Salidas::sala);
			continue;
		}
		obs_source_t *fuente = i == 0 ? previo_ : fuentes_.at(i - arriba);
		if (!fuente)
			continue;
		gs_ortho(0.0f, float(base_.width()), 0.0f, float(base_.height()), -100.0f, 100.0f);
		obs_source_video_render(fuente);
	}

	gs_set_viewport(todo.x, todo.y, todo.cx, todo.cy);
	gs_ortho(0.0f, 1920.0f, 0.0f, 1080.0f, -100.0f, 100.0f);
	if (capaNueva_) {
		if (!textura_)
			textura_ = gs_texture_create(1920, 1080, GS_BGRA, 1, nullptr, GS_DYNAMIC);
		if (textura_)
			gs_texture_set_image(textura_, capa_.constBits(), uint32_t(capa_.bytesPerLine()), false);
		capaNueva_ = false;
	}
	if (textura_) {
		gs_effect_t *efecto = obs_get_base_effect(OBS_EFFECT_DEFAULT);
		gs_effect_set_texture(gs_effect_get_param_by_name(efecto, "image"), textura_);
		while (gs_effect_loop(efecto, "Draw"))
			gs_draw_sprite(textura_, 0, 1920, 1080);
	}
	// El medidor de lo que sale a YouTube.
	const QRect yt = imagenDe(1);
	const QRect barra(yt.right() - 22, yt.y() + 14, 10, yt.height() - 28);
	cuadro(barra, fondo);
	const int alto = int(barra.height() * nivel_);
	if (alto > 0)
		cuadro({barra.x(), barra.y() + barra.height() - alto, barra.width(), alto}, QColor(0x3f, 0xb9, 0x6a));
	gs_blend_state_pop();
	gs_projection_pop();
	gs_viewport_pop();

	if (medir_) {
		gs_timer_end(cronometro_);
		gs_timer_range_end(rango_);
		cronometrando_ = true;
		nsDibujo_ += dura.nsecsElapsed();
		++cuadros_;
	}
}
