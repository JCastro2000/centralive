#include "culto_panel.h"

#include "biblia_panel.h"
#include "camara_control.h"
#include "dialogos.h"
#include "estilo.h"
#include "letra_panel.h"
#include "patente.h"

#include <QAction>
#include <QComboBox>
#include <QDialog>
#include <QFile>
#include <QFontMetrics>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

QString fechaCorta(const QDate &f)
{
	return f.isValid() ? f.toString(u"dd-MM-yyyy"_s) : u"sin fecha"_s;
}

} // namespace

PanelCulto::PanelCulto(EntornoCulto entorno)
	: entorno_(std::move(entorno)), ejecutor_(*this, [this] { return reloj_.elapsed(); })
{
	setObjectName(u"culto"_s);
	reloj_.start();
	auto *todo = new QVBoxLayout(this);
	todo->setContentsMargins(0, 0, 0, 0);
	todo->setSpacing(4);

	auto *arriba = new QHBoxLayout;
	arriba->setSpacing(4);
	ordenes_ = new QComboBox;
	ordenes_->setObjectName(u"ordenes"_s);
	ordenes_->setFocusPolicy(Qt::NoFocus);
	ordenes_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	arriba->addWidget(ordenes_, 1);
	auto *engranaje = Estilo::botonIcono(Estilo::Icono::ajustes, u"Órdenes, lectura de fotos y automatizaciones"_s);
	engranaje->setObjectName(u"cultoAjustes"_s);
	engranaje->setStyleSheet(u"QPushButton::menu-indicator { image: none; width: 0; }"_s);
	menu_ = new QMenu(this);
	menu_->setObjectName(u"menuCulto"_s);
	engranaje->setMenu(menu_);
	connect(menu_, &QMenu::aboutToShow, this, [this] { menuOrden(); });
	arriba->addWidget(engranaje);
	todo->addLayout(arriba);

	campo_ = new QLineEdit;
	campo_->setObjectName(u"cultoCampo"_s);
	campo_->setPlaceholderText(u"Agregar: himno, cita o texto"_s);
	campo_->setFocusPolicy(Qt::ClickFocus);
	todo->addWidget(campo_);
	connect(campo_, &QLineEdit::returnPressed, this, [this] {
		agregarEscrito(campo_->text());
		campo_->clear();
	});

	aviso_ = new QLabel;
	aviso_->setObjectName(u"cultoAviso"_s);
	aviso_->setWordWrap(true);
	aviso_->setTextFormat(Qt::PlainText);
	aviso_->setStyleSheet(u"color: #ffb454;"_s);
	aviso_->hide();
	todo->addWidget(aviso_);

	lista_ = new QListWidget;
	lista_->setObjectName(u"cultoLista"_s);
	lista_->setFocusPolicy(Qt::NoFocus);
	lista_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	lista_->setTextElideMode(Qt::ElideRight);
	lista_->setDragDropMode(QAbstractItemView::InternalMove);
	lista_->setContextMenuPolicy(Qt::CustomContextMenu);
	lista_->setMinimumHeight(60);
	lista_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Ignored);
	lista_->setStyleSheet(u"QListWidget { background: transparent; border: 0; }"
						  "QListWidget::item { border: 1px solid #3b3e46; border-radius: 4px;"
						  " padding: 1px 6px; margin-bottom: 1px; }"
						  "QListWidget::item:selected { background: #23784a; border-color: #9a9da5; }"_s);
	todo->addWidget(lista_, 1);
	// Tras soltar lo arrastrado, el orden de la lista pasa al proyecto.
	connect(
		lista_->model(), &QAbstractItemModel::rowsMoved, this,
		[this] {
			if (!listando_)
				ordenDeFila();
		},
		Qt::QueuedConnection);
	connect(lista_, &QListWidget::itemDoubleClicked, this,
			[this](QListWidgetItem *item) { irA(lista_->row(item)); });
	connect(lista_, &QListWidget::customContextMenuRequested, this, [this](const QPoint &p) {
		if (const QListWidgetItem *item = lista_->itemAt(p))
			menuPunto(lista_->row(item), lista_->viewport()->mapToGlobal(p));
	});

	roles_ = new QLabel;
	roles_->setObjectName(u"cultoRoles"_s);
	roles_->setWordWrap(true);
	roles_->setStyleSheet(u"color: #ffb454;"_s);
	roles_->hide();
	todo->addWidget(roles_);

	marcha_ = new QWidget;
	marcha_->setObjectName(u"cultoMarcha"_s);
	auto *en = new QHBoxLayout(marcha_);
	en->setContentsMargins(0, 0, 0, 0);
	paso_ = new QLabel;
	paso_->setObjectName(u"cultoPaso"_s);
	paso_->setWordWrap(true);
	paso_->setStyleSheet(u"color: #6db3f2; font-weight: 700;"_s);
	en->addWidget(paso_, 1);
	auto *parar = Estilo::boton(u"Detener"_s, "claro", u"Detiene la automatización (Escape)"_s);
	parar->setObjectName(u"cultoDetener"_s);
	connect(parar, &QPushButton::clicked, this, [this] { detener(); });
	en->addWidget(parar);
	marcha_->hide();
	todo->addWidget(marcha_);

	viene_ = new QLabel;
	viene_->setObjectName(u"cultoViene"_s);
	viene_->setTextFormat(Qt::PlainText);
	viene_->setProperty("tenue", true);
	viene_->setMinimumWidth(1);
	viene_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	todo->addWidget(viene_);

	auto *abajo = new QHBoxLayout;
	abajo->setSpacing(4);
	anterior_ = Estilo::boton(u"Anterior"_s);
	anterior_->setObjectName(u"cultoAnterior"_s);
	siguiente_ = Estilo::boton(u"Siguiente"_s, "claro");
	siguiente_->setObjectName(u"cultoSiguiente"_s);
	volver_ = Estilo::boton(u"Volver"_s, "", u"Vuelve a donde estabas antes de saltar"_s);
	volver_->setObjectName(u"cultoVolver"_s);
	// Las automatizaciones van en la misma fila: la lista necesita el alto.
	acciones_ = Estilo::boton(u"Acciones"_s);
	acciones_->setObjectName(u"cultoAcciones"_s);
	for (QPushButton *b : {anterior_, siguiente_, volver_, acciones_}) {
		b->setStyleSheet(u"QPushButton { padding-left: 2px; padding-right: 2px; }"
						 "QPushButton::menu-indicator { image: none; width: 0; }"_s);
		abajo->addWidget(b, 1);
	}
	acciones_->hide();
	todo->addLayout(abajo);
	connect(anterior_, &QPushButton::clicked, this, [this] { avanzar(-1); });
	connect(siguiente_, &QPushButton::clicked, this, [this] { avanzar(1); });
	connect(volver_, &QPushButton::clicked, this, [this] { volver(); });

	connect(ordenes_, &QComboBox::activated, this, [this](int i) {
		const QUuid id = ordenes_->itemData(i).toUuid();
		cambiarCulto(u"Cambiar de orden"_s, [id](Culto &c) { c.actual = id; });
	});
	pulso_.setInterval(100);
	connect(&pulso_, &QTimer::timeout, this, [this] { ejecutor_.pulso(); });
	ejecutor_.alCambiar = [this] {
		if (!ejecutor_.corriendo()) {
			pulso_.stop();
			huellaPuesta_ = alAire();
		}
		pintar();
	};
	ejecutor_.alTerminar = [this](const QString &motivo) {
		if (!motivo.isEmpty()) {
			aviso_->setText(motivo);
			aviso_->show();
			entorno_.avisar(motivo);
		}
	};
	conectarCamara();
}

