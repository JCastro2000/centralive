#include "boveda.h"

#include "estilo.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QDrag>
#include <QDragEnterEvent>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace {

constexpr auto tipoEntrada = "application/x-transmision-entrada";
constexpr int anchos[]{176, 200, 272};
constexpr int separacion = 10;

// Sin tildes ni mayúsculas, para buscar.
QString llano(const QString &texto)
{
	QString r = texto.normalized(QString::NormalizationForm_D);
	r.removeIf([](QChar c) { return c.category() == QChar::Mark_NonSpacing; });
	return r.toCaseFolded();
}
constexpr int esperaDobleClicMs = 300;

} // namespace

class Recuadro : public QFrame {
public:
	Recuadro(Boveda &boveda, const Entrada &entrada, int numero) : boveda_(boveda), id_(entrada.id)
	{
		setObjectName(u"recuadro"_s);
		setFixedWidth(boveda_.ancho_);
		nombre_ = llano(entrada.nombre);
		const TipoContenido tipo = entrada.contenido.tipo;
		audio_ = soloAudio(entrada.contenido);
		falta_ = esArchivo(tipo) && !QFileInfo::exists(entrada.contenido.dato);

		auto *todo = new QVBoxLayout(this);
		todo->setContentsMargins(1, 1, 1, 1);
		todo->setSpacing(0);

		auto *titular = new QFrame;
		titular->setObjectName(u"titular"_s);
		titular->setFixedHeight(30);
		auto *fila = new QHBoxLayout(titular);
		fila->setContentsMargins(10, 0, 6, 0);
		auto *n = new QLabel(QString::number(numero));
		n->setFixedWidth(20);
		auto *nombre = new QLabel(entrada.nombre);
		nombre->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
		nombre->setToolTip(entrada.nombre);
		fila->addWidget(n);
		fila->addWidget(nombre, 1);
		todo->addWidget(titular);

		imagen_ = new QLabel;
		imagen_->setFixedSize(boveda_.miniatura_);
		imagen_->setAlignment(Qt::AlignCenter);
		imagen_->setStyleSheet(u"background: black;"_s);
		todo->addWidget(imagen_);

		auto *destinos = new QHBoxLayout;
		destinos->setSpacing(0);
		todo->addLayout(destinos);
		const AccionesBoveda &acciones = boveda_.acciones_;
		if (tipo == TipoContenido::EntradaAudio) {
			// Está siempre en la mezcla: aquí se ve y se cambia si está abierta.
			abrir_ = Estilo::boton({});
			abrir_->setObjectName(u"abrirAudio"_s);
			connect(abrir_, &QPushButton::clicked, this, [this, &acciones] { acciones.sonido(id_); });
			destinos->addWidget(abrir_);
		} else if (audio_) {
			sonar_ = Estilo::boton(u"Sonar"_s, "", u"Suena sin cambiar la imagen"_s);
			connect(sonar_, &QPushButton::clicked, this, [this] {
				if (boveda_.sesion_->suena(id_))
					boveda_.acciones_.detenerAudio(id_);
				else
					boveda_.acciones_.lanzarHabitual(id_);
			});
			destinos->addWidget(sonar_);
		} else {
			youtube_ = Estilo::boton(u"YouTube"_s);
			sala_ = Estilo::boton(u"Sala"_s);
			auto *ambas = Estilo::boton(u"Ambas"_s);
			for (QPushButton *b : {youtube_, sala_, ambas})
				destinos->addWidget(b);
			connect(youtube_, &QPushButton::clicked, this,
					[this, &acciones] { acciones.lanzar(id_, {Salidas::youtube}); });
			connect(sala_, &QPushButton::clicked, this,
					[this, &acciones] { acciones.lanzar(id_, {Salidas::sala}); });
			connect(ambas, &QPushButton::clicked, this,
					[this, &acciones] { acciones.lanzar(id_, {Salidas::youtube, Salidas::sala}); });
		}

		auto *controles = new QHBoxLayout;
		controles->setSpacing(0);
		todo->addLayout(controles);
		reproducir_ = Estilo::botonIcono(Estilo::Icono::reproducir, u"Reproducir o pausar"_s);
		sonido_ = Estilo::botonIcono(Estilo::Icono::sonido, u"Sonido de esta entrada"_s);
		repetir_ = Estilo::botonIcono(Estilo::Icono::repetir, u"Repetir en bucle"_s);
		auto *ajustes = Estilo::botonIcono(Estilo::Icono::ajustes, u"Ajustes y volumen"_s);
		auto *quitar = Estilo::botonIcono(Estilo::Icono::quitar, u"Quitar de la bóveda"_s);
		for (QPushButton *b : {reproducir_, sonido_, repetir_, ajustes, quitar})
			controles->addWidget(b);
		if (tieneElementos(tipo) || tipo == TipoContenido::Presentacion) {
			auto *anterior = Estilo::botonIcono(Estilo::Icono::atras, u"Anterior"_s);
			auto *despues = Estilo::botonIcono(Estilo::Icono::adelante, u"Siguiente"_s);
			controles->insertWidget(0, anterior);
			controles->insertWidget(2, despues);
			connect(anterior, &QPushButton::clicked, this, [this] { boveda_.motor_.saltar(id_, -1); });
			connect(despues, &QPushButton::clicked, this, [this] { boveda_.motor_.saltar(id_, 1); });
		}

		const auto suena = [](TipoContenido t) {
			return t == TipoContenido::Camara || t == TipoContenido::Video || t == TipoContenido::Audio ||
				   t == TipoContenido::Lista || t == TipoContenido::EntradaAudio || t == TipoContenido::CamaraRed;
		};
		volumen_ = qRound(entrada.contenido.volumen * 100);
		conSonido_ = suena(tipo) || std::ranges::any_of(entrada.piezas, [&suena](const Pieza &p) {
						 return suena(p.contenido.tipo);
					 });
		sonido_->setEnabled(conSonido_);
		sonido_->setObjectName(u"sonido"_s);
		sonido_->setToolTip(u"Sonido de esta entrada. Volumen %1 %: botón derecho para cambiarlo"_s.arg(volumen_));
		sonido_->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(sonido_, &QWidget::customContextMenuRequested, this,
				[this](const QPoint &p) { boveda_.acciones_.volumen(id_, sonido_->mapToGlobal(p)); });
		repetir_->setEnabled(tipo == TipoContenido::Video || tipo == TipoContenido::Audio || tieneElementos(tipo));
		sonido_->setText(QString(QChar(entrada.contenido.audio ? Estilo::Icono::sonido : Estilo::Icono::silencio)));
		if (abrir_) {
			const bool abierta = entrada.contenido.audio;
			abrir_->setText(abierta ? u"ABIERTO: al aire"_s : u"Silenciado"_s);
			abrir_->setToolTip(abierta ? u"Silenciar"_s : u"Abrir: se oirá en la transmisión"_s);
			Estilo::marcar(abrir_, "activo", abierta ? u"negro"_s : QString());
		}
		Estilo::marcar(sonido_, "activo",
					   conSonido_ && entrada.contenido.audio ? u"si"_s : QString());
		Estilo::marcar(repetir_, "activo", entrada.contenido.repetir ? u"si"_s : QString());

		connect(reproducir_, &QPushButton::clicked, this, [this] {
			// Un audio que no suena no está en la mezcla: hay que lanzarlo.
			if (audio_ && !boveda_.sesion_->suena(id_))
				boveda_.acciones_.lanzarHabitual(id_);
			else
				boveda_.motor_.reproducir(id_, !boveda_.motor_.medio(id_).reproduciendo);
		});
		connect(sonido_, &QPushButton::clicked, this, [this, &acciones] { acciones.sonido(id_); });
		connect(repetir_, &QPushButton::clicked, this, [this, &acciones] { acciones.repetir(id_); });
		connect(ajustes, &QPushButton::clicked, this, [this, &acciones] { acciones.ajustes(id_); });
		connect(quitar, &QPushButton::clicked, this, [this, &acciones] { acciones.quitar(id_); });
	}

