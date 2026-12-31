// El manejo de obs_display sigue al de OBSQTDisplay (frontend/, GPLv2 o posterior).

#include "monitor.h"

#include "estilo.h"

#include <graphics/graphics.h>

#include <QHBoxLayout>
#include <QMenu>
#include <QShowEvent>
#include <QTimer>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

Pantalla::Pantalla(std::function<void()> dibujar, QWidget *parent) : QWidget(parent), dibujar_(std::move(dibujar))
{
	setAttribute(Qt::WA_PaintOnScreen);
	setAttribute(Qt::WA_StaticContents);
	setAttribute(Qt::WA_NoSystemBackground);
	setAttribute(Qt::WA_OpaquePaintEvent);
	setAttribute(Qt::WA_DontCreateNativeAncestors);
	setAttribute(Qt::WA_NativeWindow);
}

Pantalla::~Pantalla()
{
	soltar();
}

void Pantalla::soltar()
{
	if (!display_)
		return;
	obs_display_remove_draw_callback(display_, pintar, this);
	obs_display_destroy(display_);
	display_ = nullptr;
	dibujar_ = nullptr;
}

void Pantalla::crear()
{
	if (display_ || !dibujar_ || !isVisible())
		return;
	gs_init_data datos = {};
	datos.window.hwnd = reinterpret_cast<void *>(winId());
	const QSize tamano = size() * devicePixelRatioF();
	datos.cx = uint32_t(tamano.width());
	datos.cy = uint32_t(tamano.height());
	datos.format = GS_BGRA;
	datos.zsformat = GS_ZS_NONE;
	display_ = obs_display_create(&datos, fondo_);
	if (display_)
		obs_display_add_draw_callback(display_, pintar, this);
}

void Pantalla::pintar(void *param, uint32_t cx, uint32_t cy)
{
	const auto *pantalla = static_cast<Pantalla *>(param);
	// Siempre 16:9 sin deformar.
	const float escala = std::min(cx / 1920.0f, cy / 1080.0f);
	const int ancho = int(1920 * escala);
	const int alto = int(1080 * escala);
	gs_viewport_push();
	gs_projection_push();
	gs_ortho(0.0f, 1920.0f, 0.0f, 1080.0f, -100.0f, 100.0f);
	gs_set_viewport((int(cx) - ancho) / 2, (int(cy) - alto) / 2, ancho, alto);
	pantalla->dibujar_();
	gs_projection_pop();
	gs_viewport_pop();
}

void Pantalla::showEvent(QShowEvent *evento)
{
	QWidget::showEvent(evento);
	crear();
}

void Pantalla::resizeEvent(QResizeEvent *evento)
{
	QWidget::resizeEvent(evento);
	crear();
	if (display_) {
		const QSize tamano = size() * devicePixelRatioF();
		obs_display_resize(display_, uint32_t(tamano.width()), uint32_t(tamano.height()));
	}
}

void Pantalla::paintEvent(QPaintEvent *)
{
	crear();
}

