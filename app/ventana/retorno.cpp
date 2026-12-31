// El retorno (la pantalla del escenario) y lo que la sala en ventana le pide a la ventana
// del programa. La franja va bajo la miniatura de la Sala.

#include "ventana.h"

#include "estilo.h"
#include "preparacion.h"

#include <QDialog>
#include <QDragEnterEvent>
#include <QGuiApplication>
#include <QScreen>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace {

// El mismo que arrastra la bóveda.
const QString tipoEntrada = u"application/x-transmision-entrada"_s;
const QString ayudaClickShare =
	u"1. Abre la ventana: botón del monitor «Sala», «En una ventana, para ClickShare».\n"
	"2. En ClickShare, elige compartir una aplicación y marca «Sala para ClickShare». Si no aparece en la "
	"lista, usa antes «Traer al frente para elegirla en ClickShare».\n"
	"3. No la minimices ni la cierres: si se cierra, ClickShare deja de compartirla y hay que volver a "
	"elegirla. Que quede detrás del programa está bien.\n"
	"4. Comparte solo esa ventana, no la pantalla: así no se ve nada más del PC."_s;

// Un texto en una línea que se corta con puntos suspensivos.
class Recortado : public QLabel {
public:
	using QLabel::QLabel;
	QSize minimumSizeHint() const override { return {20, QLabel::minimumSizeHint().height()}; }
	QSize sizeHint() const override { return minimumSizeHint(); }

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setPen(palette().color(QPalette::WindowText));
		p.drawText(rect(), Qt::AlignLeft | Qt::AlignVCenter, fontMetrics().elidedText(text(), Qt::ElideRight, width()));
	}
};

} // namespace

// Miniatura en vivo, qué enseña y sus dos botones.
class FranjaRetorno : public QFrame {
public:
	FranjaRetorno(Motor &motor)
	{
		setObjectName(u"franjaRetorno"_s);
		setAcceptDrops(true);
		auto *fila = new QHBoxLayout(this);
		fila->setContentsMargins(10, 4, 10, 8);
		fila->setSpacing(8);
		marco = new QFrame;
		auto *enMarco = new QVBoxLayout(marco);
		enMarco->setContentsMargins(2, 2, 2, 2);
		miniatura = new Pantalla([&motor] { motor.dibujarSalida(Salidas::retorno); });
		miniatura->setObjectName(u"miniaturaRetorno"_s);
		miniatura->setFixedSize(96, 54);
		miniatura->setCursor(Qt::PointingHandCursor);
		miniatura->setToolTip(u"Retorno, lo que ve el escenario. Clic para agrandar; arrastra aquí una entrada "
							  "para enviarla solo al retorno."_s);
		miniatura->installEventFilter(this);
		enMarco->addWidget(miniatura);
		fila->addWidget(marco);
		auto *columna = new QVBoxLayout;
		columna->setSpacing(4);
		auto *titulo = new QHBoxLayout;
		titulo->setSpacing(6);
		auto *nombre = new QLabel(u"Retorno"_s);
		nombre->setStyleSheet(u"font-weight: 700;"_s);
		estado = new Recortado;
		estado->setObjectName(u"estadoRetorno"_s);
		titulo->addWidget(nombre);
		titulo->addWidget(estado, 1);
		columna->addLayout(titulo);
		auto *botones = new QHBoxLayout;
		botones->setSpacing(6);
		enviar = Estilo::boton(u"Enviar el Previo"_s);
		enviar->setObjectName(u"retornoEnviar"_s);
		igual = Estilo::boton(u"Volver a igual"_s);
		igual->setObjectName(u"retornoIgual"_s);
		negro = Estilo::boton(u"Negro"_s);
		negro->setObjectName(u"retornoNegro"_s);
		for (QPushButton *b : {enviar, igual, negro}) {
			b->setStyleSheet(u"padding: 3px 8px;"_s);
			botones->addWidget(b);
		}
		botones->addStretch();
		columna->addLayout(botones);
		fila->addLayout(columna, 1);
	}

