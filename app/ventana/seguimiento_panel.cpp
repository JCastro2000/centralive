#include "seguimiento_panel.h"

#include "estilo.h"

#include <graphics/graphics.h>
#include <graphics/vec4.h>

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;
using Seguimiento::Ajustes;
using Seguimiento::Perfil;
using Seguimiento::Situacion;

ControlSeguimiento::ControlSeguimiento(const QString &programa, const QStringList &argumentos)
	: seguidor_(std::make_unique<Seguimiento::Seguidor>(
		  programa.isEmpty() ? QCoreApplication::applicationDirPath() + u"/seguimiento.exe"_s : programa, argumentos))
{
	seguidor_->alOrdenar = [this](const Seguimiento::Mando &o) {
		if (alOrdenar)
			alOrdenar(o);
	};
	seguidor_->camara = [this] { return camara ? camara() : Seguimiento::Camara(); };
	tiempo_.start();
	reloj_.setInterval(30);
	QObject::connect(&reloj_, &QTimer::timeout, &reloj_, [this] { atender(); });
	reloj_.start();
}

ControlSeguimiento::~ControlSeguimiento()
{
	reloj_.stop();
	// Para la cámara mientras «alOrdenar» todavía existe.
	seguidor_.reset();
}

void ControlSeguimiento::ponerAjustes(const Ajustes &ajustes)
{
	seguidor_->ponerAjustes(ajustes);
	if (ajustes.usarTarjeta != tarjeta_) {
		tarjeta_ = ajustes.usarTarjeta;
		seguidor_->ayudante().ponerArgumentos(tarjeta_ ? QStringList() : QStringList{u"--sin-tarjeta"_s});
	}
}

QString ControlSeguimiento::falta() const
{
	if (seguidor_->ayudante().estado() == Seguimiento::Ayudante::Estado::NoInstalado)
		return u"el seguimiento no está instalado."_s;
	// El ayudante de verdad lleva su modelo al lado.
	const QFileInfo ayudante(seguidor_->ayudante().programa());
	if (ayudante.fileName() == u"seguimiento.exe"_s && !QFile::exists(ayudante.path() + u"/seguimiento_tiny.onnx"_s))
		return u"falta el modelo del seguimiento."_s;
	return {};
}

void ControlSeguimiento::atender()
{
	const qint64 ahora = tiempo_.elapsed();
	// Se cuenta desde que se pide: el cuadro llega un par de cuadros después.
	if (seguidor_->ayudante().estado() == Seguimiento::Ayudante::Estado::Listo &&
		ahora - pedidoEn_ >= Seguimiento::Seguidor::cuadroCadaMs) {
		pedidoEn_ = ahora;
		captura_.pedir();
	}
	QImage imagen;
	if (cuadroDePrueba ? seguidor_->quiereCuadro(ahora) && cuadroDePrueba(imagen) : captura_.tomar(imagen))
		seguidor_->cuadro(imagen.constBits(), imagen.width(), imagen.height(), int(imagen.bytesPerLine()), ahora);
	seguidor_->atender(ahora);
}

// ---- El bloque ----------------------------------------------------------------

namespace {

constexpr const char *hojaPropia = R"(
#seguimiento QPushButton[activo="si"] { background: #eff0f2; border-color: #eff0f2; color: #17181c; }
#seguimiento QPushButton[activo="verde"] { background: #5fc08a; border-color: #5fc08a; color: #10131a; }
#seguimiento QPushButton[clase="segmento"] { border-radius: 0; }
#seguimiento QSlider::sub-page:horizontal { background: #6db3f2; }
)";

QSlider *deslizador(QVBoxLayout *en, const QString &titulo, const QString &menos, const QString &mas,
					const QString &nombre)
{
	en->addWidget(new QLabel(titulo));
	auto *s = new QSlider(Qt::Horizontal);
	s->setObjectName(nombre);
	s->setRange(0, 100);
	s->setFocusPolicy(Qt::NoFocus);
	en->addWidget(s);
	auto *fila = new QHBoxLayout;
	for (const QString &texto : {menos, mas}) {
		auto *l = new QLabel(texto);
		l->setProperty("tenue", true);
		l->setStyleSheet(u"font-size: 11px;"_s);
		fila->addWidget(l);
		if (texto == menos)
			fila->addStretch();
	}
	en->addLayout(fila);
	return s;
}

} // namespace

