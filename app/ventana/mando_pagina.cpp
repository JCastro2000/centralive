#include "mando_pagina.h"

#include "estilo.h"
#include "mando_control.h"
#include "teclado.h"
#include "ventana.h"

#include <QAbstractItemView>

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPointer>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

// El control, en vivo: para comprobar que todo llega y en su sitio.
class Dibujo : public QWidget {
public:
	Dibujo()
	{
		setObjectName(u"dibujoMando"_s);
		setFixedSize(520, 190);
	}
	void mostrar(const Mando::Estado &estado, int zonaMuerta, Mando::Tipo tipo)
	{
		if (estado == estado_ && zonaMuerta == zona_ && tipo == tipo_)
			return;
		estado_ = estado;
		zona_ = zonaMuerta;
		tipo_ = tipo;
		update();
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		using namespace Mando;
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		const QColor borde(0x5a, 0x5e, 0x68), fondo(0x10, 0x11, 0x14), vivo(Estilo::youtube.lighter(150)),
			claro(0xef, 0xf0, 0xf2);
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(0x23, 0x25, 0x2b));
		p.drawRoundedRect(rect(), 14, 14);
		const auto gatillo = [&](int x, double valor, const QString &nombre) {
			p.setPen(borde);
			p.setBrush(fondo);
			p.drawRoundedRect(QRect(x, 12, 110, 14), 4, 4);
			p.setPen(Qt::NoPen);
			p.setBrush(vivo);
			p.drawRoundedRect(QRectF(x, 12, 110 * valor, 14), 4, 4);
			p.setPen(claro);
			p.drawText(QRect(x, 27, 110, 16), Qt::AlignCenter, nombre);
		};
		const bool ps = tipo_ == Tipo::PlayStation;
		gatillo(24, estado_.zi, ps ? u"L2"_s : u"LT"_s);
		gatillo(386, estado_.zd, ps ? u"R2"_s : u"RT"_s);
		const auto boton = [&](int b, QPoint centro, const QString &texto, int radio = 12) {
			p.setPen(borde);
			p.setBrush(estado_.pulsado(b) ? vivo : fondo);
			p.drawEllipse(centro, radio, radio);
			p.setPen(estado_.pulsado(b) ? fondo : claro);
			p.drawText(QRect(centro.x() - 20, centro.y() - 9, 40, 18), Qt::AlignCenter, texto);
		};
		const auto palanca = [&](QPoint centro, double x, double y, int pulsar) {
			p.setPen(borde);
			p.setBrush(estado_.pulsado(pulsar) ? QColor(0x3d, 0x55, 0x49) : fondo);
			p.drawEllipse(centro, 40, 40);
			p.setPen(QPen(borde, 1, Qt::DashLine));
			p.setBrush(Qt::NoBrush);
			p.drawEllipse(QPointF(centro), 40.0 * zona_ / 100, 40.0 * zona_ / 100);
			p.setPen(Qt::NoPen);
			p.setBrush(vivo);
			p.drawEllipse(QPointF(centro.x() + 34 * x, centro.y() + 34 * y), 9, 9);
		};
		palanca({80, 100}, estado_.lx, estado_.ly, PalancaIzquierda);
		palanca({320, 140}, estado_.rx, estado_.ry, PalancaDerecha);
		boton(CrucetaArriba, {180, 118}, u"↑"_s, 11);
		boton(CrucetaAbajo, {180, 166}, u"↓"_s, 11);
		boton(CrucetaIzquierda, {156, 142}, u"←"_s, 11);
		boton(CrucetaDerecha, {204, 142}, u"→"_s, 11);
		boton(Norte, {440, 68}, ps ? u"△"_s : u"Y"_s);
		boton(Sur, {440, 124}, ps ? u"✕"_s : u"A"_s);
		boton(Oeste, {412, 96}, ps ? u"□"_s : u"X"_s);
		boton(Este, {468, 96}, ps ? u"○"_s : u"B"_s);
		boton(HombroIzquierdo, {160, 24}, ps ? u"L1"_s : u"LB"_s);
		boton(HombroDerecho, {360, 24}, ps ? u"R1"_s : u"RB"_s);
		boton(Atras, {228, 68}, u"⧉"_s);
		boton(Inicio, {292, 68}, u"≡"_s);
		boton(Guia, {260, 100}, u"●"_s);
	}