	void pintar(bool distinto, const QString &texto, bool aviso)
	{
		estado->setText(texto);
		estado->setToolTip(texto);
		estado->setStyleSheet(aviso ? u"color: #ff9a1f; font-weight: 700;"_s : u"color: #a9acb3;"_s);
		estado->update();
		marco->setStyleSheet(distinto ? u"QFrame { background: #ff9a1f; }"_s : u"QFrame { background: #3a3d45; }"_s);
		enviar->setVisible(!distinto);
		igual->setVisible(distinto);
		Estilo::marcar(igual, "activo", distinto ? u"sala"_s : QString());
	}

	QFrame *marco;
	Pantalla *miniatura;
	Recortado *estado;
	QPushButton *enviar, *igual, *negro;
	std::function<void()> alAgrandar;
	std::function<void(const QUuid &)> alSoltar;

protected:
	bool eventFilter(QObject *objeto, QEvent *evento) override
	{
		if (objeto == miniatura && evento->type() == QEvent::MouseButtonRelease &&
			static_cast<QMouseEvent *>(evento)->button() == Qt::LeftButton && alAgrandar)
			alAgrandar();
		return QFrame::eventFilter(objeto, evento);
	}
	void dragEnterEvent(QDragEnterEvent *evento) override
	{
		if (evento->mimeData()->hasFormat(tipoEntrada))
			evento->acceptProposedAction();
	}
	void dropEvent(QDropEvent *evento) override
	{
		if (!evento->mimeData()->hasFormat(tipoEntrada))
			return;
		evento->acceptProposedAction();
		if (alSoltar)
			alSoltar(QUuid(evento->mimeData()->data(tipoEntrada)));
	}
};

void Ventana::armarRetorno()
{
	franja_ = new FranjaRetorno(motor_);
	franja_->hide();
	franja_->alAgrandar = [this] { agrandarRetorno(); };
	franja_->alSoltar = [this](const QUuid &id) { soloAlRetorno(id); };
	franja_->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(franja_, &QWidget::customContextMenuRequested, this, [this](const QPoint &p) {
		QMenu menu(this);
		retorno().llenarMenu(menu);
		menu.exec(franja_->mapToGlobal(p));
	});
	connect(franja_->enviar, &QPushButton::clicked, this, [this] { enviarPrevioAlRetorno(); });
	connect(franja_->igual, &QPushButton::clicked, this, [this] { retornoIgual(); });
	connect(franja_->negro, &QPushButton::clicked, this, [this] { retornoNegro(); });
	salaMonitor_->agregarFranja(franja_);
	motor_.ponerPatenteEnRetorno(patenteEnRetorno());
}

void Ventana::quitarRetorno()
{
	delete franja_;
	franja_ = nullptr;
}

SalidaSala &Ventana::retorno()
{
	return salidaDe(Salidas::retorno);
}

bool Ventana::retornoActivo() const
{
	return ajustes_.value(u"retorno/activo"_s).toBool();
}

bool Ventana::patenteEnRetorno() const
{
	return ajustes_.value(u"retorno/patente"_s).toBool();
}

void Ventana::ponerPatenteEnRetorno(bool poner)
{
	ajustes_.setValue(u"retorno/patente"_s, poner);
	motor_.ponerPatenteEnRetorno(poner);
}

void Ventana::ponerRetorno(bool activo)
{
	SalidaSala &salida = retorno();
	if (!activo) {
		salida.cerrar();
		ajustes_.setValue(u"retorno/activo"_s, false);
		salida.ponerAbrirAlIniciar(false);
		retornoIgual();
		actualizar();
		return;
	}
	ajustes_.setValue(u"retorno/activo"_s, true);
	salida.ponerAbrirAlIniciar(true);
	const QList<MonitorDelPc> monitores = dialogos.monitores();
	// La recordada; si no, la primera pantalla que no sea la del operador ni la de la sala.
	QString monitor = salida.monitorRecordado();
	for (const MonitorDelPc &m : monitores)
		if (monitor.isEmpty() && !m.principal && m.id != salidaSala_->monitorRecordado())
			monitor = m.id;
	if (monitor.isEmpty())
		avisar(u"No hay una segunda pantalla libre para el retorno. Conéctala y elígela en Configuración, Salidas."_s);
	else
		salida.abrirEn(monitor, false);
	if (!monitor.isEmpty() && salidaSala_->visible() && salidaSala_->monitorRecordado() == monitor)
		avisar(u"La Sala y el retorno están en la misma pantalla."_s);
	actualizar();
}

