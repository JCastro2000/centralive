#include "camara_pagina.h"

#include "estilo.h"
#include "mando_control.h"
#include "monitor.h"
#include "ventana.h"

#include <graphics/graphics.h>

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QWheelEvent>

using namespace Qt::StringLiterals;

namespace {

QFrame *bloque(QVBoxLayout *en, const QString &titulo, QVBoxLayout **dentro)
{
	auto *f = new QFrame;
	f->setObjectName(u"panel"_s);
	auto *v = new QVBoxLayout(f);
	v->setContentsMargins(12, 8, 12, 8);
	v->setSpacing(6);
	auto *t = new QLabel(titulo);
	t->setObjectName(u"titulo"_s);
	v->addWidget(t);
	en->addWidget(f);
	*dentro = v;
	return f;
}

QString nombreDe(const QJsonObject &posiciones, int memoria)
{
	return posiciones.value(QString::number(memoria)).toString();
}

} // namespace

PaginaCamara::PaginaCamara(Ventana &ventana, ControlPtz &control) : ventana_(ventana), control_(control)
{
	setObjectName(u"paginaCamara"_s);
	setAttribute(Qt::WA_StyledBackground);
	setFocusPolicy(Qt::StrongFocus);
	auto *todo = new QVBoxLayout(this);
	todo->setContentsMargins(0, 0, 0, 0);
	todo->setSpacing(0);

	auto *barra = new QFrame;
	barra->setObjectName(u"barra"_s);
	barra->setFixedHeight(54);
	auto *fila = new QHBoxLayout(barra);
	fila->setContentsMargins(16, 0, 16, 0);
	fila->setSpacing(10);
	auto *volver = Estilo::boton(u"Volver"_s);
	volver->setObjectName(u"ptzVolver"_s);
	connect(volver, &QPushButton::clicked, this, [this] { ventana_.cerrarCamara(); });
	fila->addWidget(volver);
	auto *titulo = new QLabel(u"Cámara PTZ"_s);
	titulo->setObjectName(u"titulo"_s);
	fila->addSpacing(6);
	fila->addWidget(titulo);
	fila->addSpacing(6);
	punto_ = new QLabel(u"●"_s);
	estado_ = new QLabel;
	estado_->setObjectName(u"ptzEstado"_s);
	fila->addWidget(punto_);
	fila->addWidget(estado_);
	fila->addSpacing(12);
	aviso_ = new QLabel;
	aviso_->setObjectName(u"ptzAviso"_s);
	aviso_->setStyleSheet(u"color: #ffb454; font-weight: 600;"_s);
	aviso_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	fila->addWidget(aviso_, 1);
	alternar_ = Estilo::boton(u"General / PTZ"_s, "claro",
							  u"Cambia en la transmisión entre la cámara general y la PTZ, para hacer los "
							  "movimientos grandes sin que se vean"_s);
	alternar_->setObjectName(u"ptzAlternar"_s);
	alternar_->setMinimumWidth(150);
	connect(alternar_, &QPushButton::clicked, this, [this] { control_.alternar(); });
	fila->addWidget(alternar_);
	auto *buscarBoton = Estilo::boton(u"Buscar cámara"_s, "", u"Preguntar en la red local qué cámaras responden"_s);
	buscarBoton->setObjectName(u"ptzBuscar"_s);
	connect(buscarBoton, &QPushButton::clicked, this, [this] { buscar(); });
	fila->addWidget(buscarBoton);
	auto *ajustesBoton = Estilo::boton(u"Ajustes de la cámara"_s);
	ajustesBoton->setObjectName(u"ptzAjustes"_s);
	connect(ajustesBoton, &QPushButton::clicked, this, [this] { ajustes(); });
	fila->addWidget(ajustesBoton);
	auto *detener = Estilo::boton(u"Detener cámara"_s, "rojo");
	detener->setObjectName(u"ptzDetener"_s);
	connect(detener, &QPushButton::pressed, this, [this] { control_.detener(); });
	fila->addWidget(detener);
	todo->addWidget(barra);

	auto *cuerpo = new QHBoxLayout;
	cuerpo->setContentsMargins(12, 12, 12, 12);
	cuerpo->setSpacing(12);
	todo->addLayout(cuerpo, 1);

	auto *izquierda = new QVBoxLayout;
	imagen_ = new QStackedWidget;
	auto *sinImagen = new QLabel(u"Elige en «Ajustes de la cámara» qué entrada es la cámara PTZ."_s);
	sinImagen->setAlignment(Qt::AlignCenter);
	sinImagen->setProperty("tenue", true);
	imagen_->addWidget(sinImagen);
	pantalla_ = new Pantalla([this] { dibujar(); });
	pantalla_->setObjectName(u"ptzImagen"_s);
	pantalla_->ponerFondo(0xFF1C1817);
	imagen_->addWidget(pantalla_);
	sinImagen->installEventFilter(this);
	pantalla_->installEventFilter(this);
	izquierda->addWidget(imagen_, 1);
	auto *pista = new QLabel(u"Haz clic en una persona para seguirla. Mientras esté entre las líneas azules, la "
							 "cámara no se mueve. Flechas del teclado para girar, rueda sobre la imagen para el zoom."_s);
	pista->setProperty("tenue", true);
	pista->setWordWrap(true);
	izquierda->addWidget(pista);
	cuerpo->addLayout(izquierda, 1);

	auto *derecha = new QWidget;
	auto *columna = new QVBoxLayout(derecha);
	columna->setContentsMargins(0, 0, 0, 0);
	columna->setSpacing(8);

	seguimiento_ = new PanelSeguimiento(control_.seguidorDeLaPagina());
	seguimiento_->alCambiarAjustes = [this](const Seguimiento::Ajustes &a) { control_.guardarAjustesDeSeguimiento(a); };
	seguimiento_->alPedir = [this](bool seguir) { control_.seguimiento(seguir); };
	seguimiento_->posiciones = [this] {
		QList<std::pair<int, QString>> lista;
		const QJsonObject &hay = ventana_.configuracion().ptzPosiciones;
		for (int memoria = 0; memoria < Visca::memorias; ++memoria)
			if (const QString nombre = nombreDe(hay, memoria); !nombre.isEmpty())
				lista.append({memoria, nombre});
		return lista;
	};
	columna->addWidget(seguimiento_);

	QVBoxLayout *en = nullptr;
	bloque(columna, u"Posiciones"_s, &en);
	posiciones_ = new QGridLayout;
	posiciones_->setSpacing(8);
	en->addLayout(posiciones_);
	guardar_ = Estilo::boton(u"Guardar esta"_s, "", u"Guardar lo que se ve ahora como una posición"_s);
	guardar_->setObjectName(u"ptzGuardar"_s);
	connect(guardar_, &QPushButton::clicked, this, [this] { guardarEsta(); });
	en->addWidget(guardar_);
	nota_ = new QLabel;
	nota_->setProperty("tenue", true);
	nota_->setWordWrap(true);
	en->addWidget(nota_);

	bloque(columna, u"Mover a mano"_s, &en);
	auto *flechas = new QGridLayout;
	flechas->setSpacing(8);
	const struct {
		Direccion cual;
		const char16_t *texto;
		const char16_t *nombre;
		int fila, columna, ancho;
	} mandos[] = {{Izquierda, u"←", u"ptzIzquierda", 0, 0, 1}, {Arriba, u"↑", u"ptzArriba", 0, 1, 1},
				  {Abajo, u"↓", u"ptzAbajo", 0, 2, 1},         {Derecha, u"→", u"ptzDerecha", 0, 3, 1},
				  {Alejar, u"Alejar", u"ptzAlejar", 1, 0, 2},  {Acercar, u"Acercar", u"ptzAcercar", 1, 2, 2}};
	for (const auto &m : mandos) {
		auto *b = Estilo::boton(QString::fromUtf16(m.texto));
		b->setObjectName(QString::fromUtf16(m.nombre));
		b->setMinimumHeight(38);
		connect(b, &QPushButton::pressed, this, [this, cual = m.cual] {
			boton_[cual] = true;
			movimiento();
		});
		connect(b, &QPushButton::released, this, [this, cual = m.cual] {
			boton_[cual] = false;
			movimiento();
		});
		botones_[m.cual] = b;
		flechas->addWidget(b, m.fila, m.columna, 1, m.ancho);
	}
	en->addLayout(flechas);
	auto *velocidad = new QHBoxLayout;
	velocidad->setSpacing(10);
	velocidad->addWidget(new QLabel(u"Velocidad"_s));
	velocidad_ = new QSlider(Qt::Horizontal);
	velocidad_->setObjectName(u"ptzVelocidad"_s);
	velocidad_->setRange(1, Visca::velocidadPanMaxima);
	velocidad_->setFocusPolicy(Qt::NoFocus);
	connect(velocidad_, &QSlider::valueChanged, this, [this](int v) {
		movimiento();
		if (!velocidad_->isSliderDown())
			guardarConfiguracion([v](Configuracion &c) { c.ptzVelocidad = v; });
	});
	connect(velocidad_, &QSlider::sliderReleased, this, [this] {
		guardarConfiguracion([this](Configuracion &c) { c.ptzVelocidad = velocidad_->value(); });
	});
	velocidad->addWidget(velocidad_, 1);
	en->addLayout(velocidad);
	mandoTexto_ = new QLabel;
	mandoTexto_->setObjectName(u"ptzMando"_s);
	mandoTexto_->setProperty("tenue", true);
	mandoTexto_->setWordWrap(true);
	en->addWidget(mandoTexto_);
	columna->addStretch();

	auto *rodillo = new QScrollArea;
	rodillo->setWidget(derecha);
	rodillo->setWidgetResizable(true);
	rodillo->setFixedWidth(400);
	rodillo->setFocusPolicy(Qt::NoFocus);
	rodillo->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	cuerpo->addWidget(rodillo);

	ruedaFin_.setSingleShot(true);
	ruedaFin_.setInterval(ruedaMs);
	connect(&ruedaFin_, &QTimer::timeout, this, [this] {
		rueda_ = 0;
		movimiento();
	});
	reloj_.setInterval(200);
	connect(&reloj_, &QTimer::timeout, this, [this] { actualizar(); });
	control_.alCortar = [this] {
		boton_ = {};
		tecla_ = {};
		rueda_ = 0;
		for (QPushButton *b : botones_)
			b->setDown(false);
	};
}

