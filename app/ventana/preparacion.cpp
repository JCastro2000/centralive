#include "preparacion.h"

#include "canal_dialogos.h"
#include "clave.h"
#include "estilo.h"
#include "ventana.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTimeZone>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace {

int puesto(const QString &clave)
{
	static const QStringList orden{u"yt-titulo"_s, u"yt-miniatura"_s, u"yt-juntas"_s, u"yt-canal"_s, u"servicio"_s, u"mesa"_s,
								   u"camara"_s,    u"sala"_s,         u"retorno"_s,      u"control"_s,  u"archivos"_s, u"disco"_s};
	const int i = int(orden.indexOf(clave));
	return i < 0 ? int(orden.size()) : i;
}

// Las pequeñas, de a tres en la misma fila.
bool pequena(const QString &clave)
{
	return clave == u"sala" || clave == u"retorno" || clave == u"control" || clave == u"disco";
}

QString privacidadEnPalabras(const QString &p)
{
	return p == u"private" ? u"Privada"_s : p == u"unlisted" ? u"No listada"_s : u"Pública"_s;
}

struct Fila {
	QFrame *marco = nullptr;
	QLabel *marca = nullptr;
	QLabel *titulo = nullptr;
	QLabel *detalle = nullptr;
	QPushButton *boton = nullptr;
	std::function<void()> ir;
};

QLabel *tenue(const QString &texto = {})
{
	auto *l = new QLabel(texto);
	l->setProperty("tenue", true);
	l->setWordWrap(true);
	return l;
}

} // namespace

class PaginaPreparacion : public QWidget {
public:
	explicit PaginaPreparacion(Preparacion &duena);
	void poner(const QList<Comprobacion> &pasos);
	void ponerPrograma();

protected:
	void dragEnterEvent(QDragEnterEvent *evento) override;
	void dropEvent(QDropEvent *evento) override;

private:
	Preparacion &duena_;
	QLabel *encabezado_, *programa_, *miniatura_, *titulo_, *detalle_, *nota_;
	QPushButton *cambiar_, *editar_, *otra_, *conectar_, *volver_, *copiar_;
	QLabel *enlace_;
	QString miniaturaPuesta_;
	QWidget *lista_;
	QVBoxLayout *filas_;
	QStringList armadas_;
	QList<Fila> hechas_;
};