private:
	Mando::Estado estado_;
	int zona_ = 15;
	Mando::Tipo tipo_ = Mando::Tipo::Otro;
};

// Pide mover o pulsar cada cosa de un control y guarda la asignación.
class Ensenar : public QDialog {
public:
	Ensenar(QWidget *padre, Ventana &ventana, quint64 id, const QString &nombre)
		: QDialog(padre), ventana_(ventana), id_(id)
	{
		setObjectName(u"ensenarControl"_s);
		setWindowTitle(u"Enseñar este control"_s);
		setMinimumWidth(480);
		auto *en = new QVBoxLayout(this);
		auto *titulo = new QLabel(nombre);
		titulo->setStyleSheet(u"font-weight: 700;"_s);
		en->addWidget(titulo);
		pedido_ = new QLabel(u"Suelta las palancas, los gatillos y los botones, y pulsa «Empezar»."_s);
		pedido_->setObjectName(u"ensenarPedido"_s);
		pedido_->setWordWrap(true);
		pedido_->setStyleSheet(u"font-size: 17px;"_s);
		pedido_->setMinimumHeight(60);
		en->addWidget(pedido_);
		cuenta_ = new QLabel;
		cuenta_->setProperty("tenue", true);
		en->addWidget(cuenta_);
		auto *fila = new QHBoxLayout;
		const auto boton = [fila](const QString &texto, const QString &nombre, const char *clase = "") {
			auto *b = Estilo::boton(texto, clase);
			b->setObjectName(nombre);
			fila->addWidget(b);
			return b;
		};
		empezar_ = boton(u"Empezar"_s, u"ensenarEmpezar"_s, "claro");
		saltar_ = boton(u"Saltar (no lo tiene)"_s, u"ensenarSaltar"_s);
		atras_ = boton(u"Atrás"_s, u"ensenarAtras"_s);
		fila->addStretch();
		auto *cancelar = boton(u"Cancelar"_s, u"ensenarCancelar"_s);
		guardar_ = boton(u"Guardar"_s, u"ensenarGuardar"_s);
		en->addLayout(fila);
		connect(empezar_, &QPushButton::clicked, this, [this] {
			if (const MandoConectado *m = mando()) {
				leccion_.empezar(m->crudo);
				empezado_ = true;
				pintar();
			}
		});
		connect(saltar_, &QPushButton::clicked, this, [this] {
			leccion_.saltar();
			pintar();
		});
		connect(atras_, &QPushButton::clicked, this, [this] {
			leccion_.atras();
			pintar();
		});
		connect(cancelar, &QPushButton::clicked, this, &QDialog::reject);
		connect(guardar_, &QPushButton::clicked, this, &QDialog::accept);
		auto *reloj = new QTimer(this);
		connect(reloj, &QTimer::timeout, this, [this] {
			const MandoConectado *m = mando();
			if (!m) {
				pedido_->setText(u"El control se desconectó."_s);
				guardar_->setEnabled(false);
				return;
			}
			if (empezado_) {
				leccion_.mirar(m->crudo, relojMandos());
				pintar();
			}
		});
		reloj->start(16);
		pintar();
	}