PaginaCamara::~PaginaCamara()
{
	control_.alCortar = nullptr;
	pantalla_->soltar();
	ponerFuente(nullptr);
}

void PaginaCamara::soltar()
{
	control_.alCortar();
	control_.mover({});
}

void PaginaCamara::avisar(const QString &texto)
{
	aviso_->setText(texto);
	aviso_->setToolTip(texto);
}

void PaginaCamara::movimiento()
{
	const auto pide = [this](Direccion d) { return boton_[d] || tecla_[d]; };
	Visca::Movimiento m;
	m.pan = int(pide(Derecha)) - int(pide(Izquierda));
	m.tilt = int(pide(Arriba)) - int(pide(Abajo));
	m.zoom = std::clamp(int(pide(Acercar)) - int(pide(Alejar)) + rueda_, -1, 1);
	m.velPan = velocidad_->value();
	// El vertical admite menos.
	m.velTilt = std::max(1, m.velPan * Visca::velocidadTiltMaxima / Visca::velocidadPanMaxima);
	control_.mover(m);
}

bool PaginaCamara::tecla(int key, bool abajo)
{
	const int d = key == Qt::Key_Left    ? Izquierda
				  : key == Qt::Key_Right ? Derecha
				  : key == Qt::Key_Up    ? Arriba
				  : key == Qt::Key_Down  ? Abajo
										 : -1;
	if (d < 0)
		return false;
	tecla_[d] = abajo;
	movimiento();
	return true;
}