	const QUuid &id() const { return id_; }

	void ponerMiniatura(const QImage &imagen)
	{
		miniatura_ = imagen;
		componer();
	}

	void marca(const QString &texto)
	{
		if (!marca_) {
			if (texto.isEmpty())
				return;
			marca_ = new QLabel(imagen_);
			marca_->setObjectName(u"marca"_s);
			marca_->setStyleSheet(u"background: #7a1f24; color: white; padding: 2px 6px; font-weight: 700;"_s);
			marca_->move(4, 4);
		}
		marca_->setText(texto);
		marca_->adjustSize();
		marca_->setVisible(!texto.isEmpty());
	}

	void estado(const Sesion &sesion)
	{
		const bool yt = sesion.alAire(Salidas::youtube) == id_;
		const bool sala = sesion.alAire(Salidas::sala) == id_;
		QString como;
		if (yt || sesion.suena(id_))
			como = u"youtube"_s;
		else if (sesion.previo() == id_)
			como = u"previo"_s;
		else if (sala)
			como = u"sala"_s;
		Estilo::marcar(this, "estado", como);
		if (youtube_) {
			Estilo::marcar(youtube_, "activo", yt ? u"youtube"_s : QString());
			Estilo::marcar(sala_, "activo", sala ? u"sala"_s : QString());
		}
		if (sonar_)
			sonar_->setText(sesion.suena(id_) ? u"Detener"_s : u"Sonar"_s);
	}