void Ventana::iniciarSalidas()
{
	salidaSala_->iniciar();
	if (retornoActivo())
		retorno().iniciar();
}

void Ventana::enviarPrevioAlRetorno()
{
	if (sesion_->previo().isNull()) {
		avisar(u"El Previo está vacío: no hay nada que enviar al retorno."_s);
		return;
	}
	soloAlRetorno(sesion_->previo());
}

void Ventana::soloAlRetorno(const QUuid &id)
{
	if (!retornoActivo()) {
		avisar(u"El retorno está apagado: actívalo en Configuración, Salidas."_s);
		return;
	}
	const Entrada *e = proyecto_->buscar(id);
	if (!e)
		return;
	const QString nombre = e->nombre;
	if (soloAudio(e->contenido)) {
		avisar(u"«%1» no tiene imagen para el retorno."_s.arg(nombre));
		return;
	}
	motor_.ponerTapa(Salidas::retorno, Tapa::Ninguna);
	sesion_->lanzar(id, {Salidas::retorno});
	if (retornoMudo())
		avisar(u"«%1» se ve solo en el retorno, sin sonido."_s.arg(nombre));
	actualizar();
}

// Un video que solo está en el retorno no suena.
bool Ventana::retornoMudo() const
{
	const QUuid id = sesion_->alAire(Salidas::retorno);
	const Entrada *e = proyecto_->buscar(id);
	return e && e->contenido.audio && motor_.medio(id).hay && !sesion_->suena(id) &&
		   sesion_->alAire(Salidas::youtube) != id && sesion_->alAire(Salidas::sala) != id;
}

void Ventana::retornoIgual()
{
	motor_.ponerTapa(Salidas::retorno, Tapa::Ninguna);
	sesion_->seguirYouTube(Salidas::retorno, true);
	actualizar();
}

void Ventana::retornoNegro()
{
	sesion_->ponerNegro(Salidas::retorno, !sesion_->negroPropio(Salidas::retorno));
	actualizar();
}

void Ventana::pintarRetorno()
{
	if (!franja_)
		return;
	const bool activo = retornoActivo();
	franja_->setVisible(activo);
	if (!activo) {
		delete ampliado_;
		return;
	}
	const bool distinto = motor_.retornoDistinto();
	QString texto = u"Igual a la Sala"_s;
	if (distinto) {
		const Entrada *e = proyecto_->buscar(sesion_->alAire(Salidas::retorno));
		const QString que = motor_.tapa(Salidas::retorno) == Tapa::Prueba ? u"Imagen de prueba"_s
							: sesion_->negroPropio(Salidas::retorno)     ? u"Negro"_s
							: e                                           ? e->nombre
																		  : u"Nada"_s;
		texto = u"Distinto: %1%2"_s.arg(que, retornoMudo() ? u" (sin sonido)"_s : QString());
	}
	const bool sinPantalla = !retorno().visible();
	if (sinPantalla)
		texto = u"Sin pantalla. "_s + texto;
	franja_->pintar(distinto, texto, distinto || sinPantalla);
	franja_->enviar->setEnabled(!sesion_->previo().isNull());
	franja_->enviar->setToolTip(conAtajo(u"Enviar el Previo solo al retorno"_s, u"retorno:previo"_s));
	franja_->igual->setToolTip(conAtajo(u"Retorno igual a la Sala"_s, u"retorno:igual"_s));
	franja_->negro->setToolTip(conAtajo(u"Retorno a negro"_s, u"retorno:negro"_s));
	Estilo::marcar(franja_->negro, "activo", sesion_->negroPropio(Salidas::retorno) ? u"negro"_s : QString());
}