void PaginaCamara::keyPressEvent(QKeyEvent *evento)
{
	const bool sola = !(evento->modifiers() & ~Qt::KeypadModifier);
	if (sola && evento->isAutoRepeat() && evento->key() >= Qt::Key_Left && evento->key() <= Qt::Key_Down)
		return;
	if (!sola || !tecla(evento->key(), true))
		QWidget::keyPressEvent(evento);
}

void PaginaCamara::keyReleaseEvent(QKeyEvent *evento)
{
	if (evento->isAutoRepeat() || !tecla(evento->key(), false))
		QWidget::keyReleaseEvent(evento);
}

void PaginaCamara::focusOutEvent(QFocusEvent *evento)
{
	// Un menú o un diálogo se quedarían con la tecla que se suelta.
	if (std::ranges::any_of(tecla_, [](bool b) { return b; }))
		soltar();
	QWidget::focusOutEvent(evento);
}

void PaginaCamara::showEvent(QShowEvent *evento)
{
	QWidget::showEvent(evento);
	aviso_->clear();
	reloj_.start();
	control_.seguidorDeLaPagina().verPagina(true);
	actualizar();
}

void PaginaCamara::hideEvent(QHideEvent *evento)
{
	soltar();
	reloj_.stop();
	control_.seguidorDeLaPagina().verPagina(false);
	ponerFuente(nullptr);
	QWidget::hideEvent(evento);
}