	void refrescar()
	{
		const EstadoMedio m = boveda_.motor_.medio(id_);
		reproducir_->setEnabled(m.hay && (!m.elementos || m.reproduciendo || m.duracionMs > 0));
		reproducir_->setText(
			QString(QChar(m.reproduciendo ? Estilo::Icono::pausar : Estilo::Icono::reproducir)));
		componer();
	}

	// Solo se vuelve a pintar cuando cambia la imagen o lo que se escribe encima.
	void componer()
	{
		const EstadoMedio m = boveda_.motor_.medio(id_);
		const QString queda = m.hay && m.duracionMs ? u"-"_s + Estilo::reloj(m.duracionMs - m.posicionMs + 999)
													: QString();
		const bool apurado = m.reproduciendo && m.duracionMs - m.posicionMs <= 10000;
		const QString clave = u"%1 %2 %3 %4"_s.arg(miniatura_.cacheKey())
								  .arg(queda)
								  .arg(apurado)
								  .arg(width());
		if (clave == pintado_)
			return;
		pintado_ = clave;

		const qreal dpr = devicePixelRatioF();
		QPixmap dibujo;
		if (audio_ || miniatura_.isNull()) {
			dibujo = QPixmap(boveda_.miniatura_ * dpr);
			dibujo.fill(audio_ ? QColor(0x1c, 0x1d, 0x22) : QColor(Qt::black));
		} else {
			dibujo = QPixmap::fromImage(miniatura_);
		}
		dibujo.setDevicePixelRatio(dpr);
		QPainter p(&dibujo);
		if (audio_) {
			p.setPen(QColor(0xa9, 0xac, 0xb3));
			QFont letra(u"Segoe Fluent Icons"_s);
			letra.setPixelSize(34);
			p.setFont(letra);
			p.drawText(QRect(QPoint(), boveda_.miniatura_), Qt::AlignCenter, QString(QChar(0xE8D6)));
		}
		QFont letra(u"Consolas"_s);
		letra.setPixelSize(12);
		letra.setBold(true);
		p.setFont(letra);
		const auto etiqueta = [this, &p, &letra](const QString &texto, bool derecha, const QColor &color) {
			const int ancho = QFontMetrics(letra).horizontalAdvance(texto) + 12;
			const int x = derecha ? boveda_.miniatura_.width() - ancho - 5 : 5;
			const QRect caja(x, boveda_.miniatura_.height() - 23, ancho, 18);
			p.fillRect(caja, QColor(0, 0, 0, 200));
			p.setPen(color);
			p.drawText(caja, Qt::AlignCenter, texto);
		};
		if (falta_) {
			p.setPen(QColor(0xff, 0xb4, 0x54));
			p.drawText(QRect(QPoint(), boveda_.miniatura_), Qt::AlignCenter, u"Falta el archivo"_s);
		}
		if (!queda.isEmpty())
			etiqueta(queda, true, apurado ? QColor(0xff, 0x7b, 0x85) : QColor(Qt::white));
		if (conSonido_ && volumen_ < 100)
			etiqueta(u"Vol. %1 %"_s.arg(volumen_), false, Qt::white);
		p.end();
		imagen_->setPixmap(dibujo);
	}

protected:
	void contextMenuEvent(QContextMenuEvent *evento) override
	{
		pulsado_ = {};
		boveda_.acciones_.menu(id_, evento->globalPos());
	}

