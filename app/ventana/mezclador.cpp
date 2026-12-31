#include "mezclador.h"

#include "estilo.h"

#include <QAction>
#include <QActionGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidgetAction>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace {

// El control va en décimas de dB: 0 es silencio y 600, sin atenuar.
int aControl(double volumen)
{
	return std::clamp(qRound(600 + aDb(volumen) * 10), 0, 600);
}

double aVolumen(int control)
{
	return control <= 0 ? 0.0 : deDb((control - 600) / 10.0);
}

QString enDb(double volumen)
{
	return volumen <= 0.001 ? u"-∞ dB"_s : u"%1 dB"_s.arg(aDb(volumen), 0, 'f', 1).replace(u'.', u',');
}

bool conSonido(const Contenido &c)
{
	switch (c.tipo) {
	case TipoContenido::Video:
	case TipoContenido::Audio:
	case TipoContenido::Lista:
	case TipoContenido::EntradaAudio:
		return true;
	case TipoContenido::Camara:
	case TipoContenido::CamaraRed:
		return c.audio;
	default:
		return false;
	}
}

bool esCamara(const Contenido &c)
{
	return c.tipo == TipoContenido::Camara || c.tipo == TipoContenido::CamaraRed;
}

bool conSonido(const Entrada &e)
{
	// Una cámara puede tener sonido aunque esté silenciada: su tira se queda, para
	// poder activarlo desde ahí.
	if (e.contenido.tipo != TipoContenido::Composicion)
		return esCamara(e.contenido) || conSonido(e.contenido);
	return std::ranges::any_of(e.piezas, [](const Pieza &p) { return conSonido(p.contenido); });
}

} // namespace

// ---------------------------------------------------------------- Medidor

Medidor::Medidor()
{
	setObjectName(u"medidor"_s);
	setFixedHeight(10);
}

void Medidor::poner(const Nivel &n)
{
	// Sube enseguida y baja a unos 30 dB por segundo.
	const double nuevo = std::max(n.db, std::max(silencioDb, visto_ - 1.5));
	if (std::abs(nuevo - visto_) < 0.1 && n.saturado == saturado_)
		return;
	const bool seVe = nuevo > -60 || visto_ > -60 || n.saturado != saturado_;
	visto_ = nuevo;
	saturado_ = n.saturado;
	if (seVe)
		update();
}

void Medidor::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.fillRect(rect(), QColor(0x0f, 0x11, 0x15));
	const int ancho = width() - (saturado_ ? 12 : 0);
	const auto x = [ancho](double db) { return int(std::clamp((db + 60) / 60, 0.0, 1.0) * ancho); };
	const auto franja = [&](double desde, double hasta, const QColor &color) {
		const int fin = x(std::min(visto_, hasta));
		if (fin > x(desde))
			p.fillRect(x(desde), 0, fin - x(desde), height(), color);
	};
	franja(-60, -18, QColor(0x3f, 0xb9, 0x6a));
	franja(-18, -6, QColor(0xe8, 0xc2, 0x3f));
	franja(-6, 0, QColor(0xe0, 0x5a, 0x4a));
	if (saturado_)
		p.fillRect(width() - 9, 0, 9, height(), QColor(0xff, 0x30, 0x30));
}

// ---------------------------------------------------------------- Mezclador

Mezclador::Mezclador(Motor &motor, AccionesMezclador acciones) : motor_(motor), acciones_(std::move(acciones))
{
	setObjectName(u"mezclador"_s);
	auto *todo = new QVBoxLayout(this);
	todo->setContentsMargins(6, 6, 6, 6);
	todo->setSpacing(6);
	auto *fila = new QHBoxLayout;
	auto *titulo = new QLabel(u"Audio"_s);
	titulo->setObjectName(u"titulo"_s);
	cabecera_ = titulo;
	fila->addWidget(titulo, 1);
	abrir_ = Estilo::boton(u"›"_s, "", u"Plegar el mezclador"_s);
	abrir_->setObjectName(u"plegarMezclador"_s);
	abrir_->setFixedSize(28, 26);
	abrir_->setStyleSheet(u"padding: 0; font-size: 16px;"_s);
	connect(abrir_, &QPushButton::clicked, this, [this] {
		plegar(!plegado_);
		if (acciones_.plegado)
			acciones_.plegado(plegado_);
	});
	fila->addWidget(abrir_);
	todo->addLayout(fila);

	cuerpo_ = new QWidget;
	filas_ = new QVBoxLayout(cuerpo_);
	filas_->setContentsMargins(0, 0, 0, 0);
	filas_->setSpacing(6);
	filas_->addStretch();
	zona_ = new QScrollArea;
	zona_->setWidgetResizable(true);
	zona_->setFrameShape(QFrame::NoFrame);
	zona_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	zona_->setWidget(cuerpo_);
	todo->addWidget(zona_, 1);
	pie_ = new QLabel(u"Si la mesa queda 5 segundos sin señal, se reinicia sola."_s);
	pie_->setObjectName(u"pieMezclador"_s);
	pie_->setProperty("tenue", true);
	pie_->setStyleSheet(u"font-size: 11px;"_s);
	pie_->setWordWrap(true);
	pie_->hide();
	todo->addWidget(pie_);
	setFixedWidth(236);

	// Los niveles los calcula el hilo de audio; aquí solo se leen, 20 veces por segundo.
	auto *reloj = new QTimer(this);
	connect(reloj, &QTimer::timeout, this, [this] { leer(); });
	reloj->start(50);
}

