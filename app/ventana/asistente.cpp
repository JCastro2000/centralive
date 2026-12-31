#include "asistente.h"
#include "mando_control.h"

#include "audio.h"
#include "camara_pagina.h"
#include "estilo.h"
#include "mezclador.h"
#include "monitor.h"
#include "ventana.h"

#include <graphics/graphics.h>

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QVBoxLayout>

#include <cmath>

using namespace Qt::StringLiterals;

namespace {

constexpr const char *titulos[] = {"Cámaras", "Pantalla de la sala", "Mesa de sonido", "YouTube", "Listo"};

QLabel *texto(const QString &que, bool tenue = false)
{
	auto *l = new QLabel(que);
	l->setWordWrap(true);
	if (tenue)
		l->setProperty("tenue", true);
	return l;
}

QWidget *pagina(QVBoxLayout *&en, const QString &titulo, const QString &explicacion)
{
	auto *area = new QScrollArea;
	area->setWidgetResizable(true);
	area->setFrameShape(QFrame::NoFrame);
	auto *dentro = new QWidget;
	en = new QVBoxLayout(dentro);
	en->setContentsMargins(20, 8, 20, 8);
	en->setSpacing(10);
	auto *t = new QLabel(titulo);
	t->setStyleSheet(u"font-size: 22px; font-weight: 700;"_s);
	en->addWidget(t);
	en->addWidget(texto(explicacion, true));
	area->setWidget(dentro);
	return area;
}

QFrame *panel(QVBoxLayout *&en, const QString &titulo)
{
	auto *f = new QFrame;
	f->setObjectName(u"panel"_s);
	en = new QVBoxLayout(f);
	en->setContentsMargins(16, 12, 16, 12);
	en->setSpacing(8);
	auto *t = new QLabel(titulo);
	t->setStyleSheet(u"font-weight: 700; font-size: 15px;"_s);
	en->addWidget(t);
	return f;
}

QComboBox *lista(const QString &nombre, const QList<Motor::Camara> &aparatos, const QString &primero, QString &destino)
{
	auto *c = new QComboBox;
	c->setObjectName(nombre);
	c->addItem(primero, QString());
	for (const Motor::Camara &a : aparatos)
		c->addItem(a.nombre, a.id);
	if (!destino.isEmpty() && c->findData(destino) < 0)
		c->addItem(u"El elegido antes (no está conectado)"_s, destino);
	c->setCurrentIndex(std::max(0, c->findData(destino)));
	QObject::connect(c, &QComboBox::currentIndexChanged, c,
					 [c, &destino] { destino = c->currentData().toString(); });
	return c;
}

} // namespace

Asistente::Asistente(Ventana &ventana) : ventana_(ventana), motor_(ventana.motor())
{
	setObjectName(u"asistente"_s);
	const Proyecto &p = ventana_.proyecto();
	const Configuracion &c = ventana_.configuracion();
	if (const Entrada *mesa = p.buscar(p.mesa()))
		entradaMesa_ = mesa->contenido.dato;
	salidaMesa_ = c.salidaMesa;
	audifonos_ = c.escucha == u"default"_s ? QString() : c.escucha;
	// Un rol se nombra por el aparato de su entrada, si es una cámara del PC.
	const auto rol = [&p](const QUuid &id) {
		const Entrada *e = p.buscar(id);
		if (!e)
			return QString();
		return e->contenido.tipo == TipoContenido::Camara ? e->contenido.dato : e->id.toString();
	};
	ptz_ = ptzAntes_ = rol(p.camaraPtz());
	general_ = generalAntes_ = rol(p.camaraGeneral());
	ptzPuerto_ = c.ptzPuerto;
	ptzTipo_ = c.ptzTipo;
	for (const MonitorDelPc &m : ventana_.dialogos.monitores())
		monitores_.append({m.id, m.nombre, m.principal});
	// El recordado; si no hay, la primera que no sea la del operador.
	monitor_ = ventana_.sala().monitorRecordado();
	for (const Monitor &m : monitores_)
		if (monitor_.isEmpty() && !m.principal)
			monitor_ = m.id;
	abrirSala_ = ventana_.sala().monitorRecordado().isEmpty() || ventana_.sala().abrirAlIniciar();
	retornoTocado_ = ventana_.retornoActivo();
	retorno_ = retornoTocado_;
	retornoMonitor_ = ventana_.retorno().monitorRecordado();

	auto *todo = new QVBoxLayout(this);
	auto *cabecera = new QHBoxLayout;
	auto *titulo = new QLabel(u"Preparar este PC"_s);
	titulo->setObjectName(u"titulo"_s);
	cabecera->addWidget(titulo);
	cabecera->addWidget(texto(u"Se puede repetir desde Configuración"_s, true), 1);
	auto *salir = Estilo::boton(u"Salir y hacerlo después"_s);
	salir->setObjectName(u"salirAsistente"_s);
	connect(salir, &QPushButton::clicked, this, [this] {
		if (alCerrar)
			alCerrar();
	});
	cabecera->addWidget(salir);
	todo->addLayout(cabecera);

	auto *centro = new QHBoxLayout;
	auto *lateral = new QFrame;
	lateral->setObjectName(u"panel"_s);
	lateral->setFixedWidth(230);
	auto *enLateral = new QVBoxLayout(lateral);
	for (int i = 0; i < pasos; ++i) {
		auto *l = new QLabel;
		l->setFixedHeight(38);
		marcas_.append(l);
		enLateral->addWidget(l);
	}
	enLateral->addStretch();
	centro->addWidget(lateral);
	paginas_ = new QStackedWidget;
	paginas_->addWidget(armarCamaras());
	paginas_->addWidget(armarSala());
	paginas_->addWidget(armarMesa());
	paginas_->addWidget(armarYouTube());
	paginas_->addWidget(armarListo());
	centro->addWidget(paginas_, 1);
	todo->addLayout(centro, 1);

	auto *abajo = new QHBoxLayout;
	abajo->addSpacing(236);
	atras_ = Estilo::boton(u"Atrás"_s);
	atras_->setObjectName(u"atrasAsistente"_s);
	connect(atras_, &QPushButton::clicked, this, [this] { ir(Paso(paso_ - 1)); });
	abajo->addWidget(atras_);
	abajo->addStretch();
	omitir_ = Estilo::boton(u"Omitir este paso"_s);
	omitir_->setObjectName(u"omitirPaso"_s);
	connect(omitir_, &QPushButton::clicked, this, [this] {
		omitido_[paso_] = true;
		ir(Paso(paso_ + 1));
	});
	abajo->addWidget(omitir_);
	siguiente_ = Estilo::boton(u"Siguiente"_s, "claro");
	siguiente_->setObjectName(u"siguientePaso"_s);
	connect(siguiente_, &QPushButton::clicked, this, [this] {
		if (paso_ == Listo)
			return terminar();
		omitido_[paso_] = false;
		ir(Paso(paso_ + 1));
	});
	abajo->addWidget(siguiente_);
	todo->addLayout(abajo);

	finTono_.setSingleShot(true);
	connect(&finTono_, &QTimer::timeout, this, [this] { tono_.reset(); });
	connect(&reloj_, &QTimer::timeout, this, [this] { atender(); });
	reloj_.start(100);
	ir(Camaras);
}