void PanelCulto::conectarCamara()
{
	ControlPtz &camara = entorno_.camara;
	const auto memoriaDe = [this](const QString &nombre) {
		const QJsonObject &hay = entorno_.configuracion().ptzPosiciones;
		for (auto it = hay.constBegin(); it != hay.constEnd(); ++it)
			if (it.value().toString() == nombre)
				return it.key().toInt();
		return -1;
	};
	posiciones = [this] {
		QStringList nombres;
		for (const QJsonValue &v : entorno_.configuracion().ptzPosiciones)
			nombres.append(v.toString());
		return nombres;
	};
	irAPosicion = [this, &camara, memoriaDe](const QString &nombre) {
		const int memoria = memoriaDe(nombre);
		if (memoria < 0)
			return u"no hay ninguna posición «%1» guardada."_s.arg(nombre);
		mirarPtz();
		// Que no empiece a moverse mientras el fundido todavía la enseña.
		const qint64 falta = salePtz_ - reloj_.elapsed();
		camara.irSola(memoria, falta > 0 ? int(falta) + ControlPtz::cambioMs : 0);
		return QString();
	};
	camaraQuieta = [&camara] { return camara.quieta(); };
	camaraAusente = [&camara] {
		return camara.configurada() ? QString() : u"la cámara PTZ no está configurada."_s;
	};
	falloCamara = [&camara] { return camara.fallo(); };
	topeCamara = [this] {
		const qint64 espera = entorno_.configuracion().ptzEsperaS * 1000;
		return std::max(2 * espera, espera + 5000) + 5000;
	};
	// Mientras la usa una automatización, solo sigue si ella lo pide.
	seguimiento = [&camara](bool reanudar) { return camara.seguimientoSolo(reanudar); };
	tomarCamara = [&camara] { camara.pausarSeguimiento(); };
	camara.alIntervenir = [this](const QString &motivo) {
		if (ejecutor_.usaCamara())
			ejecutor_.interrumpir(motivo + u'.');
	};
	camara.retener = [this] { return ejecutor_.usaCamara(); };
	// La general que pone la cámara no es un cambio del operador.
	camara.alSustituir = [this](const std::function<void()> &cambio) {
		const bool suyo = indice_ >= 0 && alAire() == huellaPuesta_;
		ejecutor_.ajeno(cambio);
		if (suyo)
			huellaPuesta_ = alAire();
	};
}

void PanelCulto::mirarPtz()
{
	const bool hay = ptzAlAire();
	if (habiaPtz_ && !hay) {
		int ms = 0;
		for (const Salida &s : proyecto().salidas())
			if (entorno_.motor.ultimaTransicion(s.id) != Transicion::Corte)
				ms = std::max(ms, entorno_.motor.duracionDeFundido(s.id));
		// Tras un corte solo se espera a que la general esté en pantalla.
		salePtz_ = reloj_.elapsed() + std::max(ms, 1);
	}
	habiaPtz_ = hay;
}

QString PanelCulto::arrancar(const QUuid &automatizacion)
{
	entorno_.camara.olvidarFallo();
	mirarPtz();
	return ejecutor_.empezar(culto_, automatizacion);
}

void PanelCulto::reiniciar()
{
	ejecutor_.cancelar();
	pulso_.stop();
	for (const QPointer<QDialog> &d : std::as_const(ventanas_))
		if (d)
			d->close();
	ventanas_.clear();
	indice_ = antes_ = -1;
	parte_ = 0;
	puntoId_ = QUuid();
	huellaPuesta_.clear();
	letra_ = {};
	leido_ = {};
	culto_ = {};
	habiaPtz_ = false;
	salePtz_ = -1;
	pintado_.clear();
	botonesPintados_.clear();
	aviso_->hide();
}

void PanelCulto::refrescar()
{
	if (proyecto().culto() != leido_) {
		leido_ = proyecto().culto();
		culto_ = Culto::deJson(leido_);
		// El punto en el que se estaba se sigue por su id: pudo moverse.
		if (indice_ >= 0) {
			const OrdenCulto *o = actual();
			int ahora = -1;
			for (int i = 0; o && i < o->puntos.size(); ++i)
				if (o->puntos.at(i).id == puntoId_)
					ahora = i;
			indice_ = ahora;
			antes_ = -1;
			if (ahora < 0)
				parte_ = 0;
		}
	}
	mirarPtz();
	listar();
	pintar();
}

void PanelCulto::cambiarCulto(const QString &accion, const std::function<void(Culto &)> &modificar)
{
	Culto nuevo = culto_;
	modificar(nuevo);
	if (nuevo == culto_)
		return;
	const QJsonObject json = nuevo.aJson();
	entorno_.cambiar(accion, [&json](Proyecto &p) { p.ponerCulto(json); });
	refrescar();
}

const Punto *PanelCulto::puntoEn(int i) const
{
	const OrdenCulto *o = actual();
	return o && i >= 0 && i < o->puntos.size() ? &o->puntos.at(i) : nullptr;
}

QString PanelCulto::nombreDe(const Punto &p) const
{
	switch (p.tipo) {
	case TipoPunto::Himno: {
		const Himno *h = entorno_.lateral.himnos().himnario().buscar(p.himno);
		return u"Himno %1"_s.arg(p.himno) + (h ? u" · "_s + h->titulo : QString());
	}
	case TipoPunto::Lectura: return p.texto;
	case TipoPunto::Entrada: {
		const Entrada *e = proyecto().buscar(p.entrada);
		return e ? e->nombre : p.texto;
	}
	case TipoPunto::Automatizacion: {
		const Automatizacion *a = culto_.automatizacion(p.automatizacion);
		return u"▶ "_s + (a ? a->nombre : p.texto);
	}
	case TipoPunto::Texto: break;
	}
	return p.texto;
}

QString PanelCulto::faltaEntrada(const QUuid &id) const
{
	const Entrada *e = proyecto().buscar(id);
	if (!e)
		return u"la entrada ya no está en la bóveda."_s;
	const auto mira = [](const Contenido &c) {
		if (esArchivo(c.tipo) && !QFile::exists(c.dato))
			return u"falta el archivo «%1»."_s.arg(c.dato.section(u'/', -1));
		for (const Elemento &x : c.elementos)
			if (x.activo && !QFile::exists(x.ruta))
				return u"falta el archivo «%1»."_s.arg(x.ruta.section(u'/', -1));
		return QString();
	};
	QString motivo = mira(e->contenido);
	for (int i = 0; motivo.isEmpty() && i < e->piezas.size(); ++i)
		motivo = mira(e->piezas.at(i).contenido);
	return motivo;
}

QList<std::pair<Cita, int>> PanelCulto::trozosDe(const QString &texto) const
{
	QList<std::pair<Cita, int>> lista;
	const Biblia *b = entorno_.lateral.biblia().elegida();
	std::optional<Cita> c = leerCita(texto);
	if (!b || !c || (c->hasta && c->hasta < c->versiculo))
		return lista;
	int hasta = c->hasta ? c->hasta : c->versiculo;
	if (citaDeCapitulo(texto)) {
		c->versiculo = 1;
		hasta = b->ultimo(c->libro, c->capitulo);
	}
	if (!b->hay(*c) || hasta > b->ultimo(c->libro, c->capitulo))
		return lista;
	for (int v = b->comienzo(c->libro, c->capitulo, c->versiculo); v > 0 && v <= hasta;
		 v = b->fin(c->libro, c->capitulo, v) + 1) {
		const int cuantos = int(trocear(b->texto(c->libro, c->capitulo, v)).size());
		for (int t = 0; t < cuantos; ++t)
			lista.append({{c->libro, c->capitulo, v, 0}, t});
	}
	return lista;
}