bool PaginaCamara::eventFilter(QObject *objeto, QEvent *evento)
{
	if (objeto == pantalla_ && evento->type() == QEvent::MouseButtonPress) {
		const auto *raton = static_cast<QMouseEvent *>(evento);
		if (raton->button() == Qt::LeftButton)
			if (const auto punto = puntoDeImagen(raton->position(), pantalla_->size()))
				control_.seguirEn(*punto);
	}
	if (evento->type() == QEvent::Wheel) {
		const int giro = static_cast<QWheelEvent *>(evento)->angleDelta().y();
		if (giro) {
			rueda_ = giro > 0 ? 1 : -1;
			ruedaFin_.start();
			movimiento();
		}
		return true;
	}
	return QWidget::eventFilter(objeto, evento);
}

void PaginaCamara::ponerFuente(obs_source_t *fuente)
{
	if (fuente == fuente_) {
		obs_source_release(fuente);
		return;
	}
	if (fuente)
		obs_source_inc_showing(fuente);
	obs_source_t *antes;
	{
		QMutexLocker bloqueo(&mutex_);
		antes = std::exchange(fuente_, fuente);
	}
	if (antes) {
		obs_source_dec_showing(antes);
		obs_source_release(antes);
	}
}

void PaginaCamara::dibujar()
{
	QMutexLocker bloqueo(&mutex_);
	if (!fuente_)
		return;
	const float w = float(obs_source_get_width(fuente_)), h = float(obs_source_get_height(fuente_));
	if (w <= 0 || h <= 0)
		return;
	const float escala = std::min(1920 / w, 1080 / h);
	gs_matrix_push();
	gs_matrix_translate3f((1920 - w * escala) / 2, (1080 - h * escala) / 2, 0);
	gs_matrix_scale3f(escala, escala, 1);
	obs_source_video_render(fuente_);
	gs_matrix_pop();
	// Solo aquí: las salidas, la grabación y las miniaturas no lo llevan.
	dibujarSeguimiento(control_.seguidorDeLaPagina().seguidor().vista());
}