PanelSeguimiento::PanelSeguimiento(ControlSeguimiento &control, QWidget *parent) : QFrame(parent), control_(control)
{
	setObjectName(u"seguimiento"_s);
	setStyleSheet(u"#seguimiento { background: #222328; border-radius: 6px; }"_s + QString::fromLatin1(hojaPropia));
	auto *en = new QVBoxLayout(this);
	en->setContentsMargins(12, 8, 12, 8);
	en->setSpacing(6);
	auto *titulo = new QLabel(u"Seguimiento"_s);
	titulo->setObjectName(u"titulo"_s);
	procesador_ = new QLabel(u"Usando el procesador"_s);
	procesador_->setObjectName(u"seguimientoProcesador"_s);
	procesador_->setProperty("tenue", true);
	procesador_->hide();
	auto *cabecera = new QHBoxLayout;
	cabecera->addWidget(titulo);
	cabecera->addStretch();
	cabecera->addWidget(procesador_);
	en->addLayout(cabecera);

	const auto par = [en](QPushButton *a, QPushButton *b, int entre) {
		auto *fila = new QHBoxLayout;
		fila->setSpacing(entre);
		for (QPushButton *boton : {a, b}) {
			boton->setMinimumHeight(32);
			fila->addWidget(boton, 1);
		}
		en->addLayout(fila);
	};
	pausado_ = Estilo::boton(u"Pausado"_s, "segmento");
	siguiendo_ = Estilo::boton(u"Siguiendo"_s, "segmento");
	pausado_->setObjectName(u"seguimientoPausado"_s);
	siguiendo_->setObjectName(u"seguimientoSiguiendo"_s);
	par(pausado_, siguiendo_, 0);
	rostro_ = Estilo::boton(u"Rostro"_s);
	cuerpo_ = Estilo::boton(u"Cuerpo"_s);
	rostro_->setObjectName(u"perfilRostro"_s);
	cuerpo_->setObjectName(u"perfilCuerpo"_s);
	par(rostro_, cuerpo_, 8);
	movimiento_ = deslizador(en, u"Movimiento"_s, u"Rápido"_s, u"Suave"_s, u"movimiento"_s);
	zona_ = deslizador(en, u"Zona quieta"_s, u"Angosta"_s, u"Ancha"_s, u"zonaQuieta"_s);
	auto *avanzados = Estilo::boton(u"Ajustes avanzados"_s);
	avanzados->setObjectName(u"seguimientoAjustes"_s);
	en->addWidget(avanzados);
	estado_ = new QLabel;
	estado_->setObjectName(u"seguimientoEstado"_s);
	estado_->setProperty("tenue", true);
	estado_->setWordWrap(true);
	// Siempre el mismo alto: que el resto de la página no salte.
	estado_->setFixedHeight(34);
	estado_->setAlignment(Qt::AlignTop);
	en->addWidget(estado_);

	connect(pausado_, &QPushButton::clicked, this, [this] {
		pedir(false);
	});
	connect(siguiendo_, &QPushButton::clicked, this, [this] {
		pedir(true);
	});
	connect(rostro_, &QPushButton::clicked, this, [this] { cambiar([](Ajustes &a) { a.perfil = Perfil::Rostro; }); });
	connect(cuerpo_, &QPushButton::clicked, this, [this] { cambiar([](Ajustes &a) { a.perfil = Perfil::Cuerpo; }); });
	connect(movimiento_, &QSlider::valueChanged, this, [this](int v) {
		cambiar([v](Ajustes &a) { a.movimiento = v / 100.0; }, !movimiento_->isSliderDown());
	});
	connect(zona_, &QSlider::valueChanged, this, [this](int v) {
		cambiar([v](Ajustes &a) { a.zonaQuieta = v / 100.0; }, !zona_->isSliderDown());
	});
	for (QSlider *s : {movimiento_, zona_})
		connect(s, &QSlider::sliderReleased, this, [this] {
			if (alCambiarAjustes)
				alCambiarAjustes(control_.ajustes());
		});
	connect(avanzados, &QPushButton::clicked, this, [this] { ajustesAvanzados(); });
	connect(&reloj_, &QTimer::timeout, this, [this] { actualizar(); });
	reloj_.start(200);
	actualizar();
}