PaginaPreparacion::PaginaPreparacion(Preparacion &duena) : duena_(duena)
{
	setObjectName(u"preparacion"_s);
	setAcceptDrops(true);
	auto *todo = new QHBoxLayout(this);
	todo->setContentsMargins(12, 8, 12, 8);
	todo->setSpacing(12);

	auto *izquierda = new QFrame;
	izquierda->setObjectName(u"panel"_s);
	izquierda->setFixedWidth(500);
	auto *i = new QVBoxLayout(izquierda);
	i->setContentsMargins(16, 16, 16, 16);
	encabezado_ = tenue();
	programa_ = new QLabel;
	programa_->setObjectName(u"programaDeHoy"_s);
	programa_->setStyleSheet(u"font-size: 20px; font-weight: 700;"_s);
	programa_->setWordWrap(true);
	miniatura_ = new QLabel;
	miniatura_->setObjectName(u"miniaturaDeHoy"_s);
	miniatura_->setFixedSize(468, 263);
	miniatura_->setAlignment(Qt::AlignCenter);
	miniatura_->setStyleSheet(u"background: #101114; border-radius: 5px;"_s);
	titulo_ = new QLabel;
	titulo_->setObjectName(u"tituloDeHoy"_s);
	titulo_->setStyleSheet(u"font-size: 16px; font-weight: 700;"_s);
	titulo_->setWordWrap(true);
	titulo_->setTextFormat(Qt::PlainText);
	detalle_ = tenue();
	detalle_->setObjectName(u"detalleDeHoy"_s);
	i->addWidget(encabezado_);
	i->addWidget(programa_);
	i->addWidget(miniatura_);
	i->addWidget(titulo_);
	i->addWidget(detalle_);
	auto *botones = new QHBoxLayout;
	const auto boton = [](QBoxLayout *en, const QString &texto, const QString &nombre) {
		auto *b = Estilo::boton(texto);
		b->setObjectName(nombre);
		en->addWidget(b);
		return b;
	};
	cambiar_ = boton(botones, u"Cambiar programa ▾"_s, u"cambiarPrograma"_s);
	editar_ = boton(botones, u"Editar título"_s, u"editarTitulo"_s);
	otra_ = boton(botones, u"Otra miniatura"_s, u"botonOtraMiniatura"_s);
	conectar_ = boton(botones, u"Configurar el canal"_s, u"configurarCanal"_s);
	botones->addStretch();
	i->addLayout(botones);
	// Tras empezar: el enlace del directo.
	auto *delDirecto = new QHBoxLayout;
	enlace_ = new QLabel;
	enlace_->setObjectName(u"enlaceDirecto"_s);
	enlace_->setTextFormat(Qt::PlainText);
	enlace_->setTextInteractionFlags(Qt::TextSelectableByMouse);
	delDirecto->addWidget(enlace_);
	copiar_ = boton(delDirecto, u"Copiar enlace"_s, u"copiarEnlace"_s);
	delDirecto->addStretch();
	i->addLayout(delDirecto);
	i->addStretch();
	nota_ = tenue();
	i->addWidget(nota_);
	todo->addWidget(izquierda);

	auto *derecha = new QFrame;
	derecha->setObjectName(u"panel"_s);
	auto *d = new QVBoxLayout(derecha);
	d->setContentsMargins(16, 12, 16, 12);
	auto *arriba = new QHBoxLayout;
	auto *nombre = new QLabel(u"Preparación"_s);
	nombre->setStyleSheet(u"font-size: 16px; font-weight: 700;"_s);
	arriba->addWidget(nombre);
	arriba->addStretch();
	auto *revisar = boton(arriba, u"Revisar de nuevo"_s, u"revisarDeNuevo"_s);
	d->addLayout(arriba);
	auto *zona = new QScrollArea;
	zona->setWidgetResizable(true);
	zona->setFrameShape(QFrame::NoFrame);
	lista_ = new QWidget;
	filas_ = new QVBoxLayout(lista_);
	filas_->setContentsMargins(0, 0, 0, 0);
	filas_->setSpacing(6);
	zona->setWidget(lista_);
	d->addWidget(zona, 1);
	auto *abajo = new QHBoxLayout;
	abajo->addWidget(tenue(u"Se sigue revisando sola mientras trabajas."_s), 1);
	volver_ = Estilo::boton(u"Ir al programa"_s, "claro");
	volver_->setObjectName(u"irAlPrograma"_s);
	abajo->addWidget(volver_);
	d->addLayout(abajo);
	todo->addWidget(derecha, 1);

	connect(volver_, &QPushButton::clicked, this, [this] { duena_.ocultar(); });
	connect(revisar, &QPushButton::clicked, this, [this] {
		duena_.internetHace_.invalidate();
		duena_.faltanHace_.invalidate();
		duena_.canal_->revisar();
		duena_.refrescar();
	});
	connect(cambiar_, &QPushButton::clicked, this, [this] { duena_.menuPrograma(cambiar_); });
	connect(copiar_, &QPushButton::clicked, this,
			[this] { duena_.ventana_.dialogos.copiar(duena_.canal_->enlace()); });
	connect(editar_, &QPushButton::clicked, this, [this] { duena_.editarTitulo(); });
	connect(otra_, &QPushButton::clicked, this, [this] { duena_.otraMiniatura(); });
	connect(conectar_, &QPushButton::clicked, this,
			[this] { duena_.ventana_.abrirConfiguracion(u"canal"_s); });
}