void PaginaCamara::actualizar()
{
	const QUuid ptz = ventana_.proyecto().camaraPtz();
	const bool hay = ventana_.proyecto().buscar(ptz) != nullptr;
	imagen_->setCurrentIndex(hay ? 1 : 0);
	if (isVisible())
		ponerFuente(hay ? ventana_.motor().fuenteDe(ptz) : nullptr);

	estado_->setText(control_.textoEstado());
	alternar_->setText(control_.generalAlAire() ? u"Volver a la PTZ"_s : u"Poner la general"_s);
	const QString mando = ventana_.mando() ? ventana_.mando()->texto() : QString();
	mandoTexto_->setText(u"Control de juego: "_s + mando);
	mandoTexto_->setVisible(!mando.isEmpty());
	const ConexionEstado estado = control_.configurada() ? control_.estado() : ConexionEstado::SinConfigurar;
	const char *color = estado == ConexionEstado::Conectada    ? "#5fc08a"
						: estado == ConexionEstado::NoResponde ? "#ff5c66"
						: estado == ConexionEstado::SinContestar ? "#ffb454"
																 : "#8a8d94";
	punto_->setStyleSheet(u"color: %1;"_s.arg(QLatin1StringView(color)));

	const Configuracion &c = ventana_.configuracion();
	if (!velocidad_->isSliderDown() && velocidad_->value() != c.ptzVelocidad) {
		const QSignalBlocker bloqueo(velocidad_);
		velocidad_->setValue(c.ptzVelocidad);
	}
	if (pintadas_ != c.ptzPosiciones || (c.ptzPosiciones.isEmpty() && !posiciones_->count()))
		rehacerPosiciones();
	const bool puede = control_.configurada();
	for (QPushButton *b : botones_)
		b->setEnabled(puede);
	guardar_->setEnabled(puede);
	for (auto it = c.ptzPosiciones.constBegin(); it != c.ptzPosiciones.constEnd(); ++it)
		if (auto *b = findChild<QPushButton *>(u"ptzPosicion_"_s + it.key())) {
			b->setEnabled(puede);
			Estilo::marcar(b, "clase", it.key().toInt() == control_.ultima() ? u"claro"_s : u""_s);
		}
	nota_->setText(c.ptzWebcam && ventana_.proyecto().buscar(ventana_.proyecto().camaraGeneral())
					   ? u"Si la PTZ está al aire, al cambiar de posición se muestra la cámara general hasta que llega."_s
					   : u"Al cambiar de posición no se cambia lo que está al aire."_s);
}

void PaginaCamara::rehacerPosiciones()
{
	while (QLayoutItem *item = posiciones_->takeAt(0)) {
		if (QWidget *w = item->widget()) {
			w->setObjectName({});
			w->hide();
			w->deleteLater();
		}
		delete item;
	}
	const Configuracion &c = ventana_.configuracion();
	pintadas_ = c.ptzPosiciones;
	int n = 0;
	for (int memoria = 0; memoria < Visca::memorias; ++memoria) {
		const QString nombre = nombreDe(pintadas_, memoria);
		if (nombre.isEmpty())
			continue;
		auto *celda = new QWidget;
		auto *fila = new QHBoxLayout(celda);
		fila->setContentsMargins(0, 0, 0, 0);
		fila->setSpacing(1);
		auto *ir = Estilo::boton(QString(nombre).replace(u'&', u"&&"_s), "", nombre);
		ir->setObjectName(u"ptzPosicion_%1"_s.arg(memoria));
		ir->setMinimumWidth(0);
		ir->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
		connect(ir, &QPushButton::clicked, this, [this, memoria] { control_.ir(memoria); });
		auto *mas = Estilo::botonIcono(Estilo::Icono::mas, u"Reemplazar, renombrar o borrar"_s);
		mas->setObjectName(u"ptzEditar_%1"_s.arg(memoria));
		connect(mas, &QPushButton::clicked, this, [this, memoria, mas] { menuPosicion(memoria, mas); });
		fila->addWidget(ir, 1);
		fila->addWidget(mas);
		posiciones_->addWidget(celda, n / 2, n % 2);
		++n;
	}
	if (!n) {
		auto *vacio = new QLabel(u"Todavía no hay posiciones guardadas."_s);
		vacio->setProperty("tenue", true);
		posiciones_->addWidget(vacio, 0, 0);
	}
	posiciones_->setColumnStretch(0, 1);
	posiciones_->setColumnStretch(1, 1);
}

void PaginaCamara::guardarConfiguracion(const std::function<void(Configuracion &)> &cambiar)
{
	Configuracion c = ventana_.configuracion();
	cambiar(c);
	if (c == ventana_.configuracion())
		return;
	if (const QString motivo = ventana_.aplicarConfiguracion(c, std::nullopt); !motivo.isEmpty())
		avisar(motivo);
	actualizar();
}