	QString asignacion(const QString &guid, const QString &nombre) const { return leccion_.asignacion(guid, nombre); }

private:
	const MandoConectado *mando() const
	{
		if (const ControlMando *c = ventana_.mando())
			for (const MandoConectado &m : c->foto().mandos)
				if (m.id == id_)
					return &m;
		return nullptr;
	}
	void pintar()
	{
		const bool fin = empezado_ && leccion_.terminado();
		const auto &pasos = Mando::Ensenanza::pasos();
		if (fin)
			pedido_->setText(u"Listo. Pulsa «Guardar»."_s);
		else if (empezado_)
			pedido_->setText(leccion_.esperando() ? QString::fromUtf8(pasos.at(leccion_.paso()).texto)
												  : u"Suelta lo que estás tocando…"_s);
		cuenta_->setText(empezado_ ? u"Paso %1 de %2 · %3 enseñados"_s.arg(std::min(leccion_.paso() + 1, int(pasos.size())))
										 .arg(pasos.size())
										 .arg(leccion_.ensenadas())
								   : QString());
		empezar_->setVisible(!empezado_);
		saltar_->setEnabled(empezado_ && !fin);
		atras_->setEnabled(empezado_ && leccion_.paso() > 0);
		guardar_->setEnabled(empezado_ && leccion_.ensenadas() > 0);
	}

	Ventana &ventana_;
	quint64 id_;
	Mando::Ensenanza leccion_;
	bool empezado_ = false;
	QLabel *pedido_ = nullptr;
	QLabel *cuenta_ = nullptr;
	QPushButton *empezar_ = nullptr;
	QPushButton *saltar_ = nullptr;
	QPushButton *atras_ = nullptr;
	QPushButton *guardar_ = nullptr;
};

// Primero lo que trae un botón de fábrica; luego, el resto de las acciones del programa.
QList<std::pair<QString, QString>> accionesDeMando()
{
	QList<std::pair<QString, QString>> lista{
		{u"ptz:alternar"_s, {}},
		{u"lanzar"_s, u"Intercambiar lo que está al aire con el Previo"_s},
		{Mando::accionLento, u"Ir despacio mientras se mantiene"_s},
		{u"ptz:1"_s, {}},
		{u"ptz:2"_s, {}},
		{u"ptz:3"_s, {}},
		{u"ptz:4"_s, {}},
		{u"ptz:anterior"_s, {}},
		{u"ptz:siguiente"_s, {}},
		{u"ptz:seguir"_s, {}},
		{u"ptz:detener"_s, {}},
		{Mando::accionArriba, u"Mover despacio hacia arriba"_s},
		{Mando::accionAbajo, u"Mover despacio hacia abajo"_s},
		{Mando::accionIzquierda, u"Mover despacio a la izquierda"_s},
		{Mando::accionDerecha, u"Mover despacio a la derecha"_s}};
	for (auto &[id, nombre] : lista)
		if (nombre.isEmpty())
			nombre = nombreDeAccion(id);
	for (const AccionTeclado &a : accionesDeTeclado())
		if (std::ranges::none_of(lista, [&a](const auto &par) { return par.first == a.id; }))
			lista.append({a.id, a.nombre});
	return lista;
}