Asistente::~Asistente()
{
	cerrarCamaras();
	cerrarMicrofono();
}

void Asistente::ir(Paso paso)
{
	if (paso < Camaras || paso >= pasos)
		return;
	// Lo del paso anterior se suelta.
	cerrarCamaras();
	cerrarMicrofono();
	tono_.reset();
	paso_ = paso;
	visto_[paso] = true;
	paginas_->setCurrentIndex(paso);
	if (paso == Camaras)
		llenarCamaras();
	else if (paso == Mesa)
		abrirMicrofono();
	else if (paso == Listo)
		escribirResumen();
	for (int i = 0; i < pasos; ++i) {
		const bool hecho = i != paso && visto_[i] && !omitido_[i];
		marcas_[i]->setText(u"  %1   %2"_s.arg(hecho ? u"✓"_s : QString::number(i + 1),
											  QString::fromUtf8(titulos[i])));
		marcas_[i]->setStyleSheet(i == paso ? u"background: #f0f1f3; color: #17181c; border-radius: 6px; font-weight: 700;"_s
											: hecho ? u"color: #3fb96a; font-weight: 700;"_s : u"font-weight: 700;"_s);
	}
	atras_->setEnabled(paso != Camaras);
	omitir_->setVisible(paso != Listo);
	siguiente_->setText(paso == Listo ? u"Terminar"_s : u"Siguiente"_s);
}

// ---- Cámaras ------------------------------------------------------------------

QWidget *Asistente::armarCamaras()
{
	QVBoxLayout *en;
	QWidget *p = pagina(en, u"¿Qué cámaras vas a usar?"_s,
						u"Estas son las que encontró el programa. Marca las que quieras y ponles un nombre."_s);
	rejilla_ = new QWidget;
	new QGridLayout(rejilla_);
	rejilla_->layout()->setContentsMargins(0, 0, 0, 0);
	en->addWidget(rejilla_);
	auto *fila = new QHBoxLayout;
	auto *red = Estilo::boton(u"Agregar una cámara por red"_s);
	red->setObjectName(u"agregarRed"_s);
	connect(red, &QPushButton::clicked, this, [this] {
		const QString url = ventana_.dialogos
								.texto(this, u"Dirección de la cámara (rtsp:// o srt://)"_s, {}, false)
								.trimmed();
		if (url.isEmpty())
			return;
		auto c = std::make_shared<Camara>();
		c->id = url;
		c->aparato = u"Cámara por red"_s;
		c->nombre = u"Cámara por red"_s;
		c->marcada = c->deRed = true;
		cerrarCamaras();
		camaras_.append(c);
		llenarCamaras();
	});
	fila->addWidget(red);
	fila->addWidget(texto(u"Entran silenciadas: el sonido viene de la mesa."_s, true), 1);
	en->addLayout(fila);

	// Solo si hay un control de juego conectado.
	auto *mando = texto({}, true);
	mando->setObjectName(u"asistenteMando"_s);
	mando->hide();
	en->addWidget(mando);
	auto *mirar = new QTimer(mando);
	connect(mirar, &QTimer::timeout, mando, [this, mando] {
		const QString hay = ventana_.mando() ? ventana_.mando()->texto() : QString();
		mando->setVisible(!hay.isEmpty());
		mando->setText(u"Control de juego conectado: %1. Mueve la cámara PTZ sin instalar nada más; se ajusta en "
					   u"Configuración, Control de juego."_s.arg(hay));
	});
	mirar->start(500);

	QVBoxLayout *r;
	en->addWidget(panel(r, u"La cámara que se mueve (PTZ) y la general"_s));
	auto *forma = new QFormLayout;
	comboPtz_ = new QComboBox;
	comboPtz_->setObjectName(u"asistentePtz"_s);
	forma->addRow(u"Cuál es la PTZ"_s, comboPtz_);
	comboGeneral_ = new QComboBox;
	comboGeneral_->setObjectName(u"asistenteGeneral"_s);
	forma->addRow(u"Cuál es la general"_s, comboGeneral_);
	auto *red_ptz = new QHBoxLayout;
	ptzIp_ = new QLineEdit(ventana_.configuracion().ptzIp);
	ptzIp_->setObjectName(u"asistentePtzIp"_s);
	ptzIp_->setPlaceholderText(u"Se puede dejar para después"_s);
	red_ptz->addWidget(ptzIp_, 1);
	auto *buscar = Estilo::boton(u"Buscar cámara"_s, "", u"Preguntar en la red local qué cámaras responden"_s);
	buscar->setObjectName(u"asistenteBuscarPtz"_s);
	connect(buscar, &QPushButton::clicked, this, [this] { buscarPtz(); });
	red_ptz->addWidget(buscar);
	forma->addRow(u"Dirección IP para moverla"_s, red_ptz);
	r->addLayout(forma);
	connect(comboPtz_, &QComboBox::activated, this,
			[this](int i) { elegirRol(ptz_, general_, comboPtz_->itemData(i).toString()); });
	connect(comboGeneral_, &QComboBox::activated, this,
			[this](int i) { elegirRol(general_, ptz_, comboGeneral_->itemData(i).toString()); });
	en->addStretch();
	return p;
}