void Mezclador::plegar(bool plegado)
{
	plegado_ = plegado;
	cabecera_->setVisible(!plegado);
	zona_->setVisible(!plegado);
	abrir_->setText(plegado ? u"‹"_s : u"›"_s);
	abrir_->setToolTip(plegado ? u"Abrir el mezclador"_s : u"Plegar el mezclador"_s);
	setFixedWidth(plegado ? 40 : 236);
	ajustarPie();
}

// El pie explica la vigilancia: solo si hay mesa y no le quita sitio a las tiras.
void Mezclador::ajustarPie()
{
	bool cabe = false;
	if (!plegado_ && proyecto_ && proyecto_->buscar(proyecto_->mesa())) {
		const int alto = zona_->height() + (pie_->isHidden() ? 0 : pie_->height() + 6);
		cabe = alto - cuerpo_->sizeHint().height() >= pie_->heightForWidth(width() - 12) + 6;
	}
	pie_->setVisible(cabe);
}

void Mezclador::leer()
{
	if (plegado_ || !isVisible())
		return;
	// Aquí y no al cambiar de tamaño: entonces las tiras aún no tienen el suyo.
	ajustarPie();
	for (auto it = tiras_.begin(); it != tiras_.end(); ++it) {
		it->medidor->poner(it.key().isNull() ? motor_.nivelGeneral() : motor_.nivel(it.key()));
		if (it->ambiente->isHidden())
			continue;
		const Ambiente::Modo modo = motor_.modoAmbiente();
		it->ambiente->setText(modo == Ambiente::Modo::Encendido ? u"Encendido"_s
							  : modo == Ambiente::Modo::Apagado ? u"Apagado"_s
																: u"Auto"_s);
		// La barra enseña lo que está poniendo el programa, mientras mande él.
		if (it->volumen->isSliderDown())
			continue;
		double volumen = 0;
		if (const auto automatico = motor_.volumenAutomatico(it.key()))
			volumen = *automatico;
		else if (const Entrada *e = proyecto_ ? proyecto_->buscar(it.key()) : nullptr)
			volumen = e->contenido.volumen;
		else
			continue;
		const QSignalBlocker sinAvisar(it->volumen);
		it->volumen->setValue(aControl(volumen));
		it->cifra->setText(enDb(volumen));
	}
}

void Mezclador::cambiarContenido(const QString &accion, const QUuid &id, const std::function<void(Contenido &)> &poner)
{
	acciones_.cambiar(accion, [&](Proyecto &p) {
		if (const Entrada *e = p.buscar(id)) {
			Entrada otra = *e;
			poner(otra.contenido);
			p.actualizar(otra);
		}
	});
}

void Mezclador::ponerVolumen(const QUuid &id, double volumen)
{
	if (!id.isNull()) {
		cambiarContenido(u"Volumen"_s, id, [volumen](Contenido &c) { c.volumen = volumen; });
		return;
	}
	acciones_.cambiar(u"Volumen de la transmisión"_s,
					  [volumen](Proyecto &p) { p.ponerGeneral(volumen, p.generalSilenciado()); });
}