void PaginaCamara::menuPosicion(int memoria, QWidget *boton)
{
	auto *menu = new QMenu(this);
	menu->setObjectName(u"menuPosicion"_s);
	connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
	const auto accion = [this, menu](const QString &texto, std::function<void()> hacer) {
		connect(menu->addAction(texto), &QAction::triggered, this, std::move(hacer), Qt::QueuedConnection);
	};
	const QString nombre = nombreDe(ventana_.configuracion().ptzPosiciones, memoria);
	accion(u"Reemplazar con la vista actual"_s, [this, memoria, nombre] {
		if (control_.configurada() &&
			ventana_.dialogos.confirmar(this, u"Reemplazar posición"_s,
										u"«%1» pasará a ser lo que la cámara ve ahora."_s.arg(nombre),
										u"Reemplazar"_s))
			guardarEn(memoria, nombre);
	});
	accion(u"Cambiar nombre…"_s, [this, memoria, nombre] {
		const QString nuevo = ventana_.dialogos.texto(this, u"Nombre de la posición"_s, nombre, false).trimmed();
		if (!nuevo.isEmpty())
			guardarConfiguracion([&](Configuracion &c) { c.ptzPosiciones[QString::number(memoria)] = nuevo; });
	});
	accion(u"Borrar…"_s, [this, memoria, nombre] {
		if (ventana_.dialogos.confirmar(this, u"Borrar posición"_s, u"¿Borrar «%1»?"_s.arg(nombre), u"Borrar"_s))
			guardarConfiguracion([&](Configuracion &c) { c.ptzPosiciones.remove(QString::number(memoria)); });
	});
	menu->popup(boton->mapToGlobal(QPoint(0, boton->height())));
}

void PaginaCamara::guardarEsta()
{
	const QJsonObject &hay = ventana_.configuracion().ptzPosiciones;
	int libre = 0;
	while (libre < Visca::memorias && !nombreDe(hay, libre).isEmpty())
		++libre;
	if (libre == Visca::memorias) {
		avisar(u"Ya hay %1 posiciones: borra o reemplaza una."_s.arg(Visca::memorias));
		return;
	}
	const QString nombre = ventana_.dialogos.texto(this, u"Nombre de la posición"_s, {}, false).trimmed();
	if (!nombre.isEmpty())
		guardarEn(libre, nombre);
}

void PaginaCamara::guardarEn(int memoria, const QString &nombre)
{
	// A medio camino se guardaría un sitio cualquiera.
	if (control_.viajando()) {
		avisar(u"Espera a que la cámara llegue para guardar."_s);
		return;
	}
	avisar(u"Guardando «%1»…"_s.arg(nombre));
	control_.guardar(memoria, [this, memoria, nombre](ResultadoPtz r) {
		if (r == ResultadoPtz::Cancelado) {
			avisar(u"No se guardó «%1»."_s.arg(nombre));
			return;
		}
		if (r == ResultadoPtz::Error) {
			avisar(u"La cámara no pudo guardar «%1»."_s.arg(nombre));
			return;
		}
		guardarConfiguracion([&](Configuracion &c) { c.ptzPosiciones[QString::number(memoria)] = nombre; });
		avisar(r == ResultadoPtz::PorRespuesta
				   ? u"«%1» guardada."_s.arg(nombre)
				   : u"«%1» enviada, pero la cámara no lo confirmó: compruébala."_s.arg(nombre));
	});
}