QString PanelCulto::faltaAutomatizacion(const QUuid &id) const
{
	QString motivo;
	const QList<Paso> pasos = pasosSeguidos(culto_, id, &motivo);
	for (int i = 0; motivo.isEmpty() && i < pasos.size(); ++i)
		if (const QString falta = noDisponible(*this, pasos.at(i)); !falta.isEmpty())
			motivo = u"«%1» no está disponible: %2."_s.arg(culto_.automatizacion(id)->nombre, falta);
	return motivo;
}

QString PanelCulto::falta(const Punto &p)
{
	switch (p.tipo) {
	case TipoPunto::Texto: return {};
	case TipoPunto::Himno: {
		if (!entorno_.lateral.himnos().himnario().buscar(p.himno))
			return u"el himno %1 no está en el himnario."_s.arg(p.himno);
		return p.automatizacion.isNull() ? QString() : faltaAutomatizacion(p.automatizacion);
	}
	case TipoPunto::Lectura:
		if (!entorno_.lateral.biblia().elegida())
			return u"no hay ninguna Biblia importada."_s;
		return trozosDe(p.texto).isEmpty() ? u"«%1» no está en esta Biblia."_s.arg(p.texto) : QString();
	case TipoPunto::Entrada: return faltaEntrada(p.entrada);
	case TipoPunto::Automatizacion: return faltaAutomatizacion(p.automatizacion);
	}
	return {};
}

int PanelCulto::partes(const Punto &p) const
{
	if (p.tipo == TipoPunto::Himno) {
		const Himno *h = entorno_.lateral.himnos().himnario().buscar(p.himno);
		return h ? std::max<int>(1, int(partesDe(*h).size())) : 1;
	}
	if (p.tipo == TipoPunto::Lectura)
		return std::max<int>(1, int(trozosDe(p.texto).size()));
	return 1;
}

QList<QUuid> PanelCulto::salidasDe(DestinoCulto destino, const Destinos &habitual) const
{
	const QUuid pantalla = proyecto().buscarSalida(culto_.roles.pantalla) ? culto_.roles.pantalla : Salidas::sala;
	switch (destino) {
	case DestinoCulto::Habitual: break;
	case DestinoCulto::YouTube: return {Salidas::youtube};
	case DestinoCulto::Sala: return {Salidas::sala};
	case DestinoCulto::Ambas: return {Salidas::youtube, Salidas::sala};
	case DestinoCulto::Pantalla: return {pantalla};
	}
	return QList<QUuid>(habitual.begin(), habitual.end());
}

QList<QUuid> PanelCulto::salidasDeLetra(DestinoCulto destino) const
{
	const QList<QUuid> casillas = entorno_.lateral.destinos();
	return salidasDe(destino, Destinos(casillas.begin(), casillas.end()));
}

void PanelCulto::ponerLetra(const Letra &letra, const QList<QUuid> &salidas)
{
	letra_ = letra;
	entorno_.motor.ponerLetra(letra, salidas);
}

void PanelCulto::quitarMiLetra()
{
	// La que haya, del orden o de un panel: taparía lo que viene.
	if (entorno_.motor.hayLetra())
		entorno_.motor.quitarLetra();
	letra_ = {};
}

QString PanelCulto::ponerHimno(int numero, int parte, const QList<QUuid> &salidas)
{
	const Himno *h = entorno_.lateral.himnos().himnario().buscar(numero);
	const QList<Parte> lista = h ? partesDe(*h) : QList<Parte>();
	if (lista.isEmpty())
		return u"el himno %1 no está en el himnario."_s.arg(numero);
	if (salidas.isEmpty())
		return u"marca al menos un destino para la letra: Sala o YouTube."_s;
	const int i = std::clamp<int>(parte, 0, int(lista.size()) - 1);
	ponerLetra({lista.at(i).texto, u"Himno %1 · %2 de %3"_s.arg(numero).arg(i + 1).arg(lista.size())}, salidas);
	return {};
}

QString PanelCulto::ponerCita(const QString &cita, int trozo, const QList<QUuid> &salidas)
{
	const QList<std::pair<Cita, int>> lista = trozosDe(cita);
	if (lista.isEmpty())
		return u"«%1» no está en la Biblia elegida."_s.arg(cita);
	if (salidas.isEmpty())
		return u"marca al menos un destino para la letra: Sala o YouTube."_s;
	const auto &[c, t] = lista.at(std::clamp<int>(trozo, 0, int(lista.size()) - 1));
	const Biblia *b = entorno_.lateral.biblia().elegida();
	const QStringList trozos = trocear(b->texto(c.libro, c.capitulo, c.versiculo));
	QString pie = nombreDeCita(c.libro, c.capitulo, c.versiculo, b->fin(c.libro, c.capitulo, c.versiculo));
	if (entorno_.lateral.biblia().conVersion())
		pie += u" · "_s + b->nombre;
	if (trozos.size() > 1)
		pie += u" · %1 de %2"_s.arg(t + 1).arg(trozos.size());
	ponerLetra({trozos.value(t), pie}, salidas);
	return {};
}

bool PanelCulto::ponerParte(const Punto &p, int parte)
{
	const QList<QUuid> salidas = salidasDeLetra(p.destino);
	const QString motivo = p.tipo == TipoPunto::Himno ? ponerHimno(p.himno, parte, salidas)
													  : ponerCita(p.texto, parte, salidas);
	if (motivo.isEmpty())
		return true;
	aviso_->setText(motivo);
	aviso_->show();
	return false;
}

bool PanelCulto::poner(int indice, int parte)
{
	const Punto *encontrado = puntoEn(indice);
	if (!encontrado)
		return false;
	const Punto p = *encontrado;
	if (ejecutor_.corriendo()) {
		aviso_->setText(u"Hay una automatización en marcha: espera o pulsa Escape."_s);
		aviso_->show();
		return false;
	}
	if (const QString motivo = falta(p); !motivo.isEmpty()) {
		aviso_->setText(u"«%1» no se puede lanzar: %2"_s.arg(nombreDe(p), motivo));
		aviso_->show();
		return false;
	}
	aviso_->hide();
	const bool nuevo = p.id != puntoId_ || indice_ < 0;
	const bool conAutomatizacion =
		p.tipo == TipoPunto::Automatizacion || (p.tipo == TipoPunto::Himno && !p.automatizacion.isNull() && nuevo);
	if (conAutomatizacion) {
		if (p.tipo == TipoPunto::Automatizacion)
			quitarMiLetra();
		contexto_ = p.himno;
		destinoContexto_ = p.destino;
		deOrden_ = true;
		const QString motivo = arrancar(p.automatizacion);
		if (!motivo.isEmpty()) {
			deOrden_ = false;
			contexto_ = 0;
			aviso_->setText(u"«%1» no empezó. %2"_s.arg(nombreDe(p), motivo));
			aviso_->show();
			return false;
		}
		if (ejecutor_.corriendo())
			pulso_.start();
	} else if (p.tipo == TipoPunto::Himno || p.tipo == TipoPunto::Lectura) {
		if (!ponerParte(p, parte))
			return false;
	} else if (p.tipo == TipoPunto::Entrada) {
		quitarMiLetra();
		const QList<QUuid> salidas = salidasDe(p.destino, {});
		const bool bien = p.destino == DestinoCulto::Habitual
							  ? entorno_.sesion().lanzar(p.entrada)
							  : entorno_.sesion().lanzar(p.entrada, Destinos(salidas.begin(), salidas.end()));
		if (!bien) {
			aviso_->setText(u"«%1» no se pudo lanzar."_s.arg(nombreDe(p)));
			aviso_->show();
			return false;
		}
	} else {
		quitarMiLetra();
	}
	indice_ = indice;
	parte_ = parte;
	puntoId_ = p.id;
	huellaPuesta_ = alAire();
	refrescar();
	return true;
}