class Pagina : public QWidget {
public:
	Pagina(Ventana &ventana, QJsonObject &mando)
		: ventana_(ventana), destino_(mando), ajustes_(Mando::Ajustes::deJson(mando))
	{
		auto *en = new QVBoxLayout(this);
		en->setContentsMargins(0, 0, 0, 0);
		en->setSpacing(8);
		const auto linea = [en](const QString &nombre, bool tenue) {
			auto *l = new QLabel;
			l->setObjectName(nombre);
			l->setWordWrap(true);
			if (tenue)
				l->setProperty("tenue", true);
			en->addWidget(l);
			return l;
		};
		linea(u"sinX360ce"_s, true)
			->setText(u"El programa lee el control directamente, por cable o Bluetooth: ya no hace falta x360ce ni "
					  "abrir nada antes. Puedes conectarlo cuando quieras."_s);
		estado_ = linea(u"estadoMando"_s, false);
		estado_->setStyleSheet(u"font-weight: 700;"_s);
		problema_ = linea(u"problemaMando"_s, false);
		problema_->setStyleSheet(u"color: #ffb454; font-weight: 600;"_s);
		dibujo_ = new Dibujo;
		en->addWidget(dibujo_);

		auto *fila = new QHBoxLayout;
		ensenar_ = Estilo::boton(u"Enseñar este control…"_s, "",
								 u"Para un control que no se reconoce o que responde mal"_s);
		ensenar_->setObjectName(u"ensenarMando"_s);
		olvidar_ = Estilo::boton(u"Olvidar lo enseñado"_s);
		olvidar_->setObjectName(u"olvidarMando"_s);
		fila->addWidget(ensenar_);
		fila->addWidget(olvidar_);
		fila->addStretch();
		en->addLayout(fila);
		connect(ensenar_, &QPushButton::clicked, this, [this] { ensenar(); });
		connect(olvidar_, &QPushButton::clicked, this, [this] {
			if (const MandoConectado *m = objetivo()) {
				ajustes_.ensenados.remove(m->guid);
				guardarEnsenados();
			}
		});

		auto *forma = new QFormLayout;
		en->addLayout(forma);
		cual_ = new QComboBox;
		cual_->setObjectName(u"controlElegido"_s);
		forma->addRow(u"Control que manda"_s, cual_);
		connect(cual_, &QComboBox::activated, this, [this] {
			ajustes_.elegido = cual_->currentData().toString();
			anotar();
		});
		const auto casilla = [&](const QString &texto, const QString &nombre, bool &valor) {
			auto *c = new QCheckBox(texto);
			c->setObjectName(nombre);
			c->setChecked(valor);
			connect(c, &QCheckBox::toggled, this, [this, &valor](bool si) {
				valor = si;
				anotar();
			});
			forma->addRow(c);
		};
		const auto numero = [&](const QString &rotulo, const QString &nombre, int minimo, int maximo, int &valor,
								const QString &sufijo = {}) {
			auto *n = new QSpinBox;
			n->setObjectName(nombre);
			n->setRange(minimo, maximo);
			n->setSuffix(sufijo);
			n->setValue(valor);
			connect(n, &QSpinBox::valueChanged, this, [this, &valor](int v) {
				valor = v;
				anotar();
			});
			forma->addRow(rotulo, n);
		};
		casilla(u"Usarlo aunque haya otro programa delante"_s, u"mandoSegundoPlano"_s, ajustes_.segundoPlano);
		numero(u"Zona muerta de las palancas"_s, u"mandoZonaMuerta"_s, 3, 50, ajustes_.zonaMuerta, u" %"_s);
		auto *curva = new QDoubleSpinBox;
		curva->setObjectName(u"mandoCurva"_s);
		curva->setRange(1, 4);
		curva->setSingleStep(0.25);
		curva->setValue(ajustes_.curva);
		curva->setToolTip(u"1: la velocidad sigue a la palanca. Más alto: más fino cerca del centro."_s);
		connect(curva, &QDoubleSpinBox::valueChanged, this, [this](double v) {
			ajustes_.curva = v;
			anotar();
		});
		forma->addRow(u"Suavidad cerca del centro"_s, curva);
		numero(u"Velocidad máxima"_s, u"mandoVelocidad"_s, 1, Visca::velocidadPanMaxima, ajustes_.velocidad);
		numero(u"Velocidad lenta y de la cruceta"_s, u"mandoVelocidadLenta"_s, 1, Visca::velocidadPanMaxima,
			   ajustes_.velocidadLenta);
		numero(u"Velocidad máxima del zoom"_s, u"mandoVelocidadZoom"_s, 0, 7, ajustes_.velocidadZoom);
		casilla(u"Mover con la palanca derecha"_s, u"mandoPalancaDerecha"_s, ajustes_.palancaDerecha);
		casilla(u"Invertir arriba y abajo"_s, u"mandoInvertirVertical"_s, ajustes_.invertirVertical);
		casilla(u"Invertir izquierda y derecha"_s, u"mandoInvertirHorizontal"_s, ajustes_.invertirHorizontal);
		casilla(u"Cambiar los gatillos (izquierdo acerca)"_s, u"mandoCambiarGatillos"_s, ajustes_.cambiarGatillos);

		auto *titulo = new QLabel(u"Qué hace cada botón"_s);
		titulo->setStyleSheet(u"font-weight: 700;"_s);
		en->addWidget(titulo);
		auto *nota = new QLabel(u"Pulsa «Aprender» y después el botón del control. De fábrica solo dos cambian lo que "
								"está al aire: el de arriba a la derecha (general y PTZ) y el de arriba a la "
								"izquierda (Previo)."_s);
		nota->setProperty("tenue", true);
		nota->setWordWrap(true);
		en->addWidget(nota);
		for (const auto &[accion, nombre] : accionesDeMando()) {
			auto *caja = new QWidget;
			caja->setObjectName(u"mando_"_s + accion);
			auto *h = new QHBoxLayout(caja);
			h->setContentsMargins(0, 0, 0, 0);
			h->addWidget(new QLabel(nombre), 1);
			auto *puesto = new QLabel;
			puesto->setObjectName(u"botonMando"_s);
			puesto->setProperty("tenue", true);
			h->addWidget(puesto);
			puestos_.insert(accion, puesto);
			auto *aprender = Estilo::boton(u"Aprender"_s);
			aprender->setObjectName(u"aprenderMando"_s);
			connect(aprender, &QPushButton::clicked, this, [this, accion] { this->aprender(accion); });
			h->addWidget(aprender);
			auto *quitar = Estilo::boton(u"Quitar"_s);
			quitar->setObjectName(u"quitarMando"_s);
			connect(quitar, &QPushButton::clicked, this, [this, accion] {
				dejarDeAprender();
				ajustes_.quitar(accion);
				anotar();
				llenar();
			});
			h->addWidget(quitar);
			en->addWidget(caja);
		}
		llenar();
		auto *reloj = new QTimer(this);
		connect(reloj, &QTimer::timeout, this, [this] { mirar(); });
		reloj->start(33);
		mirar();
	}