	void mousePressEvent(QMouseEvent *evento) override
	{
		if (evento->button() == Qt::LeftButton)
			pulsado_ = evento->position().toPoint();
	}

	void mouseMoveEvent(QMouseEvent *evento) override
	{
		if (!(evento->buttons() & Qt::LeftButton) || pulsado_.isNull() ||
			(evento->position().toPoint() - pulsado_).manhattanLength() < QApplication::startDragDistance())
			return;
		auto *arrastre = new QDrag(this);
		auto *datos = new QMimeData;
		datos->setData(QString::fromLatin1(tipoEntrada), id_.toByteArray());
		arrastre->setMimeData(datos);
		arrastre->setPixmap(grab().scaledToWidth(120, Qt::SmoothTransformation));
		pulsado_ = {};
		arrastre->exec(Qt::MoveAction);
	}

	void mouseReleaseEvent(QMouseEvent *evento) override
	{
		if (evento->button() == Qt::LeftButton && !pulsado_.isNull() && rect().contains(evento->position().toPoint()))
			boveda_.clic(id_);
		pulsado_ = {};
	}

	void mouseDoubleClickEvent(QMouseEvent *evento) override
	{
		if (evento->button() != Qt::LeftButton)
			return;
		pulsado_ = {};
		boveda_.doble(id_);
	}

public:
	QString nombre_;

private:
	Boveda &boveda_;
	const QUuid id_;
	bool audio_ = false;
	bool falta_ = false;
	bool conSonido_ = false;
	int volumen_ = 100;
	QImage miniatura_;
	QString pintado_;
	QPoint pulsado_;
	QLabel *marca_ = nullptr;
	QLabel *imagen_;
	QPushButton *youtube_ = nullptr;
	QPushButton *sala_ = nullptr;
	QPushButton *sonar_ = nullptr;
	QPushButton *reproducir_;
	QPushButton *sonido_;
	QPushButton *abrir_ = nullptr;
	QPushButton *repetir_;
};

Boveda::Boveda(Motor &motor, AccionesBoveda acciones, QMenu *agregar) : motor_(motor), acciones_(std::move(acciones))
{
	setObjectName(u"panel"_s);
	setAcceptDrops(true);
	auto *todo = new QVBoxLayout(this);
	todo->setContentsMargins(12, 8, 12, 8);
	todo->setSpacing(4);

	auto *cabecera = cabecera_ = new QHBoxLayout;
	auto *titulo = new QLabel(u"Bóveda"_s);
	titulo->setObjectName(u"titulo"_s);
	cabecera->addWidget(titulo);
	cabecera->addStretch();
	auto *buscar = new QLineEdit;
	buscar->setObjectName(u"buscar"_s);
	buscar->setPlaceholderText(u"Buscar por nombre"_s);
	buscar->setClearButtonEnabled(true);
	// Se encoge antes que ensanchar la ventana: a 1366 la cabecera va justa.
	buscar->setMinimumWidth(80);
	buscar->setMaximumWidth(200);
	// Solo toma el teclado si se hace clic en él: no roba los atajos.
	buscar->setFocusPolicy(Qt::ClickFocus);
	connect(buscar, &QLineEdit::textChanged, this, [this](const QString &texto) {
		buscado_ = llano(texto.trimmed());
		columnas_ = 0;
		colocar();
	});
	cabecera->addWidget(buscar, 1);
	auto *tamano = Estilo::boton(u"Tamaño"_s, "", u"Tamaño de los recuadros"_s);
	auto *tamanos = new QMenu(this);
	tamanos->setObjectName(u"tamanos"_s);
	for (const QString &nombre : {u"Pequeños"_s, u"Medianos"_s, u"Grandes"_s}) {
		const int i = int(tamanos_.size());
		QAction *a = tamanos->addAction(nombre);
		a->setCheckable(true);
		a->setChecked(i == tamano_);
		connect(a, &QAction::triggered, this, [this, i] {
			ponerTamano(i);
			acciones_.tamano(i);
		});
		tamanos_.append(a);
	}
	connect(tamano, &QPushButton::clicked, this,
			[tamano, tamanos] { tamanos->popup(tamano->mapToGlobal(QPoint(0, tamano->height()))); });
	cabecera->addWidget(tamano);
	auto *verTodo = Estilo::boton(u"Ver todo"_s, "", u"Todas las cámaras y entradas a la vez"_s);
	verTodo->setObjectName(u"verTodo"_s);
	connect(verTodo, &QPushButton::clicked, this, [this] { acciones_.verTodo(); });
	cabecera->addWidget(verTodo);
	auto *composicion = Estilo::boton(u"Nueva composición"_s);
	connect(composicion, &QPushButton::clicked, this, [this] { acciones_.nuevaComposicion(); });
	cabecera->addWidget(composicion);
	auto *boton = Estilo::boton(u"Agregar"_s, "claro");
	connect(boton, &QPushButton::clicked, this,
			[boton, agregar] { agregar->popup(boton->mapToGlobal(QPoint(0, boton->height()))); });
	cabecera->addWidget(boton);
	todo->addLayout(cabecera);

	auto *area = new QScrollArea;
	area->setWidgetResizable(true);
	area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	area->setFocusPolicy(Qt::NoFocus);
	contenedor_ = new QWidget;
	rejilla_ = new QGridLayout(contenedor_);
	rejilla_->setContentsMargins(0, 2, 0, 0);
	rejilla_->setSpacing(separacion);
	rejilla_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
	area->setWidget(contenedor_);
	todo->addWidget(area, 1);
	area_ = area;
	area->viewport()->installEventFilter(this);

	auto *pista = new QLabel(u"Un clic lo pone en previo, doble clic lo lanza a su destino habitual. Arrastra aquí "
							 u"imágenes, videos y audios."_s);
	pista->setProperty("tenue", true);
	pista->setWordWrap(true);
	todo->addWidget(pista);
	pista_ = pista;

	esperaClic_.setSingleShot(true);
	connect(&esperaClic_, &QTimer::timeout, this, [this] { acciones_.previo(pendiente_); });
	auto *cada = new QTimer(this);
	connect(cada, &QTimer::timeout, this, [this] { refrescar(); });
	cada->start(400);
	auto *dibujos = new QTimer(this);
	connect(dibujos, &QTimer::timeout, this, [this] { miniaturas(); });
	dibujos->start(50);
}