void PaginaPreparacion::ponerPrograma()
{
	const QString enlace = duena_.canal_->enlace();
	enlace_->setText(enlace);
	enlace_->setVisible(!enlace.isEmpty());
	copiar_->setVisible(!enlace.isEmpty());
	CanalYoutube &canal = *duena_.canal_;
	const Canal::Ajustes &a = canal.ajustes();
	const QDateTime ahora = canal.entorno().ahora();
	const auto horario = canal.horario();
	const Canal::Programa *p = canal.programa();
	const bool conectado = canal.conectado();
	QString encabezado = u"Programa de hoy"_s, nombre, titulo, detalle, nota, miniatura;
	if (p && horario) {
		nombre = p->especial ? (p->nombre.isEmpty() ? u"Programa especial"_s : p->nombre) : Canal::etiqueta(*p);
		if (p->especial)
			encabezado = u"Programa especial"_s;
		titulo = canal.tituloPrevisto();
		miniatura = canal.miniaturaPrevista();
		const QString cuando = horario->fueraDeHorario
								   ? u"Elegido a mano"_s
								   : u"Hoy a las %1"_s.arg(horario->inicio.toTimeZone(ahora.timeRepresentation())
															   .toString(u"H:mm"_s));
		detalle = u"%1 · %2"_s.arg(cuando, privacidadEnPalabras(canal.privacidad()));
		if (!canal.nombreCanal().isEmpty())
			detalle += u" · "_s + canal.nombreCanal();
		nota = p->especial ? u"El programa especial vale solo para esta transmisión y hoy gana al programa regular."_s
						   : u"El programa se elige por el día y la hora. Si hoy es una ocasión especial, "
							 u"cámbialo aquí: solo vale para esta transmisión."_s;
	} else {
		nombre = u"Ningún programa a esta hora"_s;
		if (const auto sig = Canal::siguiente(a, ahora))
			if (const Canal::Programa *s = a.programa(sig->programa))
				detalle = u"El próximo: %1, el %2 a las %3."_s.arg(
					Canal::etiqueta(*s),
					QLocale(QLocale::Spanish, QLocale::Chile).toString(sig->fecha, u"dddd d"_s),
					s->hora.toString(u"H:mm"_s));
		nota = u"Fuera del horario de un programa no se cambia nada en YouTube."_s;
	}
	if (!conectado) {
		detalle = canal.caducado() ? u"El permiso de YouTube caducó: vuelve a conectar el canal."_s
								   : u"El canal de YouTube no está conectado."_s;
	}
	encabezado_->setText(encabezado);
	programa_->setText(nombre);
	titulo_->setText(titulo);
	titulo_->setVisible(!titulo.isEmpty());
	detalle_->setText(detalle);
	nota_->setText(nota);
	if (miniatura != miniaturaPuesta_ || miniatura_->text().isEmpty()) {
		miniaturaPuesta_ = miniatura;
		const QPixmap imagen(miniatura);
		if (imagen.isNull())
			miniatura_->setText(u"Sin miniatura"_s);
		else
			miniatura_->setPixmap(imagen.scaled(miniatura_->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
	}
	cambiar_->setVisible(conectado);
	editar_->setVisible(conectado && p);
	otra_->setVisible(conectado && p);
	conectar_->setVisible(!conectado);
}

void PaginaPreparacion::poner(const QList<Comprobacion> &pasos)
{
	ponerPrograma();
	QStringList claves;
	for (const Comprobacion &c : pasos)
		claves.append(c.clave + u'|' + c.titulo);
	// Solo se rehace si cambia qué filas hay: así no parpadea.
	if (claves != armadas_) {
		armadas_ = claves;
		hechas_.clear();
		while (QLayoutItem *item = filas_->takeAt(0)) {
			if (QWidget *w = item->widget()) {
				w->hide();
				w->setObjectName({});
				w->deleteLater();
			}
			delete item;
		}
		QHBoxLayout *juntas = nullptr;
		QWidget *grupo = nullptr;
		int enGrupo = 0;
		for (const Comprobacion &c : pasos) {
			Fila f;
			f.marco = new QFrame;
			f.marco->setObjectName(u"paso"_s);
			auto *en = new QHBoxLayout(f.marco);
			en->setContentsMargins(12, 6, 10, 6);
			f.marca = new QLabel;
			f.marca->setFixedWidth(18);
			en->addWidget(f.marca);
			auto *textos = new QVBoxLayout;
			textos->setSpacing(0);
			f.titulo = new QLabel;
			f.titulo->setTextFormat(Qt::PlainText);
			f.titulo->setStyleSheet(u"font-weight: 700;"_s);
			f.detalle = tenue();
			f.detalle->setTextFormat(Qt::PlainText);
			textos->addWidget(f.titulo);
			textos->addWidget(f.detalle);
			en->addLayout(textos, 1);
			f.boton = Estilo::boton({});
			f.boton->setObjectName(u"arreglar"_s);
			en->addWidget(f.boton);
			const int n = int(hechas_.size());
			connect(f.boton, &QPushButton::clicked, this, [this, n] {
				if (n >= hechas_.size() || !hechas_[n].ir)
					return;
				// El botón de la sala abre un menú en la pantalla principal.
				if (const QString cual = hechas_[n].marco->property("clave").toString();
					cual == u"sala"_s || cual == u"retorno"_s)
					duena_.ocultar();
				const auto ir = hechas_[n].ir;
				ir();
				duena_.refrescar();
			});
			if (pequena(c.clave)) {
				if (!grupo || enGrupo == 3) {
					grupo = new QWidget;
					juntas = new QHBoxLayout(grupo);
					juntas->setContentsMargins(0, 0, 0, 0);
					juntas->setSpacing(6);
					filas_->addWidget(grupo);
					enGrupo = 0;
				}
				juntas->addWidget(f.marco, 1);
				++enGrupo;
			} else {
				grupo = nullptr;
				filas_->addWidget(f.marco);
			}
			hechas_.append(f);
		}
		filas_->addStretch();
	}
	for (int n = 0; n < pasos.size(); ++n) {
		const Comprobacion &c = pasos.at(n);
		Fila &f = hechas_[n];
		f.ir = c.ir;
		const bool bien = c.bien && !c.pendiente;
		f.titulo->setText(c.titulo);
		f.detalle->setText(c.detalle);
		f.marco->setProperty("titulo", c.titulo);
		f.marco->setProperty("clave", c.clave);
		const QString estado = c.pendiente ? u"espera"_s : bien ? u"bien"_s : u"mal"_s;
		if (f.marco->property("estado").toString() != estado) {
			f.marco->setProperty("estado", estado);
			f.marco->setProperty("bien", bien);
			f.marco->setStyleSheet(u"#paso { background: #2c2e34; border: 1px solid %1; border-radius: 5px; }"_s.arg(
				estado == u"mal" ? u"#ff9a1f"_s : u"#43464e"_s));
			f.marca->setText(estado == u"bien" ? u"✓"_s : estado == u"mal" ? u"!"_s : u"…"_s);
			f.marca->setStyleSheet(u"font-size: 17px; font-weight: 700; color: %1;"_s.arg(
				estado == u"bien" ? u"#5ec28a"_s : estado == u"mal" ? u"#ff9a1f"_s : u"#a9acb3"_s));
		}
		f.boton->setText(c.boton);
		f.boton->setVisible((!bien || c.opcional) && !c.pendiente && !c.boton.isEmpty());
	}
}

void PaginaPreparacion::dragEnterEvent(QDragEnterEvent *e)
{
	if (duena_.canal_->programa() && e->mimeData()->hasUrls() &&
		!e->mimeData()->urls().first().toLocalFile().isEmpty())
		e->acceptProposedAction();
}

void PaginaPreparacion::dropEvent(QDropEvent *e)
{
	e->acceptProposedAction();
	const QString ruta = e->mimeData()->urls().first().toLocalFile();
	// El diálogo se abre cuando termine de soltarse.
	QTimer::singleShot(0, this, [this, ruta] { duena_.otraMiniatura(ruta); });
}

// ---- La dueña ------------------------------------------------------------------

Preparacion::Preparacion(Ventana &ventana) : ventana_(ventana)
{
	EntornoCanal e;
	e.carpeta = ventana_.configuracion_;
	e.clave = [this] {
		return ventana_.config_.servicio == u"youtube"_s ? ventana_.clave() : QString();
	};
	e.cifrar = cifrarTexto;
	e.descifrar = descifrarTexto;
	e.abrirNavegador = [](const QUrl &url) { return QDesktopServices::openUrl(url); };
	canal_ = new CanalYoutube(std::move(e), this);
	canal_->alCambiar = [this] {
		ventana_.motor_.ocultar(canal_->secretos());
		// Después de que termine quien lo provocó.
		QMetaObject::invokeMethod(this, [this] { refrescar(); }, Qt::QueuedConnection);
	};
	vigia_ = new VigiaImagen(ventana_.motor_, [this] {
		QList<QUuid> camaras;
		if (ventana_.proyecto_)
			for (const Entrada &x : ventana_.proyecto_->entradas())
				if (x.contenido.tipo == TipoContenido::Camara || x.contenido.tipo == TipoContenido::CamaraRed)
					camaras.append(x.id);
		return camaras;
	}, this);
	// Antes de que «abrirInicial» ofrezca seguir y lo olvide.
	huboCierre_ = ventana_.ajustes_.value(u"sinCerrar"_s).toBool() ||
				  ventana_.ajustes_.value(u"transmitiendo"_s).toBool();
	reloj_.setInterval(1500);
	connect(&reloj_, &QTimer::timeout, this, [this] { refrescar(); });
	reloj_.start();
}

Preparacion::~Preparacion()
{
	canal_->alCambiar = nullptr;
	if (iniciada_)
		ventana_.ajustes_.setValue(u"sinCerrar"_s, false);
	delete pagina_;
}

QPushButton *Preparacion::indicador()
{
	indicador_ = Estilo::boton(u"Preparación"_s, "", u"Lo que falta para transmitir"_s);
	indicador_->setObjectName(u"preparado"_s);
	connect(indicador_, &QPushButton::clicked, this, [this] { abierta() ? ocultar() : mostrar(); });
	return indicador_;
}

void Preparacion::iniciar()
{
	if (iniciada_)
		return;
	iniciada_ = true;
	ventana_.ajustes_.setValue(u"sinCerrar"_s, true);
	ventana_.ajustes_.sync();
	ventana_.motor_.ocultar(canal_->secretos());
	canal_->iniciar();
	const QString cuando = canal_->ajustes().mostrar;
	const bool toca = Canal::hoyToca(canal_->ajustes(), canal_->entorno().ahora());
	// Tras un cierre de golpe o con algo al aire, no se pone delante.
	if (huboCierre_ || cuando == u"nunca")
		return;
	if (cuando == u"siempre" || toca) {
		mostrarSiHaceFalta();
	} else if (cuando == u"auto") {
		qApp->installEventFilter(this);
		QTimer::singleShot(esperaAvisoMs, this, [this] {
			qApp->removeEventFilter(this);
			refrescar();
			const QList<Comprobacion> lista = pasos();
			if (!tocado_ && std::ranges::any_of(lista, [](const Comprobacion &c) { return !c.bien && !c.pendiente; }))
				mostrarSiHaceFalta();
		});
	}
}

bool Preparacion::eventFilter(QObject *, QEvent *evento)
{
	if (evento->type() == QEvent::MouseButtonPress || evento->type() == QEvent::KeyPress)
		tocado_ = true;
	return false;
}

void Preparacion::mostrarSiHaceFalta()
{
	if (ventana_.motor_.ocupado() || ventana_.asistente_ || ventana_.pantallas_->currentIndex() != 0 ||
		ventana_.editor_ || QApplication::activeModalWidget())
		return;
	mostrar();
}

bool Preparacion::abierta() const
{
	return pagina_ && ventana_.centro_->currentWidget() == pagina_;
}

void Preparacion::mostrar()
{
	if (ventana_.pantallas_->currentIndex() != 0)
		return;
	if (!pagina_) {
		pagina_ = new PaginaPreparacion(*this);
		ventana_.centro_->addWidget(pagina_);
	}
	if (!abierta())
		antes_ = ventana_.centro_->currentWidget();
	ventana_.centro_->setCurrentWidget(pagina_);
	refrescar();
}

void Preparacion::ocultar()
{
	if (!abierta())
		return;
	if (antes_ && ventana_.centro_->indexOf(antes_) >= 0)
		ventana_.centro_->setCurrentWidget(antes_);
	else
		ventana_.centro_->setCurrentIndex(0);
}

QStringList Preparacion::faltan(bool deFondo)
{
	if (!deFondo || !faltanHace_.isValid() || faltanHace_.elapsed() > 30000) {
		faltan_ = ventana_.proyecto_->archivosQueFaltan();
		faltanHace_.start();
	}
	return faltan_;
}

void Preparacion::probarInternet(const Comprobacion &c)
{
	if (probandoInternet_ || (internetHace_.isValid() && internetHace_.elapsed() < 60000))
		return;
	probandoInternet_ = true;
	c.probar([viva = QPointer<Preparacion>(this)](bool bien, const QString &texto) {
		if (!viva)
			return;
		viva->probandoInternet_ = false;
		viva->internetBien_ = bien;
		viva->internetTexto_ = texto;
		viva->internetHace_.start();
	});
}

// Las comprobaciones de la ventana, como se ven en la página.
QList<Comprobacion> Preparacion::pasos()
{
	QList<Comprobacion> lista = ventana_.comprobaciones(true);
	lista.removeIf([](const Comprobacion &c) { return !c.alPreparar; });
	Comprobacion *servicio = nullptr;
	Comprobacion internet;
	bool hayInternet = false;
	for (Comprobacion &c : lista)
		if (c.clave == u"internet") {
			internet = c;
			hayInternet = true;
		} else if (c.clave == u"servicio") {
			servicio = &c;
		}
	// «YouTube» e «Internet» son un solo paso.
	if (servicio && hayInternet) {
		servicio->titulo = servicio->titulo == u"YouTube" ? u"YouTube e internet"_s : u"Servidor e internet"_s;
		// Solo se sale a internet en el programa de verdad o con la lista delante.
		if (internet.probar && (iniciada_ || abierta())) {
			probarInternet(internet);
			if (servicio->bien) {
				if (!internetHace_.isValid()) {
					servicio->pendiente = true;
					servicio->detalle = u"Comprobando…"_s;
				} else {
					servicio->bien = internetBien_;
					servicio->detalle =
						internetBien_ ? u"Listo para recibir la transmisión."_s : internetTexto_;
				}
			}
		}
		lista.removeIf([](const Comprobacion &c) { return c.clave == u"internet"; });
	}
	for (Comprobacion &c : lista) {
		if (c.clave == u"mesa")
			c.titulo = u"Audio de la mesa"_s;
		if (c.clave == u"camara")
			c.boton = u"Revisar"_s;
	}
	std::stable_sort(lista.begin(), lista.end(),
					 [](const Comprobacion &a, const Comprobacion &b) { return puesto(a.clave) < puesto(b.clave); });
	return lista;
}

void Preparacion::refrescar()
{
	if (!ventana_.proyecto_ || !ventana_.sesion_)
		return;
	const QList<Comprobacion> lista = pasos();
	int hechos = 0;
	for (const Comprobacion &c : lista)
		hechos += c.bien && !c.pendiente;
	pintarIndicador(hechos, int(lista.size()));
	if (abierta())
		pagina_->poner(lista);
}

void Preparacion::pintarIndicador(int hechos, int total)
{
	if (!indicador_)
		return;
	const bool todo = hechos == total;
	const QString corto = todo ? u"✓"_s : u"● %1/%2"_s.arg(hechos).arg(total);
	const QString largo = todo ? u"✓ Preparado"_s : u"● Preparado %1 de %2"_s.arg(hechos).arg(total);
	indicador_->setStyleSheet(todo ? u"color: #5ec28a;"_s : u"color: #ffb454; border-color: #ff9a1f;"_s);
	indicador_->setProperty("hechos", hechos);
	indicador_->setProperty("total", total);
	// La barra está casi llena: si no cabe entero, corto.
	indicador_->setText(largo);
	if (QWidget *barra = indicador_->parentWidget(); barra && barra->layout()) {
		barra->layout()->invalidate();
		if (barra->layout()->minimumSize().width() > ventana_.width() - 60)
			indicador_->setText(corto);
	}
}

void Preparacion::avisarSiFalla(const QString &motivo)
{
	if (!motivo.isEmpty())
		ventana_.dialogos.informar(&ventana_, u"Canal de YouTube"_s, motivo);
}

void Preparacion::agregarComprobaciones(QList<Comprobacion> &lista)
{
	const auto irCanal = [this] { ventana_.abrirConfiguracion(u"canal"_s); };
	using Estado = PasoCanal::Estado;
	if (canal_->caducado()) {
		Comprobacion c{u"Canal de YouTube"_s, u"El permiso caducó o se quitó. Vuelve a conectar el canal."_s, false,
					   false, u"Volver a conectar"_s, irCanal};
		c.clave = u"yt-canal"_s;
		lista.append(c);
		return;
	}
	if (!canal_->conectado())
		return;
	const auto paso = [&](const QString &titulo, const QString &clave, const PasoCanal &p) {
		if (p.estado == Estado::NoAplica)
			return;
		Comprobacion c{titulo, p.texto, p.estado != Estado::Atencion, false, u"Probar de nuevo"_s,
					   [this] { canal_->revisar(); }};
		c.clave = clave;
		c.pendiente = p.estado == Estado::Trabajando;
		if (clave == u"yt-titulo") {
			if (!canal_->candidatas().isEmpty()) {
				c.boton = u"Elegir…"_s;
				c.ir = [this] { elegirTransmision(); };
			} else if (canal_->enVivo()) {
				c.boton = u"Cambiar en vivo"_s;
				c.ir = [this] {
					if (ventana_.dialogos.confirmar(
							&ventana_, u"Cambiar lo que está en vivo"_s,
							u"Se cambiarán el título y la miniatura de la transmisión que la gente está viendo."_s,
							u"Cambiar"_s))
						canal_->cambiarEnVivo();
				};
			} else if (!canal_->tituloAnterior().isEmpty()) {
				c.boton = u"Volver al anterior"_s;
				c.opcional = true;
				c.ir = [this] { canal_->volverAlTituloAnterior(); };
			}
		}
		lista.append(c);
	};
	// Lo que hay que ver antes de pulsar «Transmitir» va arriba del diálogo.
	qsizetype arriba = std::min<qsizetype>(1, lista.size());
	// Fuera de horario no se toca nada; se puede elegir programa.
	if (!canal_->programa()) {
		Comprobacion c{u"Programa de YouTube"_s,
					   u"Ahora no es el horario de ningún programa: se transmite sin cambiar título ni miniatura."_s,
					   true, false, u"Elegir programa"_s, [this] { mostrar(); }};
		c.clave = u"yt-programa"_s;
		c.alPreparar = false;
		c.opcional = true;
		lista.insert(arriba++, c);
	} else {
		Comprobacion c{u"Saldrá en YouTube"_s,
					   u"«%1» · %2"_s.arg(canal_->tituloPrevisto(), privacidadEnPalabras(canal_->privacidad())),
					   true, false, {}, {}};
		c.clave = u"yt-saldra"_s;
		c.alPreparar = false;
		lista.insert(arriba++, c);
	}
	if (const QStringList juntas = canal_->juntas(); !juntas.isEmpty()) {
		Comprobacion c{u"Varias en espera"_s,
					   u"Hay %1 transmisiones esperando con tu clave y podrían salir juntas: «%2». Míralo en YouTube "
					   u"Studio."_s.arg(juntas.size())
						   .arg(juntas.join(u"», «"_s)),
					   false, false, {}, {}};
		c.clave = u"yt-juntas"_s;
		lista.insert(arriba++, c);
	}
	paso(u"Título de YouTube"_s, u"yt-titulo"_s, canal_->pasoTitulo());
	paso(u"Miniatura de YouTube"_s, u"yt-miniatura"_s, canal_->pasoMiniatura());
	// El permiso solo sale si hay algo que mirar.
	if (canal_->pasoPermiso().estado == Estado::Atencion)
		paso(u"Canal de YouTube"_s, u"yt-canal"_s, canal_->pasoPermiso());
}

void Preparacion::elegirTransmision()
{
	const QList<Canal::Transmision> hay = canal_->candidatas();
	// Sin ninguna del horario, también se puede crear otra.
	const bool crear = canal_->puedeCrear();
	const QDateTime ahora = canal_->entorno().ahora();
	QStringList botones;
	for (int i = 0; i < hay.size() && i < 5; ++i) {
		const QDateTime suya = hay.at(i).inicio.toTimeZone(ahora.timeRepresentation());
		botones.append(u"%1. %2 (%3)"_s.arg(i + 1).arg(
			hay.at(i).titulo.left(50),
			hay.at(i).sinHora() ? u"sin hora"_s
			: suya.date() == ahora.date() ? suya.toString(u"H:mm"_s)
										  : suya.toString(u"dd-MM-yyyy H:mm"_s)));
	}
	const int cuantas = int(botones.size());
	if (crear)
		botones.append(u"Crear una nueva"_s);
	botones.append(u"Ninguna"_s);
	const int r = ventana_.dialogos.elegir(
		&ventana_, u"¿Cuál es la transmisión de hoy?"_s,
		crear ? u"Con tu clave hay transmisiones sin la hora de hoy."_s : u"Hay varias programadas con tu clave."_s,
		botones);
	if (r >= 0 && r < cuantas)
		canal_->elegir(hay.at(r).id);
	else if (crear && r == cuantas &&
			 ventana_.dialogos.confirmar(&ventana_, u"Crear otra transmisión"_s,
										 u"Ya hay otra en YouTube con la misma clave. Al transmitir se creará una nueva y podrían salir las "
										 u"dos: míralo en YouTube Studio."_s,
										 u"Crear"_s))
		canal_->crearAunqueHaya();
}

void Preparacion::menuPrograma(QPushButton *boton)
{
	auto *menu = new QMenu(boton);
	menu->setObjectName(u"menuPrograma"_s);
	menu->setAttribute(Qt::WA_DeleteOnClose);
	const Canal::Ajustes &a = canal_->ajustes();
	for (const Canal::Programa &p : a.programas)
		if (p.completo())
			menu->addAction(Canal::etiqueta(p) + u" · "_s + p.nombre, this,
							[this, id = p.id] { avisarSiFalla(canal_->cambiarPrograma(id)); });
	menu->addSeparator();
	menu->addAction(u"Programa especial…"_s, this, [this] { especial({}); });
	if (!a.especiales.isEmpty()) {
		QMenu *antes = menu->addMenu(u"Especiales anteriores"_s);
		for (const Canal::Programa &p : a.especiales)
			antes->addAction(p.tituloEntero.isEmpty() ? p.nombre : p.tituloEntero, this,
							 [this, p] { especial(p); });
	}
	const Canal::Programa *actual = canal_->programa();
	if (canal_->elegidoAMano() || (actual && actual->especial))
		menu->addAction(u"Volver al programa automático"_s, this, [this] {
			// Un especial preparado para hoy deja de estar preparado.
			const Canal::Programa *p = canal_->programa();
			if (p && p->especial && p->fecha.isValid()) {
				Canal::Ajustes sin = canal_->ajustes();
				for (Canal::Programa &x : sin.especiales)
					if (x.id == p->id)
						x.fecha = {};
				canal_->ponerAjustes(sin);
			}
			canal_->volverAlAutomatico();
		});
	menu->popup(boton->mapToGlobal(QPoint(0, boton->height())));
}

void Preparacion::especial(const Canal::Programa &base)
{
	Canal::Programa p = base;
	if (editarEspecial(&ventana_, ventana_, *canal_, p))
		avisarSiFalla(canal_->ponerEspecial(p));
	refrescar();
}

void Preparacion::editarTitulo()
{
	const QString nuevo = ventana_.dialogos.texto(&ventana_, u"Título para esta transmisión"_s,
												  canal_->tituloPrevisto(), false);
	if (!nuevo.isEmpty())
		avisarSiFalla(canal_->editarTitulo(nuevo));
}

void Preparacion::otraMiniatura(const QString &ruta)
{
	const QString archivo = pedirMiniatura(&ventana_, ventana_, *canal_, ruta);
	if (!archivo.isEmpty())
		avisarSiFalla(canal_->otraMiniatura(archivo));
	refrescar();
}