void Ventana::agrandarRetorno()
{
	if (ampliado_) {
		ampliado_->raise();
		ampliado_->activateWindow();
		return;
	}
	auto *dialogo = new QDialog(this);
	dialogo->setObjectName(u"retornoAmpliado"_s);
	dialogo->setWindowTitle(u"Retorno"_s);
	dialogo->setAttribute(Qt::WA_DeleteOnClose);
	auto *en = new QVBoxLayout(dialogo);
	en->setContentsMargins(0, 0, 0, 0);
	auto *pantalla = new Pantalla([this] { motor_.dibujarSalida(Salidas::retorno); });
	pantalla->setMinimumSize(640, 360);
	en->addWidget(pantalla);
	dialogo->resize(800, 450);
	ampliado_ = dialogo;
	dialogo->show();
}

// ---- Lo que las salidas le piden al programa ------------------------------------

void Ventana::conectarSalida(SalidaSala &salida)
{
	salida.rotulo = [this](const QString &monitor) { return rotuloDeMonitor(monitor); };
	salida.alAyuda = [this] { dialogos.informar(this, u"Sala para ClickShare"_s, ayudaClickShare); };
	salida.enUso = [this] {
		return sesion_ && (!sesion_->alAire(Salidas::sala).isNull() || motor_.letraVisible(Salidas::sala));
	};
	salida.confirmarCierre = [this] {
		return dialogos.confirmar(
			this, u"Cerrar la ventana de la Sala"_s,
			u"Si ClickShare la está compartiendo, dejará de hacerlo y la sala no verá nada. ¿Cerrarla?"_s,
			u"Cerrar"_s);
	};
}

// Qué salidas hay en ese monitor, para «Identificar».
QString Ventana::rotuloDeMonitor(const QString &monitor) const
{
	QStringList lista;
	const QScreen *principal = QGuiApplication::primaryScreen();
	const QString sala = salidaSala_->monitorRecordado();
	if (sala == monitor)
		lista.append(u"Sala"_s);
	else if (sala == SalidaSala::enVentana && SalidaSala::identificador(principal) == monitor)
		lista.append(u"Sala (ventana)"_s);
	for (auto it = otrasSalidas_.constBegin(); it != otrasSalidas_.constEnd(); ++it) {
		const Salida *datos = proyecto_->buscarSalida(it.key());
		const bool es = it.key() == Salidas::retorno ? retornoActivo() : it.value()->visible();
		if (es && it.value()->monitorRecordado() == monitor)
			lista.append(it.key() == Salidas::retorno ? u"Retorno"_s : datos ? datos->nombre : u"Salida"_s);
	}
	return lista.join(u", "_s);
}

void Ventana::comprobarSalidas(QList<Comprobacion> &lista)
{
	const auto menuDe = [this](QWidget *ancla, SalidaSala *salida) {
		QMenu menu(this);
		salida->llenarMenu(menu);
		menu.exec(ancla->mapToGlobal(QPoint(0, ancla->height())));
	};
	Comprobacion sala{u"Sala"_s, {}, false, false, u"Elegir monitor"_s, [this] { monitorSala_->click(); }};
	sala.clave = u"sala"_s;
	if (salidaSala_->monitorRecordado() == SalidaSala::enVentana) {
		const bool minimizada = salidaSala_->minimizada();
		sala.bien = salidaSala_->visible() && !minimizada;
		sala.detalle = sala.bien    ? u"La ventana para ClickShare está abierta."_s
					   : minimizada ? u"La ventana para ClickShare está minimizada."_s
									: u"La ventana para ClickShare no está abierta."_s;
	} else {
		sala.bien = salidaSala_->visible();
		sala.detalle = sala.bien ? u"Se está mostrando en su pantalla."_s : u"La sala no está abierta."_s;
	}
	// Sin pantalla para la sala, no es un paso que falte.
	sala.alPreparar =
		salidaSala_->visible() || !salidaSala_->monitorRecordado().isEmpty() || dialogos.monitores().size() > 1;
	lista.append(sala);
	if (!retornoActivo())
		return;
	const bool hay = retorno().visible();
	Comprobacion vuelta{u"Retorno"_s,
						hay ? u"La pantalla del escenario está puesta."_s
							: u"No está su pantalla: revisa el cable."_s,
						hay,
						false,
						u"Elegir pantalla"_s,
						[this, menuDe] { menuDe(franja_, &retorno()); }};
	vuelta.clave = u"retorno"_s;
	lista.append(vuelta);
}