void Boveda::ponerBoton(QPushButton *boton)
{
	cabecera_->insertWidget(1, boton);
}

void Boveda::rehacer(const Sesion &sesion)
{
	sesion_ = &sesion;
	for (Recuadro *r : recuadros_) {
		r->hide();
		// Puede ser quien pidió el cambio.
		r->deleteLater();
	}
	recuadros_.clear();
	int numero = 0;
	for (const Entrada &entrada : sesion.proyecto().entradas())
	{
		recuadros_.append(new Recuadro(*this, entrada, ++numero));
		recuadros_.last()->setParent(contenedor_);
		recuadros_.last()->ponerMiniatura(motor_.ultimaMiniatura(entrada.id));
	}
	columnas_ = 0;
	colocar();
	estado(sesion);
	refrescar();
}

void Boveda::marcar(const QHash<QUuid, QString> &marcas)
{
	marcas_ = marcas;
	if (sesion_)
		estado(*sesion_);
}

void Boveda::estado(const Sesion &sesion)
{
	for (Recuadro *r : recuadros_) {
		r->estado(sesion);
		r->marca(marcas_.value(r->id()));
	}
}

void Boveda::refrescar()
{
	for (Recuadro *r : recuadros_)
		r->refrescar();
}

void Boveda::miniaturas()
{
	if (window()->isMinimized())
		return;
	// Solo las que se ven: el resto conserva la última.
	QList<QUuid> visibles;
	for (Recuadro *r : recuadros_)
		if (!r->visibleRegion().isEmpty())
			visibles.append(r->id());
	const qreal dpr = devicePixelRatioF();
	for (const Motor::Miniatura &m : motor_.miniaturas(visibles, miniatura_ * dpr))
		for (Recuadro *r : recuadros_)
			if (r->id() == m.entrada)
				r->ponerMiniatura(m.imagen);
}

void Boveda::ponerTamano(int tamano)
{
	tamano_ = std::clamp(tamano, 0, 2);
	ancho_ = anchos[tamano_];
	miniatura_ = QSize(ancho_ - 2, (ancho_ - 2) * 9 / 16);
	for (int i = 0; i < tamanos_.size(); ++i)
		tamanos_[i]->setChecked(i == tamano_);
	if (sesion_)
		rehacer(*sesion_);
}

bool Boveda::coincide(const Recuadro *recuadro) const
{
	return recuadro->nombre_.contains(buscado_);
}