Mezclador::Tira Mezclador::crear(const QUuid &id)
{
	Tira t;
	t.marco = new QFrame;
	t.marco->setObjectName(u"tira"_s);
	t.marco->setProperty("entrada", id.toString());
	auto *todo = new QVBoxLayout(t.marco);
	todo->setContentsMargins(8, 4, 8, 4);
	todo->setSpacing(3);

	auto *arriba = new QHBoxLayout;
	t.nombre = new QLabel;
	t.nombre->setStyleSheet(u"font-weight: 700;"_s);
	t.nombre->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	t.estado = new QLabel;
	t.estado->setProperty("tenue", true);
	t.estado->setStyleSheet(u"font-size: 11px;"_s);
	arriba->addWidget(t.nombre, 1);
	arriba->addWidget(t.estado);
	t.ambiente = Estilo::boton(u"Auto"_s, "", u"Micrófono ambiente: automático (sube en los himnos), encendido o apagado"_s);
	t.ambiente->setObjectName(u"modoAmbiente"_s);
	t.ambiente->setStyleSheet(u"padding: 0 6px; font-size: 11px;"_s);
	t.ambiente->setFixedHeight(18);
	t.ambiente->hide();
	connect(t.ambiente, &QPushButton::clicked, this, [this] {
		using Modo = Ambiente::Modo;
		const Modo m = motor_.modoAmbiente();
		motor_.ponerModoAmbiente(m == Modo::Automatico ? Modo::Encendido
								 : m == Modo::Encendido ? Modo::Apagado
														: Modo::Automatico);
	});
	arriba->addWidget(t.ambiente);
	todo->addLayout(arriba);

	// La cifra va junto al medidor, donde no quita alto.
	auto *nivel = new QHBoxLayout;
	t.medidor = new Medidor;
	t.cifra = new QLabel;
	t.cifra->setObjectName(u"cifra"_s);
	t.cifra->setFixedWidth(52);
	t.cifra->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	t.cifra->setStyleSheet(u"font-size: 11px;"_s);
	nivel->addWidget(t.medidor, 1);
	nivel->addWidget(t.cifra);
	todo->addLayout(nivel);

	auto *medio = new QHBoxLayout;
	t.volumen = new QSlider(Qt::Horizontal);
	t.volumen->setObjectName(u"volumen"_s);
	t.volumen->setRange(0, 600);
	t.volumen->setPageStep(30);
	t.volumen->setFocusPolicy(Qt::NoFocus);
	medio->setSpacing(4);
	medio->addWidget(t.volumen, 1);
	todo->addLayout(medio);
	t.silencio = Estilo::botonIcono(Estilo::Icono::sonido, u"Silenciar o activar"_s);
	t.silencio->setObjectName(u"silencio"_s);
	t.audifonos = Estilo::botonIcono(Estilo::Icono::audifonos, u"Escuchar en los audífonos"_s);
	t.audifonos->setObjectName(u"audifonos"_s);
	// Bajos: así caben más tiras sin desplazar.
	for (QPushButton *b : {t.silencio, t.audifonos})
		b->setFixedSize(28, 24);
	medio->addWidget(t.silencio);
	medio->addWidget(t.audifonos);
	if (!id.isNull()) {
		auto *mas = Estilo::botonIcono(Estilo::Icono::mas, u"Ajustes, filtros, balance, retraso y destino"_s);
		mas->setObjectName(u"menuDeTira"_s);
		mas->setFixedSize(28, 24);
		connect(mas, &QPushButton::clicked, this,
				[this, id, mas] { abrirMenu(id, mas->mapToGlobal(QPoint(0, mas->height()))); });
		medio->addWidget(mas);
	} else {
		// El hueco del menú, para que las barras midan lo mismo.
		medio->addSpacing(32);
	}

	// Mientras se arrastra solo se oye; al soltar entra en la bóveda, en un solo paso.
	QSlider *barra = t.volumen;
	QLabel *cifra = t.cifra;
	connect(barra, &QSlider::valueChanged, this, [this, id, barra, cifra](int valor) {
		cifra->setText(enDb(aVolumen(valor)));
		if (!barra->isSliderDown())
			ponerVolumen(id, aVolumen(valor));
		else if (id.isNull())
			motor_.probarGeneral(aVolumen(valor));
		else
			motor_.probarVolumen(id, aVolumen(valor));
	});
	connect(barra, &QSlider::sliderReleased, this,
			[this, id, barra] { ponerVolumen(id, aVolumen(barra->value())); });
	connect(t.silencio, &QPushButton::clicked, this, [this, id] {
		if (id.isNull())
			acciones_.cambiar(u"Silenciar la transmisión"_s, [](Proyecto &p) {
				p.ponerGeneral(p.volumenGeneral(), !p.generalSilenciado());
			});
		else
			cambiarContenido(u"Sonido"_s, id, [](Contenido &c) { c.audio = !c.audio; });
	});
	connect(t.audifonos, &QPushButton::clicked, this, [this, id] {
		const bool poner = id.isNull() ? !motor_.audifonosGeneral() : !motor_.audifonos(id);
		if (id.isNull())
			motor_.ponerAudifonosGeneral(poner);
		else
			motor_.ponerAudifonos(id, poner);
		Estilo::marcar(tiras_[id].audifonos, "activo", poner ? u"si"_s : u""_s);
	});
	return t;
}