void PanelSeguimiento::pedir(bool seguir)
{
	if (alPedir)
		alPedir(seguir);
	else
		control_.seguidor().seguir(seguir);
	actualizar();
}

void PanelSeguimiento::cambiar(const std::function<void(Ajustes &)> &como, bool guardar)
{
	Ajustes a = control_.ajustes();
	como(a);
	if (a == control_.ajustes())
		return;
	control_.ponerAjustes(a);
	if (guardar && alCambiarAjustes)
		alCambiarAjustes(a);
	actualizar();
}

void PanelSeguimiento::actualizar()
{
	const Seguimiento::Seguidor &s = control_.seguidor();
	const Ajustes &a = control_.ajustes();
	const bool instalado = control_.seguidor().ayudante().estado() != Seguimiento::Ayudante::Estado::NoInstalado;
	Estilo::marcar(pausado_, "activo", instalado && !s.siguiendo() ? u"si"_s : u""_s);
	Estilo::marcar(siguiendo_, "activo", instalado && s.siguiendo() ? u"verde"_s : u""_s);
	Estilo::marcar(rostro_, "activo", a.perfil == Perfil::Rostro ? u"si"_s : u""_s);
	Estilo::marcar(cuerpo_, "activo", a.perfil == Perfil::Cuerpo ? u"si"_s : u""_s);
	for (QWidget *w : {static_cast<QWidget *>(pausado_), static_cast<QWidget *>(siguiendo_)})
		w->setEnabled(instalado);
	for (auto [deslizador, valor] : {std::pair{movimiento_, a.movimiento}, std::pair{zona_, a.zonaQuieta}})
		if (!deslizador->isSliderDown()) {
			const QSignalBlocker bloqueo(deslizador);
			deslizador->setValue(int(std::lround(valor * 100)));
		}
	// Solo si se pidió la tarjeta y no se está usando.
	const auto &ayudante = control_.seguidor().ayudante();
	procesador_->setVisible(a.usarTarjeta && instalado &&
							(ayudante.procesadorPorFallo() ||
							 (ayudante.estado() == Seguimiento::Ayudante::Estado::Listo && !ayudante.usaTarjeta())));
	const Situacion situacion = instalado ? s.situacion() : Situacion::NoInstalado;
	estado_->setText(Seguimiento::textoDe(situacion));
	const bool mal = situacion == Situacion::SinAnalisis || situacion == Situacion::SinVideo ||
					 situacion == Situacion::SinCamara;
	estado_->setStyleSheet(mal ? u"color: #ffb454;"_s : u""_s);
}