void PaginaCamara::ajustes()
{
	soltar();
	QDialog d(this);
	d.setObjectName(u"ajustesCamara"_s);
	d.setWindowTitle(u"Ajustes de la cámara"_s);
	d.setMinimumWidth(520);
	auto *en = new QVBoxLayout(&d);
	auto *f = new QFormLayout;
	en->addLayout(f);
	const Proyecto &p = ventana_.proyecto();
	const Configuracion &c = ventana_.configuracion();
	const auto entradas = [&p](const char *nombre, const QUuid &actual) {
		auto *combo = new QComboBox;
		combo->setObjectName(QString::fromLatin1(nombre));
		combo->addItem(u"Ninguna"_s, QUuid());
		for (const Entrada &e : p.entradas())
			if (!soloAudio(e.contenido) && e.contenido.tipo != TipoContenido::Composicion)
				combo->addItem(e.nombre, e.id);
		combo->setCurrentIndex(std::max(0, combo->findData(actual)));
		return combo;
	};
	auto *ptz = entradas("ajustePtzEntrada", p.camaraPtz());
	auto *general = entradas("ajustePtzGeneral", p.camaraGeneral());
	f->addRow(u"Imagen de la PTZ"_s, ptz);
	f->addRow(u"Cámara general (webcam)"_s, general);
	auto *ip = new QLineEdit(c.ptzIp);
	ip->setObjectName(u"ajustePtzIp"_s);
	ip->setPlaceholderText(u"Por ejemplo 192.168.1.50; vacía: sin cámara"_s);
	f->addRow(u"Dirección IP"_s, ip);
	auto *tipo = new QComboBox;
	tipo->setObjectName(u"ajustePtzTipo"_s);
	tipo->addItem(u"VISCA por UDP, sin cabecera"_s, u"udp"_s);
	tipo->addItem(u"VISCA sobre IP (con cabecera)"_s, u"visca-ip"_s);
	tipo->addItem(u"VISCA por TCP"_s, u"tcp"_s);
	tipo->setCurrentIndex(std::max(0, tipo->findData(c.ptzTipo)));
	f->addRow(u"Conexión"_s, tipo);
	auto *puerto = new QSpinBox;
	puerto->setObjectName(u"ajustePtzPuerto"_s);
	puerto->setRange(1, 65535);
	puerto->setValue(c.ptzPuerto);
	f->addRow(u"Puerto"_s, puerto);
	// Al cambiar de tipo, el puerto de fábrica, si no se había tocado.
	connect(tipo, &QComboBox::currentIndexChanged, &d, [tipo, puerto, antes = enlaceDe(c.ptzTipo)]() mutable {
		const EnlacePtz ahora = enlaceDe(tipo->currentData().toString());
		if (puerto->value() == puertoDeFabrica(antes))
			puerto->setValue(puertoDeFabrica(ahora));
		antes = ahora;
	});
	auto *webcam = new QCheckBox(u"Mostrar la cámara general mientras cambia de posición"_s);
	webcam->setObjectName(u"ajustePtzWebcam"_s);
	webcam->setChecked(c.ptzWebcam);
	f->addRow(webcam);
	auto *espera = new QSpinBox;
	espera->setObjectName(u"ajustePtzEspera"_s);
	espera->setRange(1, 60);
	espera->setSuffix(u" s"_s);
	espera->setValue(c.ptzEsperaS);
	f->addRow(u"Si la cámara no avisa, darla por llegada a los"_s, espera);
	const auto transicion = [](const char *nombre, const QString &actual) {
		auto *combo = new QComboBox;
		combo->setObjectName(QString::fromLatin1(nombre));
		combo->addItem(u"Corte"_s, u"corte"_s);
		combo->addItem(u"Fundido"_s, u"fundido"_s);
		combo->setCurrentIndex(std::max(0, combo->findData(actual)));
		return combo;
	};
	auto *aGeneral = transicion("ajusteAlternarGeneral", c.ptzAlternarGeneral);
	auto *aPtz = transicion("ajusteAlternarPtz", c.ptzAlternarPtz);
	f->addRow(u"Botón «General / PTZ»: al poner la general"_s, aGeneral);
	f->addRow(u"Al volver a la PTZ"_s, aPtz);
	auto *nota = new QLabel(u"Los atajos de las posiciones y de «Detener cámara» se ponen en Configuración, Atajos de teclado."_s);
	nota->setProperty("tenue", true);
	nota->setWordWrap(true);
	en->addWidget(nota);
	auto *error = new QLabel;
	error->setObjectName(u"ajustePtzError"_s);
	error->setStyleSheet(u"color: #ff7b85;"_s);
	en->addWidget(error);
	auto *botones = new QDialogButtonBox;
	botones->addButton(u"Aceptar"_s, QDialogButtonBox::AcceptRole);
	botones->addButton(u"Cancelar"_s, QDialogButtonBox::RejectRole);
	en->addWidget(botones);
	connect(botones, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	connect(botones, &QDialogButtonBox::accepted, &d, [&] {
		const QString direccion = ip->text().trimmed();
		if (!direccion.isEmpty() && !DestinoPtz{direccion, quint16(puerto->value())}.valido()) {
			error->setText(u"Esa dirección IP no vale."_s);
			return;
		}
		d.accept();
	});
	if (d.exec() != QDialog::Accepted)
		return;
	ventana_.ponerCamaras(ptz->currentData().toUuid(), general->currentData().toUuid());
	guardarConfiguracion([&](Configuracion &nueva) {
		nueva.ptzIp = ip->text().trimmed();
		nueva.ptzTipo = tipo->currentData().toString();
		nueva.ptzPuerto = puerto->value();
		nueva.ptzWebcam = webcam->isChecked();
		nueva.ptzEsperaS = espera->value();
		nueva.ptzAlternarGeneral = aGeneral->currentData().toString();
		nueva.ptzAlternarPtz = aPtz->currentData().toString();
	});
	actualizar();
}

std::optional<DestinoPtz> elegirCamaraDeRed(QWidget *padre, const QList<DestinoPtz> &direcciones)
{
	QDialog d(padre);
	d.setObjectName(u"buscarCamara"_s);
	d.setWindowTitle(u"Buscar cámara"_s);
	d.setMinimumWidth(480);
	auto *en = new QVBoxLayout(&d);
	auto *texto = new QLabel(u"Preguntando en la red local…"_s);
	texto->setObjectName(u"ptzBusqueda"_s);
	texto->setWordWrap(true);
	en->addWidget(texto);
	auto *lista = new QListWidget;
	lista->setObjectName(u"ptzEncontradas"_s);
	en->addWidget(lista);
	auto *botones = new QDialogButtonBox;
	QPushButton *usar = botones->addButton(u"Usar esta"_s, QDialogButtonBox::AcceptRole);
	usar->setObjectName(u"ptzUsar"_s);
	usar->setEnabled(false);
	botones->addButton(u"Cerrar"_s, QDialogButtonBox::RejectRole);
	en->addWidget(botones);
	QObject::connect(botones, &QDialogButtonBox::accepted, &d, &QDialog::accept);
	QObject::connect(botones, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	QObject::connect(lista, &QListWidget::currentRowChanged, &d, [usar](int fila) { usar->setEnabled(fila >= 0); });

	const BuscadorPtz buscador(direcciones);
	QList<DestinoPtz> vistas;
	QTimer cada;
	QObject::connect(&cada, &QTimer::timeout, &d, [&] {
		const bool fin = buscador.terminado();
		for (const DestinoPtz &c : buscador.encontradas()) {
			if (vistas.contains(c))
				continue;
			vistas.append(c);
			lista->addItem(u"%1, puerto %2 (%3)"_s.arg(c.ip).arg(c.puerto).arg(
				c.tipo == EnlacePtz::ViscaIp ? u"VISCA sobre IP"_s : u"VISCA por UDP"_s));
			if (lista->currentRow() < 0)
				lista->setCurrentRow(0);
		}
		if (!fin)
			return;
		cada.stop();
		texto->setText(vistas.isEmpty()
						   ? u"No respondió ninguna. No todas las cámaras contestan a la búsqueda: escribe su IP a mano."_s
						   : u"Cámaras que respondieron:"_s);
	});
	cada.start(100);
	if (d.exec() != QDialog::Accepted || lista->currentRow() < 0)
		return std::nullopt;
	return vistas.at(lista->currentRow());
}

void PaginaCamara::buscar()
{
	soltar();
	const auto encontrada = elegirCamaraDeRed(this, ventana_.dialogos.direccionesCamara());
	if (!encontrada)
		return;
	const DestinoPtz elegida = *encontrada;
	guardarConfiguracion([&](Configuracion &c) {
		c.ptzIp = elegida.ip;
		c.ptzPuerto = elegida.puerto;
		c.ptzTipo = nombreDeEnlace(elegida.tipo);
	});
}