void Asistente::llenarRoles()
{
	for (auto [combo, elegido] : {std::pair{comboPtz_, ptz_}, std::pair{comboGeneral_, general_}}) {
		combo->clear();
		combo->addItem(u"Ninguna"_s, QString());
		for (const auto &c : std::as_const(camaras_))
			combo->addItem(nombreDeRol(c->id), c->id);
		for (const Entrada &e : ventana_.proyecto().entradas()) {
			const TipoContenido t = e.contenido.tipo;
			if (t == TipoContenido::Audio || t == TipoContenido::EntradaAudio || t == TipoContenido::Composicion)
				continue;
			const QString clave = t == TipoContenido::Camara ? e.contenido.dato : e.id.toString();
			// Solo las que pueden ser una cámara, y la que ya tuviera el papel.
			if (combo->findData(clave) < 0 &&
				(t == TipoContenido::Camara || t == TipoContenido::CamaraRed || clave == elegido))
				combo->addItem(e.nombre, clave);
		}
		combo->setCurrentIndex(std::max(0, combo->findData(elegido)));
	}
}

void Asistente::elegirRol(QString &rol, QString &otro, const QString &elegido)
{
	rol = elegido;
	// La misma no puede ser las dos.
	if (!elegido.isEmpty() && otro == elegido)
		otro.clear();
	for (const auto &c : std::as_const(camaras_))
		if (c->id == elegido && c->marca)
			c->marca->setChecked(true);
	llenarRoles();
}

QString Asistente::rolPuesto(const QString &clave) const
{
	if (clave.isEmpty())
		return {};
	for (const auto &c : camaras_)
		if (c->id == clave)
			return c->marcada ? clave : QString();
	return clave;
}

QString Asistente::nombreDeRol(const QString &clave) const
{
	for (const auto &c : camaras_)
		if (c->id == clave)
			return c->nombre.trimmed().isEmpty() ? c->aparato : c->nombre.trimmed();
	for (const Entrada &e : ventana_.proyecto().entradas())
		if (e.id.toString() == clave || (e.contenido.tipo == TipoContenido::Camara && e.contenido.dato == clave))
			return e.nombre;
	return u"ninguna"_s;
}

void Asistente::buscarPtz()
{
	const auto encontrada = elegirCamaraDeRed(this, ventana_.dialogos.direccionesCamara());
	if (!encontrada)
		return;
	ptzIp_->setText(encontrada->ip);
	ptzPuerto_ = encontrada->puerto;
	ptzTipo_ = nombreDeEnlace(encontrada->tipo);
}

void Asistente::llenarCamaras()
{
	// Las que aparezcan se suman; lo ya elegido no se pierde.
	const auto esta = [this](const QString &id) {
		return std::ranges::any_of(camaras_, [&id](const auto &c) { return c->id == id; });
	};
	for (const Motor::Camara &a : ventana_.dialogos.camaras()) {
		if (esta(a.id))
			continue;
		auto c = std::make_shared<Camara>();
		c->id = a.id;
		c->aparato = c->nombre = a.nombre;
		for (const Entrada &e : ventana_.proyecto().entradas())
			if (e.contenido.tipo == TipoContenido::Camara && e.contenido.dato == a.id) {
				c->entrada = e.id;
				c->nombre = e.nombre;
				c->marcada = true;
				break;
			}
		camaras_.append(c);
	}
	auto *rejilla = static_cast<QGridLayout *>(rejilla_->layout());
	while (QLayoutItem *item = rejilla->takeAt(0)) {
		if (item->widget()) {
			item->widget()->hide();
			item->widget()->deleteLater();
		}
		delete item;
	}
	int i = 0;
	for (const auto &c : std::as_const(camaras_)) {
		QVBoxLayout *en;
		auto *tarjeta = new QFrame;
		tarjeta->setObjectName(u"panel"_s);
		tarjeta->setFixedWidth(300);
		en = new QVBoxLayout(tarjeta);
		Camara *cam = c.get();
		if (!cam->deRed) {
			cam->vista = new Pantalla([cam] {
				if (!cam->fuente)
					return;
				const uint32_t w = obs_source_get_width(cam->fuente), h = obs_source_get_height(cam->fuente);
				if (!w || !h)
					return;
				gs_matrix_push();
				gs_matrix_scale3f(1920.0f / float(w), 1080.0f / float(h), 1.0f);
				obs_source_video_render(cam->fuente);
				gs_matrix_pop();
			});
			cam->vista->setFixedSize(272, 153);
			en->addWidget(cam->vista);
			abrirCamara(*cam);
		}
		auto *marca = new QCheckBox(cam->aparato);
		marca->setObjectName(u"usarCamara"_s);
		cam->marca = marca;
		marca->setChecked(cam->marcada);
		// Lo que ya está en la bóveda no se quita desde aquí.
		marca->setEnabled(cam->entrada.isNull());
		connect(marca, &QCheckBox::toggled, this, [cam](bool v) { cam->marcada = v; });
		en->addWidget(marca);
		cam->estado = texto(cam->deRed ? cam->id : u"Abriendo…"_s, true);
		cam->estado->setObjectName(u"estadoCamara"_s);
		en->addWidget(cam->estado);
		auto *nombre = new QLineEdit(cam->nombre);
		nombre->setObjectName(u"nombreCamara"_s);
		nombre->setPlaceholderText(u"Nombre"_s);
		connect(nombre, &QLineEdit::textChanged, this, [this, cam](const QString &t) {
			cam->nombre = t;
			llenarRoles();
		});
		en->addWidget(nombre);
		cam->reintentar = Estilo::boton(u"Probar de nuevo"_s);
		cam->reintentar->hide();
		connect(cam->reintentar, &QPushButton::clicked, this, [this, cam] {
			cerrarCamara(*cam);
			abrirCamara(*cam);
		});
		en->addWidget(cam->reintentar);
		rejilla->addWidget(tarjeta, i / 3, i % 3, Qt::AlignTop);
		++i;
	}
	if (camaras_.isEmpty())
		rejilla->addWidget(texto(u"No se encontró ninguna cámara. Conéctala y vuelve a este paso."_s), 0, 0);
	rejilla->setColumnStretch(3, 1);
	llenarRoles();
}