void Mezclador::mostrar(const Sesion &sesion, const Proyecto &proyecto)
{
	proyecto_ = &proyecto;
	const auto puesta = [&](const Entrada &e) {
		bool alAire = e.contenido.tipo == TipoContenido::EntradaAudio ? e.contenido.audio : sesion.suena(e.id);
		for (const Salida &salida : proyecto.salidas())
			alAire |= sesion.alAire(salida.id) == e.id && !sesion.enNegro(salida.id);
		return alAire;
	};
	// La transmisión arriba; después lo abierto o al aire, luego lo demás y al final
	// las cámaras silenciadas.
	const auto grupo = [&](const Entrada &e) {
		return esCamara(e.contenido) && !e.contenido.audio ? 2 : puesta(e) ? 0 : 1;
	};
	QList<QUuid> orden{QUuid()};
	for (int i = 0; i < 3; ++i)
		for (const Entrada &e : proyecto.entradas())
			if (conSonido(e) && grupo(e) == i)
				orden.append(e.id);

	if (orden != orden_) {
		orden_ = orden;
		for (auto it = tiras_.begin(); it != tiras_.end();) {
			if (orden.contains(it.key())) {
				++it;
				continue;
			}
			it->marco->hide();
			it->marco->deleteLater();
			it = tiras_.erase(it);
		}
		for (qsizetype i = 0; i < orden.size(); ++i) {
			if (!tiras_.contains(orden.at(i)))
				tiras_.insert(orden.at(i), crear(orden.at(i)));
			filas_->insertWidget(int(i), tiras_[orden.at(i)].marco);
		}
	}

	for (const QUuid &id : orden) {
		Tira &t = tiras_[id];
		const Entrada *e = id.isNull() ? nullptr : proyecto.buscar(id);
		const QString nombre = e ? e->nombre : u"Transmisión"_s;
		t.nombre->setText(nombre);
		t.nombre->setToolTip(nombre);
		const bool sonando = e ? e->contenido.audio : !proyecto.generalSilenciado();
		const double volumen = e ? e->contenido.volumen : proyecto.volumenGeneral();
		QString estado = u"General"_s;
		if (e) {
			const Recorrido r = motor_.recorrido(e->contenido);
			estado = id == proyecto.ambiente()                            ? u"Ambiente"_s
					 : id == proyecto.mesa()                              ? u"Mesa de sonido"_s
					 : e->contenido.tipo == TipoContenido::Composicion    ? u"Composición"_s
					 : r == Recorrido::Mesa                               ? u"A la mesa"_s
					 : r == Recorrido::Ambos                              ? u"Mesa y transm."_s
																		  : u"A la transm."_s;
		}
		t.estado->setText(sonando ? estado : u"Silenciado"_s);
		t.ambiente->setVisible(e && id == proyecto.ambiente());
		if (!t.volumen->isSliderDown()) {
			const QSignalBlocker sinAvisar(t.volumen);
			t.volumen->setValue(aControl(volumen));
			t.cifra->setText(enDb(volumen));
		}
		t.silencio->setText(QString(QChar(sonando ? Estilo::Icono::sonido : Estilo::Icono::silencio)));
		Estilo::marcar(t.silencio, "activo", sonando ? u""_s : u"negro"_s);
		const bool fonos = e ? motor_.audifonos(id) : motor_.audifonosGeneral();
		Estilo::marcar(t.audifonos, "activo", fonos ? u"si"_s : u""_s);
		Estilo::marcar(t.marco, "puesta", e && puesta(*e) ? u"si"_s : u""_s);
	}
	ajustarPie();
}