void PanelCulto::irA(int i)
{
	const int estaba = indice_;
	// Volver a pulsar el mismo punto lo empieza de nuevo.
	puntoId_ = QUuid();
	const QUuid id = estaba >= 0 && puntoEn(estaba) ? puntoEn(estaba)->id : QUuid();
	if (!poner(i, 0))
		puntoId_ = id;
	else if (estaba >= 0 && estaba != i)
		antes_ = estaba;
	pintar();
}

void PanelCulto::volver()
{
	if (antes_ >= 0)
		irA(antes_);
}

void PanelCulto::avanzar(int sentido)
{
	const OrdenCulto *o = actual();
	if (!o || o->puntos.isEmpty())
		return;
	if (ejecutor_.corriendo()) {
		aviso_->setText(u"Hay una automatización en marcha: espera o pulsa Escape."_s);
		aviso_->show();
		return;
	}
	if (const Punto *p = puntoEn(indice_)) {
		if ((p->tipo == TipoPunto::Himno || p->tipo == TipoPunto::Lectura) && parte_ + sentido >= 0 &&
			parte_ + sentido < partes(*p)) {
			poner(indice_, parte_ + sentido);
			return;
		}
		// Las láminas, fotos o videos de una entrada se pasan antes de seguir.
		if (p->tipo == TipoPunto::Entrada) {
			const EstadoMedio m = entorno_.motor.medio(p->entrada);
			const bool alFinal = sentido > 0 ? m.elemento >= m.elementos : m.elemento <= 1;
			if (m.elementos > 1 && !alFinal && alAire() == huellaPuesta_) {
				entorno_.motor.saltar(p->entrada, sentido);
				return;
			}
		}
	}
	// Lo que no se puede lanzar se salta: ya está marcado en la lista.
	QStringList saltados;
	for (int i = indice_ < 0 ? (sentido > 0 ? 0 : -1) : indice_ + sentido; i >= 0 && i < o->puntos.size();
		 i += sentido) {
		const Punto p = o->puntos.at(i);
		if (const QString motivo = falta(p); !motivo.isEmpty()) {
			saltados.append(u"Se saltó «%1»: %2"_s.arg(nombreDe(p), motivo));
			continue;
		}
		// Hacia atrás se entra por la última parte, y sin repetir su automatización.
		if (sentido < 0 && p.tipo == TipoPunto::Automatizacion)
			continue;
		const bool atras = sentido < 0 && (p.tipo == TipoPunto::Himno || p.tipo == TipoPunto::Lectura);
		const QUuid estaba = puntoId_;
		if (atras)
			puntoId_ = p.id;
		if (!poner(i, atras ? partes(p) - 1 : 0)) {
			puntoId_ = estaba;
		} else if (!saltados.isEmpty()) {
			aviso_->setText(saltados.join(u'\n'));
			aviso_->show();
		}
		return;
	}
	if (!saltados.isEmpty()) {
		aviso_->setText(saltados.join(u'\n'));
		aviso_->show();
	}
}

bool PanelCulto::manda()
{
	if (indice_ < 0)
		return false;
	return ejecutor_.corriendo() || alAire() == huellaPuesta_;
}

QString PanelCulto::alAire()
{
	Sesion &s = entorno_.sesion();
	QString huella;
	for (const QUuid &suya : s.todas())
		huella += s.alAire(suya).toString() + (s.enNegro(suya) ? u"n"_s : u""_s) +
				  QString::number(int(entorno_.motor.tapa(suya))) + u';';
	if (entorno_.motor.hayLetra())
		huella += entorno_.motor.letra().texto + u'|' + entorno_.motor.letra().pie;
	return huella;
}

QUuid PanelCulto::entradaDe(const Paso &p) const
{
	return p.rol == Rol::General ? proyecto().camaraGeneral()
		   : p.rol == Rol::Ptz   ? proyecto().camaraPtz()
								 : p.entrada;
}

int PanelCulto::himnoPara(const Paso &p) const
{
	return p.numero ? p.numero : contexto_ ? contexto_ : entorno_.lateral.himnos().numero();
}

QString PanelCulto::revisar(const Paso &p)
{
	const QUuid id = entradaDe(p);
	switch (p.tipo) {
	case TipoPaso::Lanzar: {
		if (p.rol != Rol::Ninguno && !proyecto().buscar(id))
			return p.rol == Rol::General ? u"falta decir cuál es la cámara general (Roles)."_s
										 : u"falta decir cuál es la cámara PTZ (Roles)."_s;
		return faltaEntrada(id);
	}
	case TipoPaso::Himno: {
		const int n = himnoPara(p);
		if (!n)
			return u"no hay ningún himno elegido: búscalo en «Himnos»."_s;
		return entorno_.lateral.himnos().himnario().buscar(n) ? QString()
															  : u"el himno %1 no está en el himnario."_s.arg(n);
	}
	case TipoPaso::Versiculo:
		return trozosDe(p.texto).isEmpty() ? u"«%1» no está en la Biblia elegida."_s.arg(p.texto) : QString();
	case TipoPaso::Patente:
		return p.activar && !entorno_.lateral.hayEscrita() ? u"no hay ninguna patente escrita."_s : QString();
	case TipoPaso::Video:
	case TipoPaso::Volumen:
	case TipoPaso::Silencio:
		return !id.isNull() && !proyecto().buscar(id) ? u"la entrada ya no está en la bóveda."_s : QString();
	case TipoPaso::Logo:
		if (p.activar)
			for (const QUuid &salida : salidasDe(p.destino, {Salidas::youtube, Salidas::sala}))
				if (entorno_.motor.configuracion().logos.value(salida.toString(QUuid::WithoutBraces)).toString().isEmpty())
					return u"no hay imagen de logo elegida en Configuración, Salidas."_s;
		return {};
	case TipoPaso::Ptz: {
		if (p.texto.isEmpty())
			return u"no dice a qué posición."_s;
		const QStringList hay = posiciones ? posiciones() : QStringList();
		if (!hay.contains(p.texto))
			return u"no hay ninguna posición «%1» guardada."_s.arg(p.texto);
		if (const QString motivo = falloCamara(); !motivo.isEmpty())
			return motivo;
		// Para no enseñarla moviéndose hace falta con qué taparla.
		return entorno_.configuracion().ptzWebcam && ptzAlAire() && !proyecto().buscar(proyecto().camaraGeneral())
				   ? u"la PTZ está al aire y falta decir cuál es la cámara general."_s
				   : QString();
	}
	case TipoPaso::EsperarCamara: return falloCamara();
	case TipoPaso::Alternar:
		if (!proyecto().buscar(proyecto().camaraGeneral()))
			return u"falta decir cuál es la cámara general (Roles)."_s;
		return proyecto().buscar(proyecto().camaraPtz()) ? QString() : u"falta decir cuál es la cámara PTZ (Roles)."_s;
	default: return {};
	}
}