void Asistente::abrirCamara(Camara &c)
{
	// Si la bóveda ya la tiene abierta, se mira esa: un aparato no se abre dos veces.
	c.fuente = c.entrada.isNull() ? ventana_.dialogos.abrirCamara(c.id) : motor_.fuenteDe(c.entrada);
	c.mostrando = c.fuente && c.entrada.isNull();
	if (c.mostrando)
		obs_source_inc_showing(c.fuente);
	c.abierta.start();
}

void Asistente::cerrarCamara(Camara &c)
{
	obs_source_t *fuente = c.fuente;
	if (!fuente)
		return;
	// El dibujo se quita antes: mira la fuente desde otro hilo.
	obs_enter_graphics();
	c.fuente = nullptr;
	obs_leave_graphics();
	if (c.mostrando)
		obs_source_dec_showing(fuente);
	obs_source_release(fuente);
}

void Asistente::cerrarCamaras()
{
	for (const auto &c : std::as_const(camaras_)) {
		cerrarCamara(*c);
		if (c->vista)
			c->vista->soltar();
		c->vista = nullptr;
		c->estado = nullptr;
		c->reintentar = nullptr;
		c->marca = nullptr;
	}
}

int Asistente::camarasAbiertas() const
{
	return int(std::ranges::count_if(camaras_, [](const auto &c) { return c->fuente != nullptr; }));
}

// ---- Sala ---------------------------------------------------------------------

QWidget *Asistente::armarSala()
{
	QVBoxLayout *en;
	QWidget *p = pagina(en, u"¿Qué pantalla ve la sala?"_s,
						u"Elige la del proyector o el televisor. La tuya, la del operador, no se puede elegir."_s);
	auto *grupo = new QButtonGroup(this);
	int numero = 0;
	bool hayOtra = false;
	for (const Monitor &m : std::as_const(monitores_)) {
		auto *b = new QRadioButton(u"Pantalla %1: %2%3"_s.arg(++numero)
									   .arg(m.nombre, m.principal ? u" (la del operador)"_s : QString()));
		b->setObjectName(u"monitorSala"_s);
		b->setEnabled(!m.principal);
		b->setChecked(!m.principal && m.id == monitor_);
		hayOtra |= !m.principal;
		grupo->addButton(b);
		connect(b, &QRadioButton::toggled, this, [this, id = m.id](bool si) {
			if (si)
				monitor_ = id;
			proponerRetorno();
		});
		en->addWidget(b);
	}
	auto *enVentana = new QRadioButton(u"En una ventana, para ClickShare"_s);
	enVentana->setObjectName(u"salaEnVentana"_s);
	enVentana->setChecked(monitor_ == SalidaSala::enVentana);
	grupo->addButton(enVentana);
	connect(enVentana, &QRadioButton::toggled, this, [this](bool si) {
		if (si)
			monitor_ = SalidaSala::enVentana;
		proponerRetorno();
	});
	en->addWidget(enVentana);
	if (!hayOtra) {
		auto *aviso = texto(u"Solo hay una pantalla. Conecta el proyector y usa la opción «Extender» de Windows "
							u"(tecla Windows + P); luego repite este asistente."_s);
		aviso->setObjectName(u"sinOtraPantalla"_s);
		en->addWidget(aviso);
	}
	auto *identificar = Estilo::boton(u"Identificar"_s, "", u"Muestra un número grande en cada pantalla"_s);
	identificar->setObjectName(u"identificar"_s);
	connect(identificar, &QPushButton::clicked, this, [this] { ventana_.sala().identificar(); });
	auto *fila = new QHBoxLayout;
	fila->addWidget(identificar);
	fila->addStretch();
	en->addLayout(fila);
	auto *abrir = new QCheckBox(u"Abrir la sala al terminar y cada vez que se inicie el programa"_s);
	abrir->setObjectName(u"abrirSala"_s);
	abrir->setChecked(abrirSala_);
	connect(abrir, &QCheckBox::toggled, this, [this](bool v) { abrirSala_ = v; });
	en->addWidget(abrir);
	casillaRetorno_ = new QCheckBox(u"Usar además un retorno: la pantalla que ve el escenario"_s);
	casillaRetorno_->setObjectName(u"asistenteRetorno"_s);
	connect(casillaRetorno_, &QCheckBox::clicked, this, [this](bool v) {
		retorno_ = v;
		retornoTocado_ = true;
		proponerRetorno();
	});
	en->addWidget(casillaRetorno_);
	listaRetorno_ = new QComboBox;
	listaRetorno_->setObjectName(u"asistenteMonitorRetorno"_s);
	int n = 0;
	for (const Monitor &m : std::as_const(monitores_)) {
		++n;
		if (!m.principal)
			listaRetorno_->addItem(u"Pantalla %1: %2"_s.arg(n).arg(m.nombre), m.id);
	}
	connect(listaRetorno_, &QComboBox::activated, this, [this](int i) {
		retornoMonitor_ = listaRetorno_->itemData(i).toString();
		retornoTocado_ = true;
	});
	en->addWidget(listaRetorno_);
	proponerRetorno();
	en->addStretch();
	return p;
}