void Boveda::colocar()
{
	const int disponible = width() - 24 - 12;
	const int columnas = std::max(1, (disponible + separacion) / (ancho_ + separacion));
	if (columnas == columnas_)
		return;
	columnas_ = columnas;
	for (Recuadro *r : recuadros_)
		rejilla_->removeWidget(r);
	int puesto = 0;
	for (Recuadro *r : recuadros_) {
		if (!coincide(r)) {
			r->hide();
			continue;
		}
		// Primero dentro de la rejilla: mostrado antes, sería una ventana suelta.
		rejilla_->addWidget(r, puesto / columnas, puesto % columnas);
		r->show();
		++puesto;
	}
}

bool Boveda::eventFilter(QObject *objeto, QEvent *evento)
{
	// Después de que la ventana termine de colocar.
	if (evento->type() == QEvent::Resize && objeto == area_->viewport() && acciones_.alto)
		QTimer::singleShot(0, this, [this] { acciones_.alto(); });
	return QFrame::eventFilter(objeto, evento);
}

int Boveda::altoPista() const
{
	return pista_->heightForWidth(area_->width()) + layout()->spacing();
}

int Boveda::sobra() const
{
	int fila = 0;
	for (const Recuadro *r : recuadros_)
		if (!r->isHidden())
			fila = std::max(fila, r->sizeHint().height() + 2);
	return area_->viewport()->height() + (pista_->isHidden() ? 0 : altoPista()) - fila;
}

void Boveda::verPista(bool ver)
{
	pista_->setVisible(ver);
}

void Boveda::resizeEvent(QResizeEvent *evento)
{
	QFrame::resizeEvent(evento);
	colocar();
}

void Boveda::clic(const QUuid &id)
{
	pendiente_ = id;
	previoAntes_ = sesion_->previo();
	esperaClic_.start(esperaDobleClicMs);
}

void Boveda::doble(const QUuid &id)
{
	if (esperaClic_.isActive())
		esperaClic_.stop();
	else if (pendiente_ == id && sesion_->previo() == id && previoAntes_ != id && !previoAntes_.isNull())
		// Doble clic lento: el primero ya se aplicó.
		acciones_.previo(previoAntes_);
	pendiente_ = QUuid();
	acciones_.lanzarHabitual(id);
}

void Boveda::dragEnterEvent(QDragEnterEvent *evento)
{
	if (evento->mimeData()->hasUrls() || evento->mimeData()->hasFormat(QString::fromLatin1(tipoEntrada)))
		evento->acceptProposedAction();
}

void Boveda::dragMoveEvent(QDragMoveEvent *evento)
{
	evento->acceptProposedAction();
}

void Boveda::dropEvent(QDropEvent *evento)
{
	const QString mime = QString::fromLatin1(tipoEntrada);
	if (evento->mimeData()->hasFormat(mime)) {
		const QUuid id(evento->mimeData()->data(mime));
		const QPoint punto = contenedor_->mapFrom(this, evento->position().toPoint());
		// Antes del primer recuadro que quede después del punto en que se suelta.
		int posicion = int(recuadros_.size());
		for (int i = 0; i < recuadros_.size(); ++i) {
			if (!coincide(recuadros_[i]))
				continue;
			const QRect r = recuadros_[i]->geometry();
			if (punto.y() < r.top() || (punto.y() <= r.bottom() && punto.x() < r.center().x())) {
				posicion = i + 1;
				break;
			}
		}
		const int actual = sesion_->proyecto().posicion(id);
		if (actual && actual < posicion && posicion <= recuadros_.size())
			--posicion;
		evento->acceptProposedAction();
		// Después de soltar: rehacer quita el recuadro que se está arrastrando.
		QMetaObject::invokeMethod(
			this, [this, id, posicion] { acciones_.mover(id, posicion); }, Qt::QueuedConnection);
		return;
	}
	QStringList rutas;
	for (const QUrl &url : evento->mimeData()->urls())
		if (url.isLocalFile())
			rutas.append(url.toLocalFile());
	evento->acceptProposedAction();
	if (!rutas.isEmpty())
		// Después de soltar, para no dejar al Explorador esperando.
		QMetaObject::invokeMethod(this, [this, rutas] { acciones_.archivos(rutas); }, Qt::QueuedConnection);
}