Transporte::Transporte(Motor &motor, QWidget *parent) : QWidget(parent), motor_(motor)
{
	auto *todo = new QVBoxLayout(this);
	todo->setContentsMargins(0, 0, 0, 0);
	todo->setSpacing(2);
	barra_ = new QSlider(Qt::Horizontal);
	barra_->setFocusPolicy(Qt::NoFocus);
	barra_->setPageStep(0);
	todo->addWidget(barra_);
	auto *fila = new QHBoxLayout;
	todo->addLayout(fila);

	auto *inicio = Estilo::botonIcono(Estilo::Icono::inicio, u"Volver al inicio"_s);
	auto *atras = Estilo::botonIcono(Estilo::Icono::atras, u"Retroceder 10 segundos"_s);
	reproducir_ = Estilo::botonIcono(Estilo::Icono::reproducir, u"Reproducir o pausar"_s, "iconoClaro");
	auto *adelante = Estilo::botonIcono(Estilo::Icono::adelante, u"Avanzar 10 segundos"_s);
	for (QPushButton *b : {inicio, atras, reproducir_, adelante})
		fila->addWidget(b);
	fila->addStretch();
	transcurrido_ = new QLabel;
	restante_ = new QLabel;
	for (QLabel *l : {transcurrido_, restante_}) {
		l->setStyleSheet(u"font-family: 'IBM Plex Mono', 'Consolas';"_s);
		fila->addWidget(l);
	}

	connect(inicio, &QPushButton::clicked, this, [this] { motor_.irA(entrada_, 0); });
	// En fotos y listas pasan de elemento; en lo demás, 10 segundos.
	const auto paso = [this](int sentido) {
		const EstadoMedio m = motor_.medio(entrada_);
		if (m.elementos)
			motor_.saltar(entrada_, sentido);
		else
			motor_.irA(entrada_, m.posicionMs + sentido * 10000);
	};
	connect(atras, &QPushButton::clicked, this, [paso] { paso(-1); });
	connect(adelante, &QPushButton::clicked, this, [paso] { paso(1); });
	atras->setObjectName(u"anterior"_s);
	adelante->setObjectName(u"siguiente"_s);
	// «3 / 12»: al pulsarlo se salta a la que se quiera.
	cual_ = Estilo::boton(u""_s, "", u"Ir a una lámina, foto o video"_s);
	cual_->setObjectName(u"cual"_s);
	connect(cual_, &QPushButton::clicked, this, [this] {
		auto *menu = new QMenu(this);
		menu->setObjectName(u"menuLaminas"_s);
		menu->setAttribute(Qt::WA_DeleteOnClose);
		menu->setStyleSheet(u"QMenu { menu-scrollable: 1; }"_s);
		const EstadoMedio m = motor_.medio(entrada_);
		for (int i = 0; i < m.elementos; ++i) {
			QAction *a = menu->addAction(u"%1"_s.arg(i + 1));
			a->setCheckable(true);
			a->setChecked(i + 1 == m.elemento);
			connect(a, &QAction::triggered, this, [this, i] { motor_.irAElemento(entrada_, i); });
		}
		menu->popup(cual_->mapToGlobal(QPoint(0, cual_->height())));
	});
	fila->addWidget(cual_);
	connect(reproducir_, &QPushButton::clicked, this,
			[this] { motor_.reproducir(entrada_, !motor_.medio(entrada_).reproduciendo); });
	// Al arrastrar o hacer clic en la barra.
	connect(barra_, &QSlider::sliderMoved, this, [this](int ms) { motor_.irA(entrada_, ms); });
	connect(barra_, &QSlider::actionTriggered, this, [this](int accion) {
		if (accion != QAbstractSlider::SliderMove)
			motor_.irA(entrada_, barra_->sliderPosition());
	});

	auto *cada = new QTimer(this);
	connect(cada, &QTimer::timeout, this, [this] { actualizar(); });
	cada->start(100);
	hide();
}

void Transporte::mostrar(const QUuid &entrada)
{
	entrada_ = entrada;
	setVisible(motor_.medio(entrada_).hay);
	actualizar();
}