void PanelSeguimiento::ajustesAvanzados()
{
	QDialog d(this);
	d.setObjectName(u"ajustesSeguimiento"_s);
	d.setWindowTitle(u"Ajustes del seguimiento"_s);
	d.setMinimumWidth(520);
	auto *en = new QVBoxLayout(&d);
	auto *f = new QFormLayout;
	en->addLayout(f);
	Ajustes a = control_.ajustes();

	auto *velocidad = new QSpinBox;
	velocidad->setObjectName(u"velocidadMaxima"_s);
	velocidad->setRange(1, 24);
	velocidad->setValue(a.velocidadMaxima);
	f->addRow(u"Velocidad máxima de la cámara"_s, velocidad);
	auto *altura = new QSpinBox;
	altura->setObjectName(u"altura"_s);
	altura->setRange(-20, 20);
	altura->setSuffix(u" %"_s);
	altura->setValue(int(std::lround(a.altura * 100)));
	f->addRow(u"Subir o bajar el encuadre"_s, altura);
	auto *zoom = new QCheckBox(u"Acercar y alejar solo, según el perfil"_s);
	zoom->setObjectName(u"zoomAutomatico"_s);
	zoom->setChecked(a.zoomAutomatico);
	f->addRow(zoom);
	auto *espera = new QDoubleSpinBox;
	espera->setObjectName(u"esperaPerdida"_s);
	espera->setRange(0.5, 30);
	espera->setSingleStep(0.5);
	espera->setDecimals(1);
	espera->setSuffix(u" s"_s);
	espera->setValue(a.esperaPerdidaS);
	f->addRow(u"Esperar antes de darla por perdida"_s, espera);
	auto *alPerder = new QComboBox;
	alPerder->setObjectName(u"alPerder"_s);
	alPerder->addItem(u"Quedarse quieta"_s, -1);
	if (posiciones)
		for (const auto &[memoria, nombre] : posiciones())
			alPerder->addItem(u"Volver a «%1»"_s.arg(nombre), memoria);
	if (a.alPerder == Seguimiento::AlPerder::Volver)
		alPerder->setCurrentIndex(std::max(0, alPerder->findData(a.posicionAlPerder)));
	f->addRow(u"Si la pierde"_s, alPerder);
	auto *captacion = new QSpinBox;
	captacion->setObjectName(u"limiteCaptacion"_s);
	captacion->setRange(30, 100);
	captacion->setSuffix(u" %"_s);
	captacion->setValue(int(std::lround(a.limiteCaptacion * 100)));
	captacion->setToolTip(u"Quien tenga la cabeza más abajo (el público de delante) no se elige solo"_s);
	f->addRow(u"Elegir sola a quien esté por encima del"_s, captacion);
	auto *tarjeta = new QCheckBox(u"Analizar con la tarjeta gráfica (si no, con el procesador)"_s);
	tarjeta->setObjectName(u"usarTarjeta"_s);
	tarjeta->setChecked(a.usarTarjeta);
	f->addRow(tarjeta);

	// Zonas límite: se marcan donde está mirando la cámara ahora.
	const std::optional<QPoint> aqui = control_.camara ? control_.camara().posicion : std::nullopt;
	auto *nota = new QLabel(aqui ? u"Zonas límite: lleva la cámara al borde del escenario y pulsa el lado para usar la posición actual."_s
								 : u"Límites: la cámara no informa su posición, no se pueden marcar."_s);
	nota->setProperty("tenue", true);
	nota->setWordWrap(true);
	en->addWidget(nota);
	auto *fila = new QHBoxLayout;
	const struct {
		const char *texto;
		const char *nombre;
		std::optional<int> Ajustes::*limite;
		bool horizontal;
	} limites[] = {{"Izquierda", "limiteIzquierdo", &Ajustes::limiteIzquierdo, true},
				   {"Derecha", "limiteDerecho", &Ajustes::limiteDerecho, true},
				   {"Arriba", "limiteArriba", &Ajustes::limiteArriba, false},
				   {"Abajo", "limiteAbajo", &Ajustes::limiteAbajo, false}};
	QList<QPushButton *> marcas;
	for (const auto &l : limites) {
		auto *b = Estilo::boton(QString::fromLatin1(l.texto), "", u"Marcar este límite donde está la cámara"_s);
		b->setObjectName(QString::fromLatin1(l.nombre));
		b->setEnabled(aqui.has_value());
		Estilo::marcar(b, "clase", a.*l.limite ? u"claro"_s : u""_s);
		QObject::connect(b, &QPushButton::clicked, &d, [this, &a, b, limite = l.limite, horizontal = l.horizontal] {
			const std::optional<QPoint> ahora = control_.camara ? control_.camara().posicion : std::nullopt;
			if (!ahora)
				return;
			a.*limite = horizontal ? ahora->x() : ahora->y();
			Estilo::marcar(b, "clase", u"claro"_s);
		});
		fila->addWidget(b);
		marcas.append(b);
	}
	auto *sinLimites = Estilo::boton(u"Quitar límites"_s);
	sinLimites->setObjectName(u"quitarLimites"_s);
	QObject::connect(sinLimites, &QPushButton::clicked, &d, [&a, marcas] {
		a.limiteIzquierdo = a.limiteDerecho = a.limiteArriba = a.limiteAbajo = std::nullopt;
		for (QPushButton *b : marcas)
			Estilo::marcar(b, "clase", u""_s);
	});
	fila->addWidget(sinLimites);
	en->addLayout(fila);

	auto *botones = new QDialogButtonBox;
	botones->addButton(u"Aceptar"_s, QDialogButtonBox::AcceptRole);
	botones->addButton(u"Cancelar"_s, QDialogButtonBox::RejectRole);
	en->addWidget(botones);
	QObject::connect(botones, &QDialogButtonBox::accepted, &d, &QDialog::accept);
	QObject::connect(botones, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	if (d.exec() != QDialog::Accepted)
		return;
	cambiar([&](Ajustes &n) {
		// Lo de fuera del diálogo (perfil, deslizadores) no se toca.
		n.velocidadMaxima = velocidad->value();
		n.altura = altura->value() / 100.0;
		n.zoomAutomatico = zoom->isChecked();
		n.esperaPerdidaS = espera->value();
		n.posicionAlPerder = alPerder->currentData().toInt();
		n.alPerder = n.posicionAlPerder >= 0 ? Seguimiento::AlPerder::Volver : Seguimiento::AlPerder::Quieta;
		n.limiteCaptacion = captacion->value() / 100.0;
		n.usarTarjeta = tarjeta->isChecked();
		n.limiteIzquierdo = a.limiteIzquierdo;
		n.limiteDerecho = a.limiteDerecho;
		n.limiteArriba = a.limiteArriba;
		n.limiteAbajo = a.limiteAbajo;
	});
}

// ---- La capa ------------------------------------------------------------------

namespace {

struct Trazo {
	QRectF rect; // En fracción de la imagen.
	QColor color;
};

// Rectángulos rellenos: es lo único que hace falta, y sirve igual con libobs y con Qt.
QList<Trazo> trazos(const Seguimiento::Vista &vista)
{
	QList<Trazo> salida;
	const double gx = 5.0 / 1920, gy = 5.0 / 1080;
	const auto marco = [&](const QRectF &r, const QColor &color, double grueso) {
		const double x = gx * grueso, y = gy * grueso;
		salida.append({{r.left(), r.top(), r.width(), y}, color});
		salida.append({{r.left(), r.bottom() - y, r.width(), y}, color});
		salida.append({{r.left(), r.top(), x, r.height()}, color});
		salida.append({{r.right() - x, r.top(), x, r.height()}, color});
	};
	for (const Seguimiento::Persona &p : vista.personas)
		if (p.id != vista.elegida)
			marco(p.caja, QColor(0xc9, 0xcb, 0xd0), 0.6);
	for (const Seguimiento::Persona &p : vista.personas)
		if (p.id == vista.elegida)
			marco(p.caja, vista.siguiendo ? QColor(0x5f, 0xc0, 0x8a) : QColor(0xef, 0xf0, 0xf2), 1.2);
	for (const double lado : {-1.0, 1.0})
		for (double y = 0; y < 1; y += 56.0 / 1080)
			salida.append({{0.5 + lado * vista.mediaZona - gx / 2, y, gx, std::min(30.0 / 1080, 1 - y)},
						   QColor(0x6d, 0xb3, 0xf2)});
	return salida;
}

} // namespace

void dibujarSeguimiento(const Seguimiento::Vista &vista)
{
	gs_effect_t *solido = obs_get_base_effect(OBS_EFFECT_SOLID);
	gs_eparam_t *color = gs_effect_get_param_by_name(solido, "color");
	for (const Trazo &t : trazos(vista)) {
		vec4 c;
		vec4_set(&c, t.color.redF(), t.color.greenF(), t.color.blueF(), 1);
		gs_effect_set_vec4(color, &c);
		while (gs_effect_loop(solido, "Solid")) {
			gs_matrix_push();
			gs_matrix_translate3f(float(t.rect.x() * 1920), float(t.rect.y() * 1080), 0);
			gs_draw_sprite(nullptr, 0, uint32_t(std::max(1.0, t.rect.width() * 1920)),
						   uint32_t(std::max(1.0, t.rect.height() * 1080)));
			gs_matrix_pop();
		}
	}
}

void pintarSeguimiento(QPainter &pintor, const QRectF &imagen, const Seguimiento::Vista &vista)
{
	for (const Trazo &t : trazos(vista))
		pintor.fillRect(QRectF(imagen.x() + t.rect.x() * imagen.width(), imagen.y() + t.rect.y() * imagen.height(),
							   t.rect.width() * imagen.width(), t.rect.height() * imagen.height()),
						t.color);
}

std::optional<QPointF> puntoDeImagen(const QPointF &clic, const QSizeF &pantalla)
{
	// Como «Pantalla»: 16:9 centrada, sin deformar.
	const double escala = std::min(pantalla.width() / 1920, pantalla.height() / 1080);
	if (escala <= 0)
		return std::nullopt;
	const double w = 1920 * escala, h = 1080 * escala;
	const QPointF p((clic.x() - (pantalla.width() - w) / 2) / w, (clic.y() - (pantalla.height() - h) / 2) / h);
	if (p.x() < 0 || p.x() > 1 || p.y() < 0 || p.y() > 1)
		return std::nullopt;
	return p;
}