void Asistente::proponerRetorno()
{
	if (!casillaRetorno_)
		return;
	QString libre;
	for (const Monitor &m : std::as_const(monitores_))
		if (libre.isEmpty() && !m.principal && m.id != monitor_)
			libre = m.id;
	if (!retornoTocado_) {
		retorno_ = !libre.isEmpty();
		retornoMonitor_ = libre;
	} else if (retornoMonitor_.isEmpty()) {
		retornoMonitor_ = libre;
	}
	const int i = listaRetorno_->findData(retornoMonitor_);
	listaRetorno_->setCurrentIndex(i);
	casillaRetorno_->setChecked(retorno_);
	casillaRetorno_->setEnabled(listaRetorno_->count() > 0);
	listaRetorno_->setVisible(retorno_ && listaRetorno_->count() > 0);
}

// ---- Mesa ---------------------------------------------------------------------

QWidget *Asistente::armarMesa()
{
	QVBoxLayout *en;
	QWidget *p = pagina(en, u"Conecta la mesa de sonido"_s,
						u"Con el cable USB puesto, elige la mesa y comprueba que el sonido llega y sale."_s);
	const QList<Motor::Camara> salidas = ventana_.dialogos.salidasDeAudio();
	auto *fila = new QHBoxLayout;
	QVBoxLayout *a;
	fila->addWidget(panel(a, u"1. De la mesa al programa"_s), 1);
	a->addWidget(texto(u"Entrada"_s, true));
	entrada_ = lista(u"asistenteEntrada"_s, ventana_.dialogos.microfonos(), u"Elige la mesa"_s, entradaMesa_);
	connect(entrada_, &QComboBox::currentIndexChanged, this, [this] {
		if (paso_ == Mesa) {
			cerrarMicrofono();
			abrirMicrofono();
		}
	});
	a->addWidget(entrada_);
	a->addWidget(texto(u"Habla por un micrófono de la mesa:"_s));
	medidor_ = new Medidor;
	medidor_->setMinimumHeight(14);
	a->addWidget(medidor_);
	llega_ = texto({});
	llega_->setObjectName(u"llegaSonido"_s);
	a->addWidget(llega_);
	a->addStretch();

	QVBoxLayout *b;
	fila->addWidget(panel(b, u"2. Del programa a la mesa"_s), 1);
	b->addWidget(texto(u"Salida para los videos"_s, true));
	QComboBox *salida = lista(u"asistenteSalida"_s, salidas, u"Ninguna"_s, salidaMesa_);
	b->addWidget(salida);
	b->addWidget(texto(u"Baja el canal de los videos en la mesa antes de probar."_s));
	auto *probar = Estilo::boton(u"Reproducir un tono suave"_s, "claro");
	probar->setObjectName(u"tono"_s);
	connect(probar, &QPushButton::clicked, this, [this] { tono(); });
	b->addWidget(probar);
	auto *seOyo = new QHBoxLayout;
	seOyo->addWidget(new QLabel(u"¿Se oyó por la mesa?"_s));
	for (const bool si : {true, false}) {
		auto *boton = Estilo::boton(si ? u"Sí"_s : u"No"_s);
		boton->setObjectName(si ? u"oidoSi"_s : u"oidoNo"_s);
		connect(boton, &QPushButton::clicked, this, [this, si] {
			oido_->setText(si ? u"Bien: la salida funciona."_s
							  : u"Revisa la salida elegida y en la mesa el canal que viene por USB."_s);
		});
		seOyo->addWidget(boton);
	}
	seOyo->addStretch();
	b->addLayout(seOyo);
	oido_ = texto({}, true);
	b->addWidget(oido_);
	b->addStretch();
	en->addLayout(fila);

	QVBoxLayout *c;
	en->addWidget(panel(c, u"3. Tus audífonos"_s));
	c->addWidget(texto(u"Se oyen aparte, nunca en la transmisión"_s, true));
	QComboBox *fonos = lista(u"asistenteAudifonos"_s, salidas, u"Los predeterminados de Windows"_s, audifonos_);
	c->addWidget(fonos);
	acople_ = texto({});
	acople_->setObjectName(u"acople"_s);
	c->addWidget(acople_);
	const auto revisar = [this] {
		acople_->setText(!audifonos_.isEmpty() && audifonos_ == salidaMesa_
							 ? u"No puede ser el mismo aparato que la mesa: el sonido volvería a entrar y se acoplaría. "
							   u"Elige otro."_s
							 : u"No pueden ser el mismo aparato que la mesa."_s);
	};
	connect(salida, &QComboBox::currentIndexChanged, this, revisar);
	connect(fonos, &QComboBox::currentIndexChanged, this, revisar);
	revisar();
	en->addWidget(texto(u"El micrófono ambiente no va en la mezcla que vuelve por USB. Si lo tienes, se agrega como "
						u"«Entrada de audio» y en el mezclador se marca «Es el micrófono ambiente»."_s,
						true));
	en->addStretch();
	return p;
}