QString PanelCulto::hacer(const Paso &p)
{
	const QUuid id = entradaDe(p);
	Sesion &sesion = entorno_.sesion();
	Motor &motor = entorno_.motor;
	switch (p.tipo) {
	case TipoPaso::Lanzar: {
		if (const QString motivo = faltaEntrada(id); !motivo.isEmpty())
			return motivo;
		const QList<QUuid> salidas = salidasDe(p.destino, proyecto().buscar(id)->destinoHabitual);
		bool bien = false;
		const auto lanzar = [&] { bien = sesion.lanzar(id, Destinos(salidas.begin(), salidas.end())); };
		p.corte ? motor.conTransicion(Transicion::Corte, lanzar) : lanzar();
		mirarPtz();
		return bien ? QString() : u"no se pudo lanzar."_s;
	}
	case TipoPaso::Himno: {
		const DestinoCulto destino = p.destino != DestinoCulto::Habitual ? p.destino : destinoContexto_;
		// Fuera del orden, desde su panel: así el mando sigue con sus partes.
		if (!deOrden_ && destino == DestinoCulto::Habitual)
			return entorno_.lateral.himnos().ponerNumero(himnoPara(p)) ? QString()
																	   : u"no se pudo mostrar el himno."_s;
		return ponerHimno(himnoPara(p), 0, salidasDeLetra(destino));
	}
	case TipoPaso::Versiculo: return ponerCita(p.texto, 0, salidasDeLetra(p.destino));
	case TipoPaso::QuitarLetra: quitarMiLetra(); return {};
	case TipoPaso::RetornoPrevio:
		if (!entorno_.retorno(u"retorno:previo"_s))
			return u"el retorno está apagado."_s;
		return {};
	case TipoPaso::RetornoIgual:
		if (!entorno_.retorno(u"retorno:igual"_s))
			return u"el retorno está apagado."_s;
		return {};
	case TipoPaso::RetornoNegro:
		if (sesion.negroPropio(Salidas::retorno) != p.activar && !entorno_.retorno(u"retorno:negro"_s))
			return u"el retorno está apagado."_s;
		return {};
	case TipoPaso::Patente:
		if (!p.activar) {
			entorno_.lateral.quitar();
			return {};
		}
		return entorno_.lateral.mostrar() ? QString() : u"no hay ninguna patente escrita."_s;
	case TipoPaso::Video: {
		QUuid video = id;
		if (video.isNull()) {
			video = sesion.alAire(Salidas::youtube);
			if (!motor.medio(video).hay)
				video = sesion.alAire(Salidas::sala);
		}
		if (!motor.medio(video).hay)
			return u"no hay ningún video."_s;
		motor.reproducir(video, p.activar);
		return {};
	}
	case TipoPaso::Volumen:
	case TipoPaso::Silencio:
		entorno_.cambiar(u"Sonido"_s, [&](Proyecto &q) {
			const bool volumen = p.tipo == TipoPaso::Volumen;
			if (id.isNull()) {
				q.ponerGeneral(volumen ? p.volumen / 100.0 : q.volumenGeneral(),
							   volumen ? q.generalSilenciado() : p.activar);
			} else if (const Entrada *e = q.buscar(id)) {
				Entrada otra = *e;
				if (volumen)
					otra.contenido.volumen = p.volumen / 100.0;
				else
					otra.contenido.audio = !p.activar;
				q.actualizar(otra);
			}
		});
		return {};
	case TipoPaso::Negro:
	case TipoPaso::Logo:
		for (const QUuid &salida : salidasDe(p.destino, {Salidas::youtube, Salidas::sala})) {
			if (p.tipo == TipoPaso::Negro)
				sesion.ponerNegro(salida, p.activar);
			else
				motor.ponerTapa(salida, p.activar ? Tapa::Logo : Tapa::Ninguna);
		}
		refrescar();
		return {};
	case TipoPaso::Grabar: return entorno_.grabar(p.activar);
	case TipoPaso::Alternar: {
		const QString motivo = entorno_.camara.alternarSolo();
		mirarPtz();
		return motivo;
	}
	default: return {};
	}
}

bool PanelCulto::ptzAlAire()
{
	Sesion &sesion = entorno_.sesion();
	return std::ranges::any_of(sesion.todas(), [&](const QUuid &s) {
		const Entrada *e = proyecto().buscar(sesion.alAire(s));
		return e && !sesion.enNegro(s) && entorno_.camara.usaPtz(*e);
	});
}

bool PanelCulto::muestraPtz(const Paso &p)
{
	if (p.tipo != TipoPaso::Lanzar)
		return false;
	const Entrada *e = proyecto().buscar(entradaDe(p));
	return e && entorno_.camara.usaPtz(*e);
}

QString PanelCulto::taparPtz()
{
	// Con la opción apagada, al cambiar de posición no se cambia lo que está al aire.
	if (!entorno_.configuracion().ptzWebcam)
		return {};
	const Entrada *general = proyecto().buscar(proyecto().camaraGeneral());
	if (!general || entorno_.camara.usaPtz(*general))
		return u"falta decir cuál es la cámara general (Roles)."_s;
	const TipoContenido tipo = general->contenido.tipo;
	if ((tipo == TipoContenido::Camara || tipo == TipoContenido::CamaraRed) &&
		!entorno_.motor.camaraResponde(general->id))
		return u"la cámara general no da imagen: se deja la PTZ."_s;
	Sesion &sesion = entorno_.sesion();
	Destinos donde;
	for (const QUuid &s : sesion.todas()) {
		const Entrada *e = proyecto().buscar(sesion.alAire(s));
		if (e && !sesion.enNegro(s) && entorno_.camara.usaPtz(*e) &&
			(s == Salidas::youtube || !sesion.sigueYouTube(s)))
			donde.insert(s);
	}
	if (!donde.isEmpty()) {
		// Con corte: un fundido todavía la enseñaría cuando ya empezó a moverse.
		const QUuid id = general->id;
		entorno_.motor.conTransicion(Transicion::Corte, [&] { sesion.lanzar(id, donde); });
		mirarPtz();
	}
	return ptzAlAire() ? u"No se pudo quitar la PTZ del aire."_s : QString();
}

void PanelCulto::ejecutar(const QUuid &id)
{
	if (ejecutor_.corriendo())
		return;
	aviso_->hide();
	contexto_ = 0;
	destinoContexto_ = DestinoCulto::Habitual;
	deOrden_ = false;
	// Si el orden va por un himno, es ese.
	const Punto *p = puntoEn(indice_);
	if (p && p->tipo == TipoPunto::Himno && manda()) {
		contexto_ = p->himno;
		destinoContexto_ = p->destino;
		deOrden_ = true;
	}
	const QString motivo = arrancar(id);
	if (!motivo.isEmpty()) {
		const Automatizacion *a = culto_.automatizacion(id);
		aviso_->setText(u"«%1» no empezó. %2"_s.arg(a ? a->nombre : QString(), motivo));
		aviso_->show();
		entorno_.avisar(aviso_->text());
		return;
	}
	if (ejecutor_.corriendo())
		pulso_.start();
}

void PanelCulto::ejecutarCasilla(int casilla)
{
	for (const Automatizacion &a : std::as_const(culto_.automatizaciones))
		if (a.casilla == casilla) {
			ejecutar(a.id);
			return;
		}
	entorno_.avisar(u"No hay ninguna automatización en el atajo %1."_s.arg(casilla));
}

void PanelCulto::detener()
{
	ejecutor_.cancelar();
}