void Transporte::actualizar()
{
	const EstadoMedio m = motor_.medio(entrada_);
	setVisible(m.hay);
	if (!m.hay)
		return;
	if (!barra_->isSliderDown()) {
		barra_->setRange(0, int(m.duracionMs));
		barra_->setValue(int(m.posicionMs));
	}
	reproducir_->setText(QString(QChar(m.reproduciendo ? Estilo::Icono::pausar : Estilo::Icono::reproducir)));
	// Unas fotos a mano no tienen tiempo que mostrar.
	const bool conTiempo = !m.elementos || m.duracionMs > 0;
	// Las láminas se pasan, no se reproducen.
	reproducir_->setVisible(!m.elementos || m.reproduciendo || m.duracionMs > 0);
	for (QWidget *w : {static_cast<QWidget *>(barra_), static_cast<QWidget *>(transcurrido_),
					   static_cast<QWidget *>(restante_)})
		w->setVisible(conTiempo);
	findChild<QPushButton *>(u"anterior"_s)->setToolTip(m.elementos ? u"Anterior"_s : u"Retroceder 10 segundos"_s);
	findChild<QPushButton *>(u"siguiente"_s)->setToolTip(m.elementos ? u"Siguiente"_s : u"Avanzar 10 segundos"_s);
	cual_->setVisible(m.elementos > 0);
	cual_->setText(u"%1 / %2"_s.arg(m.elemento).arg(m.elementos));
	transcurrido_->setText(Estilo::reloj(m.posicionMs));
	const qint64 queda = std::max<qint64>(0, m.duracionMs - m.posicionMs);
	restante_->setText(u"-"_s + Estilo::reloj(queda + 999));
	const bool apurado = m.duracionMs && queda <= 10000;
	restante_->setStyleSheet(u"font-family: 'IBM Plex Mono', 'Consolas'; font-size: 18px; font-weight: 700; %1"_s.arg(
		apurado ? u"color: #ff7b85;"_s : QString()));
}

namespace {

constexpr int altoPie = 96;

} // namespace

Monitor::Monitor(const QString &titulo, const char *color, Motor &motor, std::function<void()> dibujar)
{
	setObjectName(u"panel"_s);
	auto *todo = new QVBoxLayout(this);
	todo->setContentsMargins(0, 0, 0, 0);
	todo->setSpacing(0);

	auto *cabecera = new QFrame;
	cabecera->setObjectName(u"cabecera"_s);
	cabecera->setProperty("salida", QString::fromLatin1(color));
	cabecera->setFixedHeight(34);
	auto *fila = new QHBoxLayout(cabecera);
	fila->setContentsMargins(12, 0, 12, 0);
	auto *t = new QLabel(titulo);
	t->setStyleSheet(u"font-weight: 700;"_s);
	nombre_ = new QLabel;
	nombre_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	nombre_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	fila->addWidget(t);
	fila->addWidget(nombre_, 1);
	cabecera_ = fila;
	todo->addWidget(cabecera);

	pantalla_ = new Pantalla(std::move(dibujar));
	todo->addWidget(pantalla_);

	auto *abajo = new QWidget;
	// Alto fijo para lo más alto que lleva, así la bóveda no salta al aparecer un video.
	abajo->setFixedHeight(altoPie);
	pie_ = new QVBoxLayout(abajo);
	pie_->setContentsMargins(10, 4, 10, 4);
	pie_->setSpacing(4);
	transporte_ = new Transporte(motor);
	pie_->addWidget(transporte_);
	todo->addWidget(abajo);
	// Lo que sobre (la Sala es más alta con el retorno) queda debajo, no entre las piezas.
	todo->addStretch(1);
}

void Monitor::mostrar(const QString &nombre, const QUuid &entrada)
{
	nombre_->setText(nombre);
	transporte_->mostrar(entrada);
}

void Monitor::resizeEvent(QResizeEvent *evento)
{
	QFrame::resizeEvent(evento);
	pantalla_->setFixedHeight(std::min(width() * 9 / 16, limite_));
}

void Monitor::limitarAlto(int alto)
{
	limite_ = alto;
	pantalla_->setFixedHeight(std::min(width() * 9 / 16, limite_));
}

void Monitor::agregarFranja(QWidget *franja)
{
	static_cast<QVBoxLayout *>(layout())->addWidget(franja);
}

QPushButton *Monitor::botonCabecera(const QString &texto, const QString &ayuda)
{
	auto *b = Estilo::boton(texto, "cabecera", ayuda);
	cabecera_->addWidget(b);
	return b;
}