namespace {

void oirMicrofono(void *pico_, obs_source_t *, const audio_data *audio, bool)
{
	float mayor = 0;
	for (int canal = 0; canal < 2; ++canal)
		if (const auto *m = reinterpret_cast<const float *>(audio->data[canal]))
			for (uint32_t i = 0; i < audio->frames; ++i)
				mayor = std::max(mayor, std::abs(m[i]));
	auto &pico = *static_cast<std::atomic<float> *>(pico_);
	if (mayor > pico)
		pico = mayor;
}

} // namespace

void Asistente::abrirMicrofono()
{
	pico_ = 0;
	conSonido_.invalidate();
	medidor_->poner({});
	if (entradaMesa_.isEmpty()) {
		llega_->setText(u"Elige la entrada para ver el medidor."_s);
		return;
	}
	microfono_ = ventana_.dialogos.abrirMicrofono(motor_.tipoEntrada(), entradaMesa_);
	if (!microfono_) {
		llega_->setText(u"No se pudo abrir esa entrada."_s);
		return;
	}
	llega_->setText(u"Escuchando…"_s);
	obs_source_add_audio_capture_callback(microfono_, oirMicrofono, &pico_);
}

void Asistente::cerrarMicrofono()
{
	if (!microfono_)
		return;
	obs_source_t *fuente = std::exchange(microfono_, nullptr);
	obs_source_remove_audio_capture_callback(fuente, oirMicrofono, &pico_);
	obs_source_release(fuente);
}

void Asistente::tono()
{
	if (salidaMesa_.isEmpty()) {
		oido_->setText(u"Elige primero la salida para los videos."_s);
		return;
	}
	const CrearAparato crear = motor_.crearAparato();
	if (!crear) {
		oido_->setText(u"No se puede reproducir en este equipo."_s);
		return;
	}
	oido_->setText(u"Sonando un tono suave…"_s);
	tono_.reset();
	// Un la de segundo y medio a -30 dB, que entra y sale sin golpe.
	auto cuadros = std::make_shared<size_t>(0);
	tono_ = abrirEnHilo(crear(), salidaMesa_, [cuadros](float *destino, size_t n) {
		constexpr size_t dura = Bus::frecuencia * 3 / 2, rampa = Bus::frecuencia / 10;
		for (size_t i = 0; i < n; ++i, ++*cuadros) {
			const size_t t = *cuadros;
			const float ganancia = t >= dura ? 0 : 0.03f * std::min({1.0f, float(t) / rampa, float(dura - t) / rampa});
			destino[i * 2] = destino[i * 2 + 1] =
				ganancia * float(std::sin(2 * 3.14159265358979 * 440 * double(t) / Bus::frecuencia));
		}
	});
	finTono_.start(2000);
}

// ---- YouTube ------------------------------------------------------------------

QWidget *Asistente::armarYouTube()
{
	QVBoxLayout *en;
	QWidget *p = pagina(en, u"La clave de YouTube"_s,
						u"Está en YouTube Studio, al crear una transmisión en directo: «Clave de la transmisión». Se "
						u"guarda cifrada en este PC."_s);
	clave_ = new QLineEdit;
	clave_->setObjectName(u"asistenteClave"_s);
	clave_->setEchoMode(QLineEdit::Password);
	clave_->setPlaceholderText(ventana_.clave().isEmpty() ? u"Pega aquí la clave, o déjalo para después"_s
														  : u"Ya hay una clave guardada: se conserva si no escribes otra"_s);
	en->addWidget(clave_);
	auto *ver = new QCheckBox(u"Mostrar lo que escribo"_s);
	connect(ver, &QCheckBox::toggled, this,
			[this](bool v) { clave_->setEchoMode(v ? QLineEdit::Normal : QLineEdit::Password); });
	en->addWidget(ver);
	en->addStretch();
	return p;
}

// ---- Resumen ------------------------------------------------------------------

QString Asistente::nombreDeSalida(const QString &id) const
{
	if (id.isEmpty() || id == u"default"_s)
		return id.isEmpty() ? u"ninguna"_s : u"la predeterminada"_s;
	for (const Motor::Camara &d : ventana_.dialogos.salidasDeAudio())
		if (d.id == id)
			return d.nombre;
	return u"un aparato que no está conectado"_s;
}