QString PanelCulto::marcha() const
{
	if (!ejecutor_.corriendo() || ejecutor_.paso() >= ejecutor_.total())
		return {};
	return u"%1, paso %2 de %3: %4"_s.arg(ejecutor_.nombre())
		.arg(ejecutor_.paso() + 1)
		.arg(ejecutor_.total())
		.arg(describirPaso(ejecutor_.pasos().at(ejecutor_.paso()), proyecto(), culto_));
}

QString PanelCulto::avisoVisible() const
{
	return aviso_->isHidden() ? QString() : aviso_->text();
}

void PanelCulto::listar()
{
	const OrdenCulto *o = actual();
	{
		const QSignalBlocker quieto(ordenes_);
		ordenes_->clear();
		for (const OrdenCulto &orden : std::as_const(culto_.ordenes))
			ordenes_->addItem(u"%1 · %2"_s.arg(fechaCorta(orden.fecha), orden.nombre), orden.id);
		ordenes_->setCurrentIndex(ordenes_->findData(culto_.actual));
		ordenes_->setPlaceholderText(u"Sin orden del culto"_s);
	}
	QString firma;
	QList<std::pair<QString, QString>> filas; // texto y motivo por el que falta
	for (int i = 0; o && i < o->puntos.size(); ++i) {
		const Punto &p = o->puntos.at(i);
		const QString motivo = falta(p);
		QString texto = u"%1. %2"_s.arg(i + 1).arg(nombreDe(p));
		if (p.destino != DestinoCulto::Habitual)
			texto += u" [%1]"_s.arg(nombreDeDestino(p.destino));
		if (!p.nota.isEmpty())
			texto += u"  ✎"_s;
		if (!motivo.isEmpty())
			texto = u"⚠ "_s + texto;
		filas.append({texto, motivo});
		firma += texto + u'\t' + motivo + u'\t' + p.nota + u'\n';
	}
	firma += QString::number(indice_) + u'/' + culto_.actual.toString();
	if (firma == pintado_)
		return;
	pintado_ = firma;
	listando_ = true;
	const int elegida = lista_->currentRow();
	lista_->clear();
	for (int i = 0; i < filas.size(); ++i) {
		const Punto &p = o->puntos.at(i);
		const auto &[texto, motivo] = filas.at(i);
		auto *item = new QListWidgetItem((i == indice_ ? u"● "_s : u""_s) + texto, lista_);
		item->setData(Qt::UserRole, p.id);
		item->setData(Qt::UserRole + 1, motivo);
		QStringList ayuda{nombreDe(p)};
		if (!motivo.isEmpty())
			ayuda.append(u"No se puede lanzar: "_s + motivo);
		if (!p.nota.isEmpty())
			ayuda.append(p.nota);
		ayuda.append(u"Doble clic: ir aquí."_s);
		item->setToolTip(ayuda.join(u'\n'));
		if (!motivo.isEmpty())
			item->setForeground(QColor(0xff, 0x8a, 0x80));
		if (i == indice_) {
			QFont f = item->font();
			f.setBold(true);
			item->setFont(f);
		}
	}
	lista_->setCurrentRow(indice_ >= 0 ? indice_ : elegida);
	if (lista_->currentItem())
		lista_->scrollToItem(lista_->currentItem(), QAbstractItemView::PositionAtCenter);
	listando_ = false;
}

void PanelCulto::pintar()
{
	const OrdenCulto *o = actual();
	const int cuantos = o ? int(o->puntos.size()) : 0;
	QString viene;
	const Punto *p = puntoEn(indice_);
	if (p && (p->tipo == TipoPunto::Himno || p->tipo == TipoPunto::Lectura) && parte_ + 1 < partes(*p)) {
		viene = u"Viene: parte %1 de %2"_s.arg(parte_ + 2).arg(partes(*p));
	} else {
		for (int i = indice_ + 1; i < cuantos && viene.isEmpty(); ++i)
			if (falta(o->puntos.at(i)).isEmpty())
				viene = u"Viene: "_s + nombreDe(o->puntos.at(i));
		if (viene.isEmpty() && cuantos)
			viene = u"Es el final del orden."_s;
		else if (!cuantos)
			viene = u"Agrega partes arriba o desde una foto."_s;
	}
	viene_->setText(viene);
	viene_->setToolTip(viene);
	anterior_->setEnabled(indice_ > 0 || (indice_ == 0 && parte_ > 0));
	siguiente_->setEnabled(cuantos > 0 && !ejecutor_.corriendo());
	volver_->setEnabled(antes_ >= 0 && antes_ < cuantos);

	const bool corre = ejecutor_.corriendo();
	marcha_->setVisible(corre);
	if (corre)
		paso_->setText(marcha());

	// Con automatizaciones, que se sepa si falta decir qué cámara es cuál.
	QStringList sinRol;
	const bool usan = !culto_.automatizaciones.isEmpty();
	if (usan && !proyecto().buscar(proyecto().camaraGeneral()))
		sinRol.append(u"la cámara general"_s);
	if (usan && !proyecto().buscar(proyecto().camaraPtz()))
		sinRol.append(u"la PTZ"_s);
	roles_->setText(u"Falta decir cuál es %1 (rueda, «Roles»)."_s.arg(sinRol.join(u" y "_s)));
	roles_->setVisible(!corre && !sinRol.isEmpty());
	// Uno solo de estos renglones, para no quitarle alto a la lista.
	viene_->setVisible(!corre && sinRol.isEmpty());

	QString firma;
	for (const Automatizacion &a : std::as_const(culto_.automatizaciones))
		firma += a.id.toString() + a.nombre + QString::number(a.casilla) + u';';
	if (firma == botonesPintados_)
		return;
	botonesPintados_ = firma;
	if (QMenu *antes = acciones_->menu()) {
		acciones_->setMenu(nullptr);
		antes->deleteLater();
	}
	acciones_->disconnect(this);
	const QList<Automatizacion> &lista = culto_.automatizaciones;
	acciones_->setVisible(!lista.isEmpty());
	if (lista.size() == 1) {
		// Una sola: a un clic.
		const Automatizacion &a = lista.first();
		acciones_->setObjectName(u"accion:%1"_s.arg(a.nombre));
		acciones_->setText(QFontMetrics(font()).elidedText(a.nombre, Qt::ElideRight, 56));
		acciones_->setToolTip(u"Ejecutar «%1»"_s.arg(a.nombre));
		connect(acciones_, &QPushButton::clicked, this, [this, id = a.id] { ejecutar(id); });
		return;
	}
	acciones_->setObjectName(u"cultoAcciones"_s);
	acciones_->setText(u"Acciones"_s);
	acciones_->setToolTip(u"Las automatizaciones"_s);
	auto *menu = new QMenu(acciones_);
	menu->setObjectName(u"menuAcciones"_s);
	for (const Automatizacion &a : lista) {
		QAction *accion = menu->addAction(a.nombre);
		accion->setObjectName(u"accion:%1"_s.arg(a.nombre));
		connect(accion, &QAction::triggered, this, [this, id = a.id] { ejecutar(id); });
	}
	acciones_->setMenu(menu);
}

void PanelCulto::editarOrden(const std::function<void(OrdenCulto &)> &modificar, const QString &accion)
{
	cambiarCulto(accion, [&](Culto &c) {
		if (!c.orden(c.actual))
			c.agregarOrden(QDate::currentDate(), u"Culto"_s);
		modificar(*c.orden(c.actual));
	});
}

void PanelCulto::agregar(const QList<Propuesta> &propuestas)
{
	if (propuestas.isEmpty())
		return;
	editarOrden(
		[&](OrdenCulto &o) {
			for (const Propuesta &p : propuestas) {
				Punto punto;
				punto.id = QUuid::createUuid();
				punto.tipo = p.tipo;
				punto.himno = p.himno;
				punto.texto = p.texto;
				o.puntos.append(punto);
			}
		},
		u"Agregar al orden"_s);
}