	~Pagina() override { dejarDeAprender(); }

protected:
	void hideEvent(QHideEvent *) override
	{
		dejarDeAprender();
		llenar();
	}

private:
	void anotar() { destino_ = ajustes_.aJson(); }

	void dejarDeAprender()
	{
		if (ventana_.mando())
			ventana_.mando()->aprender({});
	}

	void aprender(const QString &accion)
	{
		llenar();
		ControlMando *c = ventana_.mando();
		if (!c || c->foto().mandos.isEmpty()) {
			puestos_[accion]->setText(u"No hay ningún control conectado."_s);
			return;
		}
		puestos_[accion]->setText(u"Pulsa un botón del control…"_s);
		c->aprender([esta = QPointer<Pagina>(this), accion](int boton) {
			if (!esta)
				return;
			esta->ajustes_.asignar(boton, accion);
			esta->anotar();
			esta->llenar();
		});
	}

	Mando::Tipo tipo() const
	{
		const MandoConectado *m = ventana_.mando() ? ventana_.mando()->mandoActual() : nullptr;
		return m ? m->tipo : Mando::Tipo::Otro;
	}

	void llenar()
	{
		const Mando::Tipo t = tipo();
		for (auto it = puestos_.constBegin(); it != puestos_.constEnd(); ++it) {
			QStringList nombres;
			for (const int b : ajustes_.botonesDe(it.key()))
				nombres.append(Mando::nombreDeBoton(b, t));
			it.value()->setText(nombres.isEmpty() ? u"Sin botón"_s : nombres.join(u" y "_s));
		}
		tipo_ = t;
	}