QStringList Asistente::cambios() const
{
	QStringList lista;
	const Proyecto &p = ventana_.proyecto();
	const Configuracion &c = ventana_.configuracion();
	if (!omitido_[Camaras])
		for (const auto &cam : camaras_) {
			if (!cam->marcada)
				continue;
			const Entrada *e = p.buscar(cam->entrada);
			const QString nombre = cam->nombre.trimmed().isEmpty() ? cam->aparato : cam->nombre.trimmed();
			if (!e)
				lista.append(u"Se agrega la cámara «%1»."_s.arg(nombre));
			else if (e->nombre != nombre)
				lista.append(u"Se cambia el nombre de «%1» a «%2»."_s.arg(e->nombre, nombre));
		}
	if (!omitido_[Camaras]) {
		const auto papel = [&](const QString &ahora, const QString &antes, const QString &que) {
			if (rolPuesto(ahora) != antes)
				lista.append(u"%1 será «%2» (antes: %3)."_s.arg(que, nombreDeRol(rolPuesto(ahora)), nombreDeRol(antes)));
		};
		papel(ptz_, ptzAntes_, u"La cámara PTZ"_s);
		papel(general_, generalAntes_, u"La cámara general"_s);
		const QString ip = ptzIp_->text().trimmed();
		if (ip != c.ptzIp) {
			if (ip.isEmpty())
				lista.append(u"Se quita la dirección de la cámara PTZ (antes: %1)."_s.arg(c.ptzIp));
			else if (DestinoPtz{ip, quint16(ptzPuerto_)}.valido())
				lista.append(u"Dirección de la cámara PTZ: %1 (antes: %2)."_s.arg(
					ip, c.ptzIp.isEmpty() ? u"ninguna"_s : c.ptzIp));
		}
	}
	if (!omitido_[Sala]) {
		const bool antes = ventana_.retornoActivo();
		for (const Monitor &m : monitores_)
			if (retorno_ && m.id == retornoMonitor_ &&
				(!antes || retornoMonitor_ != ventana_.retorno().monitorRecordado()))
				lista.append(u"El retorno irá en «%1»."_s.arg(m.nombre));
		if (antes && !retorno_)
			lista.append(u"Se apaga el retorno."_s);
		if (monitor_ == SalidaSala::enVentana && monitor_ != ventana_.sala().monitorRecordado())
			lista.append(u"La sala irá en una ventana, para ClickShare."_s);
	}
	if (!omitido_[Sala] && !monitor_.isEmpty() &&
		(monitor_ != ventana_.sala().monitorRecordado() || abrirSala_ != ventana_.sala().abrirAlIniciar())) {
		for (const Monitor &m : monitores_)
			if (m.id == monitor_ && !m.principal)
				lista.append(u"La sala irá en «%1»%2."_s.arg(
					m.nombre, abrirSala_ ? u" y se abrirá sola"_s : QString()));
	}
	if (!omitido_[Mesa]) {
		const Entrada *mesa = p.buscar(p.mesa());
		if (!entradaMesa_.isEmpty() && (!mesa || mesa->contenido.dato != entradaMesa_))
			lista.append(mesa ? u"La entrada «%1», que es la mesa, pasará a usar otro aparato."_s.arg(mesa->nombre)
							  : u"Se agrega la entrada de la mesa de sonido."_s);
		if (salidaMesa_ != c.salidaMesa)
			lista.append(u"Salida para los videos: %1 (antes: %2)."_s.arg(nombreDeSalida(salidaMesa_),
																		  nombreDeSalida(c.salidaMesa)));
		const QString fonos = audifonos_.isEmpty() ? u"default"_s : audifonos_;
		if (fonos != c.escucha && (audifonos_.isEmpty() || audifonos_ != salidaMesa_))
			lista.append(u"Audífonos: %1 (antes: %2)."_s.arg(nombreDeSalida(fonos), nombreDeSalida(c.escucha)));
	}
	if (!omitido_[YouTube] && !clave_->text().trimmed().isEmpty())
		lista.append(ventana_.clave().isEmpty() ? u"Se guarda la clave de YouTube, cifrada."_s
												: u"Se reemplaza la clave de YouTube que había."_s);
	return lista;
}

QStringList Asistente::faltan() const
{
	QStringList lista;
	const Proyecto &p = ventana_.proyecto();
	const bool hayCamara =
		std::ranges::any_of(p.entradas(),
							[](const Entrada &e) {
								return e.contenido.tipo == TipoContenido::Camara ||
									   e.contenido.tipo == TipoContenido::CamaraRed;
							}) ||
		(!omitido_[Camaras] && std::ranges::any_of(camaras_, [](const auto &c) { return c->marcada; }));
	if (!hayCamara)
		lista.append(u"Ninguna cámara."_s);
	const QString ip = omitido_[Camaras] ? ventana_.configuracion().ptzIp : ptzIp_->text().trimmed();
	if (!(omitido_[Camaras] ? ptzAntes_ : rolPuesto(ptz_)).isEmpty() && !DestinoPtz{ip, quint16(ptzPuerto_)}.valido())
		lista.append(ip.isEmpty() ? u"La dirección IP para mover la cámara PTZ."_s
								  : u"La dirección «%1» de la cámara PTZ no vale: no se guarda."_s.arg(ip));
	if (ventana_.sala().monitorRecordado().isEmpty() &&
		(omitido_[Sala] || (monitor_ != SalidaSala::enVentana &&
							std::ranges::none_of(monitores_, [this](const Monitor &m) {
								return m.id == monitor_ && !m.principal;
							}))))
		lista.append(u"La pantalla de la sala."_s);
	const bool omitida = omitido_[Mesa];
	if (!p.buscar(p.mesa()) && (omitida || entradaMesa_.isEmpty()))
		lista.append(u"La entrada de la mesa de sonido."_s);
	if (ventana_.configuracion().salidaMesa.isEmpty() && (omitida || salidaMesa_.isEmpty()))
		lista.append(u"La salida de los videos hacia la mesa."_s);
	if (ventana_.clave().isEmpty() && (omitido_[YouTube] || clave_->text().trimmed().isEmpty()))
		lista.append(u"La clave de YouTube."_s);
	return lista;
}

QWidget *Asistente::armarListo()
{
	QVBoxLayout *en;
	QWidget *p = pagina(en, u"Listo"_s, u"Revisa antes de terminar. Nada se ha cambiado todavía."_s);
	resumen_ = texto({});
	resumen_->setObjectName(u"resumen"_s);
	resumen_->setTextFormat(Qt::PlainText);
	en->addWidget(resumen_);
	en->addStretch();
	return p;
}

void Asistente::escribirResumen()
{
	const QStringList que = cambios(), falta = faltan();
	QString t = u"Al pulsar «Terminar»:\n"_s;
	t += que.isEmpty() ? u"  • No se cambia nada.\n"_s : u"  • "_s + que.join(u"\n  • "_s) + u'\n';
	t += u"\nLo que falta:\n"_s;
	t += falta.isEmpty() ? u"  • Nada: este PC está preparado."_s : u"  • "_s + falta.join(u"\n  • "_s);
	t += u"\n\nAparte: el himnario y las Biblias se importan desde sus paneles, a la derecha."_s;
	resumen_->setText(t);
}