void PanelCulto::agregarEscrito(const QString &texto)
{
	if (!texto.trimmed().isEmpty())
		agregar({puntoDeTexto(texto)});
}

void PanelCulto::mover(int de, int a)
{
	editarOrden(
		[de, a](OrdenCulto &o) {
			if (de >= 0 && de < o.puntos.size() && a >= 0 && a < o.puntos.size() && de != a)
				o.puntos.move(de, a);
		},
		u"Ordenar el culto"_s);
}

void PanelCulto::ordenDeFila()
{
	QList<QUuid> ids;
	for (int i = 0; i < lista_->count(); ++i)
		ids.append(lista_->item(i)->data(Qt::UserRole).toUuid());
	pintado_.clear();
	editarOrden(
		[&ids](OrdenCulto &o) {
			std::ranges::stable_sort(o.puntos, {}, [&ids](const Punto &p) { return ids.indexOf(p.id); });
		},
		u"Ordenar el culto"_s);
	refrescar();
}

void PanelCulto::menuPunto(int fila, const QPoint &donde)
{
	const Punto *p = puntoEn(fila);
	if (!p)
		return;
	const Punto punto = *p;
	const QUuid id = punto.id;
	auto *menu = new QMenu(this);
	menu->setObjectName(u"menuPunto"_s);
	connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
	const auto cambiarPunto = [this, id](const QString &accion, const std::function<void(Punto &)> &f) {
		editarOrden(
			[id, &f](OrdenCulto &o) {
				for (Punto &q : o.puntos)
					if (q.id == id)
						f(q);
			},
			accion);
	};
	const auto entrada = [this](QMenu *m, const QString &texto, const QString &nombre, std::function<void()> al) {
		QAction *a = m->addAction(texto);
		a->setObjectName(nombre);
		// En cola: el menú ya está cerrado cuando se pregunta algo.
		connect(a, &QAction::triggered, this, std::move(al), Qt::QueuedConnection);
		return a;
	};
	// El punto pudo moverse con el menú abierto: se busca por su id.
	const auto filaDe = [this, id] {
		const OrdenCulto *o = actual();
		for (int i = 0; o && i < o->puntos.size(); ++i)
			if (o->puntos.at(i).id == id)
				return i;
		return -1;
	};
	entrada(menu, u"Ir aquí"_s, u"irPunto"_s, [this, filaDe] { irA(filaDe()); });
	if (punto.tipo != TipoPunto::Entrada && punto.tipo != TipoPunto::Automatizacion)
		entrada(menu, u"Editar…"_s, u"editarPunto"_s, [this, punto, cambiarPunto] {
			const QString antes = punto.tipo == TipoPunto::Himno ? u"Himno %1"_s.arg(punto.himno) : punto.texto;
			const QString nuevo = entorno_.dialogos.texto(window(), u"Editar"_s, antes, false).trimmed();
			if (!nuevo.isEmpty() && nuevo != antes)
				cambiarPunto(u"Editar un punto"_s, [&nuevo](Punto &q) {
					const Propuesta r = puntoDeTexto(nuevo);
					q.tipo = r.tipo;
					q.himno = r.himno;
					q.texto = r.texto;
				});
		});
	entrada(menu, u"Nota…"_s, u"notaPunto"_s, [this, punto, cambiarPunto] {
		const QString nuevo = entorno_.dialogos.texto(window(), u"Nota"_s, punto.nota, true);
		if (!nuevo.isNull())
			cambiarPunto(u"Nota"_s, [&nuevo](Punto &q) { q.nota = nuevo.trimmed(); });
	});
	QMenu *destinos = menu->addMenu(u"Destino"_s);
	for (const DestinoCulto d : {DestinoCulto::Habitual, DestinoCulto::YouTube, DestinoCulto::Sala,
								 DestinoCulto::Ambas}) {
		QAction *a = entrada(destinos, nombreDeDestino(d), u"destino:%1"_s.arg(int(d)), [cambiarPunto, d] {
			cambiarPunto(u"Destino"_s, [d](Punto &q) { q.destino = d; });
		});
		a->setCheckable(true);
		a->setChecked(punto.destino == d);
	}
	if (punto.tipo == TipoPunto::Himno && !culto_.automatizaciones.isEmpty()) {
		QMenu *m = menu->addMenu(u"Al llegar, ejecutar"_s);
		const auto poner = [&](const QString &texto, const QString &nombre, const QUuid &automatizacion) {
			QAction *a = entrada(m, texto, nombre, [cambiarPunto, automatizacion] {
				cambiarPunto(u"Automatización del himno"_s,
							 [automatizacion](Punto &q) { q.automatizacion = automatizacion; });
			});
			a->setCheckable(true);
			a->setChecked(punto.automatizacion == automatizacion);
		};
		poner(u"Nada: mostrar la letra"_s, u"alLlegar:nada"_s, QUuid());
		for (const Automatizacion &a : std::as_const(culto_.automatizaciones))
			poner(a.nombre, u"alLlegar:%1"_s.arg(a.nombre), a.id);
	}
	menu->addSeparator();
	entrada(menu, u"Duplicar"_s, u"duplicarPunto"_s, [this, filaDe] {
		const int i = filaDe();
		if (i >= 0)
			editarOrden(
				[i](OrdenCulto &o) {
					Punto copia = o.puntos.at(i);
					copia.id = QUuid::createUuid();
					o.puntos.insert(i + 1, copia);
				},
				u"Duplicar un punto"_s);
	});
	entrada(menu, u"Subir"_s, u"subirPunto"_s, [this, filaDe] { mover(filaDe(), filaDe() - 1); });
	entrada(menu, u"Bajar"_s, u"bajarPunto"_s, [this, filaDe] { mover(filaDe(), filaDe() + 1); });
	entrada(menu, u"Quitar"_s, u"quitarPunto"_s, [this, filaDe] {
		const int i = filaDe();
		if (i >= 0)
			editarOrden([i](OrdenCulto &o) { o.puntos.removeAt(i); }, u"Quitar del orden"_s);
	});
	menu->popup(donde);
}

void PanelCulto::nuevoOrden(const QUuid &origen)
{
	const OrdenCulto *o = culto_.orden(origen);
	const QString nombre = o ? o->nombre : u"Culto"_s;
	cambiarCulto(u"Nuevo orden"_s,
				 [&](Culto &c) { c.agregarOrden(QDate::currentDate(), nombre, origen); });
	indice_ = antes_ = -1;
	parte_ = 0;
	puntoId_ = QUuid();
	refrescar();
}