	// El que se enseña u olvida: el elegido; si no, el que no se reconoce; si no, el que manda.
	const MandoConectado *objetivo() const
	{
		const ControlMando *c = ventana_.mando();
		if (!c)
			return nullptr;
		for (const MandoConectado &m : c->foto().mandos)
			if (ajustes_.elegido.isEmpty() ? !m.reconocido : m.clave == ajustes_.elegido)
				return &m;
		return c->mandoActual();
	}

	void ensenar()
	{
		const MandoConectado *m = objetivo();
		if (!m)
			return;
		const QString guid = m->guid, nombre = m->nombre;
		dejarDeAprender();
		Ensenar d(this, ventana_, m->id, nombre);
		if (d.exec() != QDialog::Accepted)
			return;
		const QString asignacion = d.asignacion(guid, nombre);
		if (asignacion.isEmpty())
			return;
		ajustes_.ensenados.insert(guid, asignacion);
		guardarEnsenados();
	}

	// Lo enseñado vale ya, sin esperar a «Aplicar»: se guarda sobre lo que hay puesto.
	void guardarEnsenados()
	{
		anotar();
		Configuracion c = ventana_.configuracion();
		Mando::Ajustes puestos = Mando::Ajustes::deJson(c.mando);
		puestos.ensenados = ajustes_.ensenados;
		c.mando = puestos.aJson();
		const QString error = ventana_.guardarMando(c.mando);
		if (!error.isEmpty())
			problema_->setText(error);
	}

	void mirar()
	{
		const ControlMando *c = ventana_.mando();
		const FotoMandos foto = c ? c->foto() : FotoMandos();
		const QString texto = c ? c->texto() : QString();
		estado_->setText(!texto.isEmpty() ? u"Conectado: "_s + texto
										  : u"No hay ningún control conectado. Se detecta solo al enchufarlo o "
											"emparejarlo."_s);
		const QString problema = c ? c->problema() : u"El control de juego no está disponible en este momento."_s;
		problema_->setText(problema);
		problema_->setVisible(!problema.isEmpty());

		QList<std::pair<QString, QString>> opciones{{u"Automático (el que se tocó de último)"_s, QString()}};
		QStringList claves;
		for (const MandoConectado &m : foto.mandos)
			if (!claves.contains(m.clave)) {
				claves.append(m.clave);
				opciones.append({m.nombre, m.clave});
			}
		if (!ajustes_.elegido.isEmpty() && !claves.contains(ajustes_.elegido))
			opciones.append({u"El elegido (no está conectado)"_s, ajustes_.elegido});
		if (opciones != opciones_ && !cual_->view()->isVisible()) {
			opciones_ = opciones;
			cual_->clear();
			for (const auto &[nombre, clave] : std::as_const(opciones))
				cual_->addItem(nombre, clave);
			cual_->setCurrentIndex(std::max(0, cual_->findData(ajustes_.elegido)));
		}
		const MandoConectado *m = c ? c->mandoActual() : nullptr;
		dibujo_->mostrar(m ? m->estado : Mando::Estado(), ajustes_.zonaMuerta, tipo());
		const MandoConectado *o = objetivo();
		ensenar_->setEnabled(o);
		olvidar_->setVisible(o && ajustes_.ensenados.contains(o->guid));
		if (tipo() != tipo_)
			llenar();
	}

	Ventana &ventana_;
	QJsonObject &destino_;
	Mando::Ajustes ajustes_;
	Mando::Tipo tipo_ = Mando::Tipo::Otro;
	QList<std::pair<QString, QString>> opciones_;
	QHash<QString, QLabel *> puestos_;
	QLabel *estado_ = nullptr;
	QLabel *problema_ = nullptr;
	Dibujo *dibujo_ = nullptr;
	QComboBox *cual_ = nullptr;
	QPushButton *ensenar_ = nullptr;
	QPushButton *olvidar_ = nullptr;
};

} // namespace

QWidget *crearPaginaMando(Ventana &ventana, QJsonObject &mando)
{
	return new Pagina(ventana, mando);
}