void Mezclador::abrirMenu(const QUuid &id, const QPoint &punto)
{
	const Entrada *e = proyecto_ ? proyecto_->buscar(id) : nullptr;
	if (!e)
		return;
	const Contenido c = e->contenido;
	const bool composicion = c.tipo == TipoContenido::Composicion;
	auto *menu = new QMenu(this);
	menu->setObjectName(u"menuTira"_s);
	menu->addAction(u"Ajustes…"_s, this, [this, id] { acciones_.ajustes(id); });
	if (!composicion) {
		menu->addAction(u"Filtros…"_s, this, [this, id] { acciones_.filtros(id); });
		auto *destino = menu->addMenu(u"Va a"_s);
		destino->setObjectName(u"menuDestino"_s);
		auto *grupo = new QActionGroup(destino);
		const std::pair<Recorrido, QString> destinos[] = {{Recorrido::Transmision, u"La transmisión"_s},
														  {Recorrido::Mesa, u"La mesa"_s},
														  {Recorrido::Ambos, u"La mesa y la transmisión"_s}};
		for (const auto &[recorrido, rotulo] : destinos) {
			QAction *a = destino->addAction(rotulo, this, [this, id, r = recorrido] {
				cambiarContenido(u"Destino del sonido"_s, id, [r](Contenido &x) { x.recorrido = r; });
			});
			a->setCheckable(true);
			a->setChecked(motor_.recorrido(c) == recorrido);
			grupo->addAction(a);
		}
		if (c.tipo == TipoContenido::EntradaAudio) {
			QAction *mesa = menu->addAction(u"Es la mesa de sonido"_s, this, [this, id] {
				acciones_.cambiar(u"Mesa de sonido"_s,
								  [id](Proyecto &p) { p.ponerMesa(p.mesa() == id ? QUuid() : id); });
			});
			mesa->setCheckable(true);
			mesa->setChecked(proyecto_->mesa() == id);
			QAction *ambiente = menu->addAction(u"Es el micrófono ambiente"_s, this, [this, id] {
				acciones_.cambiar(u"Micrófono ambiente"_s,
								  [id](Proyecto &p) { p.marcarAmbiente(p.ambiente() == id ? QUuid() : id); });
			});
			ambiente->setCheckable(true);
			ambiente->setChecked(proyecto_->ambiente() == id);
		}
		menu->addSeparator();
		QAction *mono = menu->addAction(u"Mono"_s, this, [this, id] {
			cambiarContenido(u"Mono o estéreo"_s, id, [](Contenido &x) { x.mono = !x.mono; });
		});
		mono->setCheckable(true);
		mono->setChecked(c.mono);

		const auto fila = [menu](const QString &rotulo, QWidget *control) {
			auto *caja = new QWidget;
			auto *en = new QHBoxLayout(caja);
			en->setContentsMargins(12, 4, 12, 4);
			en->addWidget(new QLabel(rotulo));
			en->addWidget(control, 1);
			auto *accion = new QWidgetAction(menu);
			accion->setDefaultWidget(caja);
			menu->addAction(accion);
		};
		auto *balance = new QSlider(Qt::Horizontal);
		balance->setObjectName(u"balance"_s);
		balance->setRange(0, 100);
		balance->setValue(qRound(c.balance * 100));
		balance->setMinimumWidth(130);
		fila(u"Balance  I"_s, balance);
		if (c.mono) {
			balance->setEnabled(false);
			auto *porque = menu->addAction(u"Con Mono no hay balance: suena igual a los dos lados."_s);
			porque->setObjectName(u"sinBalance"_s);
			porque->setEnabled(false);
		}
		auto *retraso = new QSpinBox;
		retraso->setObjectName(u"retraso"_s);
		retraso->setRange(0, retrasoAudioMaximoMs);
		retraso->setSuffix(u" ms"_s);
		retraso->setValue(c.retrasoAudioMs);
		fila(u"Retraso del audio"_s, retraso);
		// Entran en la bóveda al cerrar el menú, en un solo paso.
		connect(menu, &QMenu::aboutToHide, this, [this, id, balance, retraso] {
			const double b = balance->value() / 100.0;
			const int ms = retraso->value();
			cambiarContenido(u"Balance y retraso"_s, id, [b, ms](Contenido &x) {
				if (qRound(x.balance * 100) != qRound(b * 100))
					x.balance = b;
				x.retrasoAudioMs = ms;
			});
		}, Qt::QueuedConnection);
	}
	connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater, Qt::QueuedConnection);
	menu->popup(punto);
}