void Asistente::terminar()
{
	const bool camaras = !omitido_[Camaras], mesa = !omitido_[Mesa];
	ventana_.cambiarDesdeAsistente([&](Proyecto &p) {
		if (camaras)
			for (const auto &c : std::as_const(camaras_)) {
				if (!c->marcada)
					continue;
				const QString nombre = c->nombre.trimmed().isEmpty() ? c->aparato : c->nombre.trimmed();
				if (p.buscar(c->entrada))
					p.renombrar(c->entrada, nombre);
				else
					p.agregar(nuevaEntrada(c->deRed ? TipoContenido::CamaraRed : TipoContenido::Camara, nombre, c->id));
			}
		if (camaras) {
			// Los papeles que se hayan cambiado.
			const auto entrada = [&p](const QString &clave) {
				for (const Entrada &e : p.entradas())
					if (e.id.toString() == clave ||
						((e.contenido.tipo == TipoContenido::Camara || e.contenido.tipo == TipoContenido::CamaraRed) &&
						 e.contenido.dato == clave))
						return e.id;
				return QUuid();
			};
			if (rolPuesto(ptz_) != ptzAntes_)
				p.ponerCamaraPtz(entrada(rolPuesto(ptz_)));
			if (rolPuesto(general_) != generalAntes_)
				p.ponerCamaraGeneral(entrada(rolPuesto(general_)));
		}
		if (!mesa || entradaMesa_.isEmpty())
			return;
		if (const Entrada *e = p.buscar(p.mesa())) {
			Entrada otra = *e;
			otra.contenido.dato = entradaMesa_;
			p.actualizar(otra);
			return;
		}
		for (const Entrada &e : p.entradas())
			if (e.contenido.tipo == TipoContenido::EntradaAudio && e.contenido.dato == entradaMesa_) {
				p.ponerMesa(e.id);
				return;
			}
		p.ponerMesa(p.agregar(nuevaEntrada(TipoContenido::EntradaAudio, u"Mesa"_s, entradaMesa_)));
	});
	Configuracion c = ventana_.configuracion();
	if (mesa) {
		c.salidaMesa = salidaMesa_;
		if (audifonos_.isEmpty() || audifonos_ != salidaMesa_)
			c.escucha = audifonos_.isEmpty() ? u"default"_s : audifonos_;
	}
	if (camaras) {
		const QString ip = ptzIp_->text().trimmed();
		if (ip.isEmpty()) {
			c.ptzIp.clear();
		} else if (DestinoPtz{ip, quint16(ptzPuerto_)}.valido()) {
			c.ptzIp = ip;
			c.ptzPuerto = ptzPuerto_;
			c.ptzTipo = ptzTipo_;
		}
	}
	const QString escrita = clave_->text().trimmed();
	const std::optional<QString> clave =
		!omitido_[YouTube] && !escrita.isEmpty() ? std::optional<QString>(escrita) : std::nullopt;
	const bool hayQueAplicar = clave || !(c == ventana_.configuracion());
	const QString motivo = hayQueAplicar ? ventana_.aplicarConfiguracion(c, clave) : QString();
	if (!motivo.isEmpty()) {
		resumen_->setText(u"No se pudo guardar: "_s + motivo);
		return;
	}
	if (!omitido_[Sala]) {
		for (const Monitor &m : std::as_const(monitores_))
			if (m.id == monitor_ && !m.principal) {
				ventana_.sala().ponerAbrirAlIniciar(abrirSala_);
				if (abrirSala_)
					ventana_.sala().abrirEn(monitor_, false);
				else
					ventana_.sala().recordar(monitor_);
			}
		if (monitor_ == SalidaSala::enVentana) {
			ventana_.sala().ponerAbrirAlIniciar(abrirSala_);
			if (abrirSala_)
				ventana_.sala().abrirEn(monitor_, false);
			else
				ventana_.sala().recordar(monitor_);
		}
		if (retorno_ && !retornoMonitor_.isEmpty()) {
			if (!ventana_.retornoActivo() || ventana_.retorno().monitorRecordado() != retornoMonitor_) {
				ventana_.retorno().recordar(retornoMonitor_);
				ventana_.ponerRetorno(true);
			}
		} else if (!retorno_ && ventana_.retornoActivo()) {
			ventana_.ponerRetorno(false);
		}
	}
	clave_->clear();
	if (alCerrar)
		alCerrar();
}

void Asistente::atender()
{
	for (const auto &c : std::as_const(camaras_)) {
		if (!c->estado || c->deRed)
			continue;
		const uint32_t w = c->fuente ? obs_source_get_width(c->fuente) : 0;
		const uint32_t h = c->fuente ? obs_source_get_height(c->fuente) : 0;
		// Lo que no se pudo abrir, o no da imagen en unos segundos, casi siempre lo tiene otro.
		const bool muda = !w && (!c->fuente || c->abierta.elapsed() > 4000);
		c->estado->setText(w ? u"Da imagen: %1x%2"_s.arg(w).arg(h)
						   : muda ? u"No da imagen: parece que la está usando otro programa (por ejemplo, vMix). "
									u"Ciérralo y pulsa «Probar de nuevo»."_s
								  : u"Abriendo…"_s);
		c->reintentar->setVisible(muda);
	}
	if (paso_ == Mesa && microfono_) {
		const float pico = pico_.exchange(0);
		medidor_->poner({aDb(pico), pico >= 1.0f});
		if (aDb(pico) > -60)
			conSonido_.start();
		llega_->setText(conSonido_.isValid() && conSonido_.elapsed() < 3000 ? u"● Llega sonido"_s
																			: u"Todavía no llega sonido."_s);
	}
}