void PanelCulto::menuOrden()
{
	menu_->clear();
	// Los submenús no se van solos.
	qDeleteAll(menu_->findChildren<QMenu *>(Qt::FindDirectChildrenOnly));
	const auto entrada = [this](QMenu *m, const QString &texto, const QString &nombre, std::function<void()> al) {
		QAction *a = m->addAction(texto);
		a->setObjectName(nombre);
		connect(a, &QAction::triggered, this, std::move(al));
		return a;
	};
	entrada(menu_, u"Nuevo orden vacío"_s, u"nuevoOrden"_s, [this] { nuevoOrden({}); });
	QMenu *copiar = menu_->addMenu(u"Copiar el de otra fecha"_s);
	copiar->setEnabled(!culto_.ordenes.isEmpty());
	for (const OrdenCulto &o : std::as_const(culto_.ordenes))
		entrada(copiar, u"%1 · %2"_s.arg(fechaCorta(o.fecha), o.nombre), u"copiar:%1"_s.arg(o.nombre),
				[this, id = o.id] { nuevoOrden(id); });
	const bool hay = actual() != nullptr;
	entrada(menu_, u"Fecha y nombre…"_s, u"datosOrden"_s, [this] {
		const OrdenCulto *o = actual();
		const QString antes = u"%1 %2"_s.arg(o->fecha.toString(u"dd-MM-yyyy"_s), o->nombre);
		const QString nuevo = entorno_.dialogos.texto(window(), u"Fecha (día-mes-año) y nombre"_s, antes, false);
		if (nuevo.trimmed().isEmpty())
			return;
		const QDate fecha = QDate::fromString(nuevo.trimmed().section(u' ', 0, 0), u"d-M-yyyy"_s);
		editarOrden(
			[&](OrdenCulto &q) {
				if (fecha.isValid())
					q.fecha = fecha;
				const QString nombre = fecha.isValid() ? nuevo.trimmed().section(u' ', 1) : nuevo.trimmed();
				if (!nombre.isEmpty())
					q.nombre = nombre;
			},
			u"Cambiar el orden"_s);
	})->setEnabled(hay);
	entrada(menu_, u"Borrar este orden…"_s, u"borrarOrden"_s, [this] {
		const OrdenCulto *o = actual();
		const QUuid id = o->id;
		if (!entorno_.dialogos.confirmar(window(), u"Borrar orden"_s,
										 u"¿Borrar el orden «%1» del %2?"_s.arg(o->nombre, fechaCorta(o->fecha)),
										 u"Borrar"_s))
			return;
		cambiarCulto(u"Borrar un orden"_s, [id](Culto &c) {
			c.ordenes.removeIf([id](const OrdenCulto &q) { return q.id == id; });
			c.actual = c.ordenes.isEmpty() ? QUuid() : c.ordenes.last().id;
		});
	})->setEnabled(hay);
	menu_->addSeparator();
	entrada(menu_, u"Agregar desde una foto…"_s, u"desdeFoto"_s, [this] { elegirFoto(); })
		->setEnabled(!lector_.leyendo());
	entrada(menu_, u"Agregar desde un texto…"_s, u"desdeTexto"_s, [this] {
		ventanas_.append(pegarPrograma(window(), [this](const QString &t) { revisarTexto(t); }));
	});
	QMenu *boveda = menu_->addMenu(u"Agregar de la bóveda"_s);
	boveda->setObjectName(u"agregarDeBoveda"_s);
	for (const Entrada &e : proyecto().entradas())
		entrada(boveda, e.nombre, u"agregar:%1"_s.arg(e.nombre), [this, id = e.id, nombre = e.nombre] {
			editarOrden(
				[&](OrdenCulto &o) {
					Punto p;
					p.id = QUuid::createUuid();
					p.tipo = TipoPunto::Entrada;
					p.entrada = id;
					p.texto = nombre;
					o.puntos.append(p);
				},
				u"Agregar al orden"_s);
		});
	QMenu *acciones = menu_->addMenu(u"Agregar una automatización"_s);
	acciones->setEnabled(!culto_.automatizaciones.isEmpty());
	for (const Automatizacion &a : std::as_const(culto_.automatizaciones))
		entrada(acciones, a.nombre, u"agregarAccion:%1"_s.arg(a.nombre), [this, id = a.id, nombre = a.nombre] {
			editarOrden(
				[&](OrdenCulto &o) {
					Punto p;
					p.id = QUuid::createUuid();
					p.tipo = TipoPunto::Automatizacion;
					p.automatizacion = id;
					p.texto = nombre;
					o.puntos.append(p);
				},
				u"Agregar al orden"_s);
		});
	menu_->addSeparator();
	entrada(menu_, u"Automatizaciones…"_s, u"editarAutomatizaciones"_s, [this] {
		ventanas_.append(editarAutomatizaciones(
			window(), proyecto(), culto_, *this, entorno_.atajos(), [this](const QList<Automatizacion> &lista) {
				cambiarCulto(u"Automatizaciones"_s, [&lista](Culto &c) { c.automatizaciones = lista; });
			}));
	});
	entrada(menu_, u"Roles de las cámaras…"_s, u"asignarRoles"_s, [this] {
		ventanas_.append(asignarRoles(
			window(), proyecto(), culto_.roles.pantalla,
			[this](const QUuid &ptz, const QUuid &general, const QUuid &pantalla) {
				Culto nuevo = culto_;
				nuevo.roles.pantalla = pantalla;
				const QJsonObject json = nuevo.aJson();
				// Las cámaras son las mismas de la página «Cámara PTZ».
				entorno_.cambiar(u"Roles"_s, [&](Proyecto &p) {
					p.ponerCamaraPtz(ptz);
					p.ponerCamaraGeneral(general);
					p.ponerCulto(json);
				});
				refrescar();
			}));
	});
}

void PanelCulto::revisarPropuestas(const QImage &foto, const QList<Propuesta> &propuestas)
{
	if (propuestas.isEmpty()) {
		aviso_->setText(u"No se reconoció ninguna parte."_s);
		aviso_->show();
		return;
	}
	const TituloDeHimno titulo = [this](int n) {
		const Himno *h = entorno_.lateral.himnos().himnario().buscar(n);
		return h ? h->titulo : QString();
	};
	ventanas_.append(revisarPrograma(window(), foto, propuestas, titulo,
									 [this](const QList<Propuesta> &elegidas) { agregar(elegidas); }));
}

void PanelCulto::revisarTexto(const QString &texto)
{
	const TituloDeHimno titulo = [this](int n) {
		const Himno *h = entorno_.lateral.himnos().himnario().buscar(n);
		return h ? h->titulo : QString();
	};
	revisarPropuestas({}, analizarPrograma(lineasDeTexto(texto), titulo));
}

void PanelCulto::elegirFoto()
{
	const QString ruta = entorno_.dialogos.abrirArchivo(window(), u"Foto del programa"_s,
														u"Fotos (*.jpg *.jpeg *.png *.bmp *.tif *.tiff *.webp)"_s);
	if (!ruta.isEmpty())
		leerFoto(ruta);
}

void PanelCulto::leerFoto(const QString &ruta, const QString &idioma)
{
	if (lector_.leyendo())
		return;
	aviso_->setText(u"Leyendo la foto…"_s);
	aviso_->show();
	lector_.leer(ruta, idioma, [this, ruta](const LecturaFoto &l) { fotoLeida(ruta, l); });
}

void PanelCulto::fotoLeida(const QString &ruta, const LecturaFoto &l)
{
	aviso_->hide();
	if (l.faltaEspanol) {
		QStringList botones;
		for (const IdiomaLectura &i : l.otros)
			botones.append(u"Leer en "_s + i.nombre);
		botones.append(u"Cancelar"_s);
		const int r = entorno_.dialogos.elegir(window(), u"Falta el español"_s, l.error, botones);
		if (r >= 0 && r < l.otros.size())
			leerFoto(ruta, l.otros.at(r).etiqueta);
		return;
	}
	if (!l.error.isEmpty()) {
		aviso_->setText(l.error);
		aviso_->show();
		return;
	}
	const TituloDeHimno titulo = [this](int n) {
		const Himno *h = entorno_.lateral.himnos().himnario().buscar(n);
		return h ? h->titulo : QString();
	};
	revisarPropuestas(l.imagen, analizarPrograma(l.lineas, titulo));
}
