#include "sala.h"

#include <QGuiApplication>
#include <QLabel>
#include <QTimer>
#include <QMenu>
#include <QMessageBox>
#include <QScreen>
#include <QShortcut>
#include <QWindow>

using namespace Qt::StringLiterals;

QString SalidaSala::identificador(const QScreen *pantalla)
{
	return pantalla->name() + u'|' + pantalla->manufacturer() + u'|' + pantalla->model() + u'|' +
		   pantalla->serialNumber();
}

QList<PantallaDisponible> SalidaSala::disponibles()
{
	if (simuladas)
		return simuladas();
	QList<PantallaDisponible> lista;
	for (const QScreen *p : QGuiApplication::screens())
		lista.append({identificador(p), p == QGuiApplication::primaryScreen()});
	return lista;
}

QString SalidaSala::clave(const char *nombre) const
{
	const QString grupo = salida_ == Salidas::sala ? u"sala"_s : u"salida/"_s + salida_.toString(QUuid::WithoutBraces);
	return grupo + u'/' + QLatin1StringView(nombre);
}

SalidaSala::SalidaSala(Motor &motor, QWidget *operador, QSettings &ajustes, const QUuid &salida,
					   const QString &nombre)
	: motor_(motor), salida_(salida), nombre_(nombre), operador_(operador), ajustes_(ajustes)
{
	// Windows tarda un momento en recolocar las pantallas; se revisa después.
	const auto luego = [this] { QMetaObject::invokeMethod(this, [this] { revisar(); }, Qt::QueuedConnection); };
	connect(qGuiApp, &QGuiApplication::screenAdded, this, luego);
	connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this, luego](QScreen *quitada) {
		// Antes de que Qt mueva la ventana a otra pantalla.
		if (ventana_ && identificador(quitada) == eleccion_.id) {
			quitarVentana();
			if (alAviso)
				alAviso(salida_ == Salidas::sala
							? u"Se desconectó el monitor de la sala. La salida volverá sola al reconectarlo."_s
							: u"Se desconectó el monitor de «%1». La salida volverá sola al reconectarlo."_s.arg(
								  nombre_));
		}
		luego();
	});
	connect(qGuiApp, &QGuiApplication::primaryScreenChanged, this, luego);
	atras_.setSingleShot(true);
	connect(&atras_, &QTimer::timeout, this, [this] { devolverAtras(); });
	vigilar_.setInterval(400);
	connect(&vigilar_, &QTimer::timeout, this, [this] { restaurar(); });
	// Al volver al programa, la ventana traída al frente vuelve detrás.
	if (operador_)
		operador_->installEventFilter(this);
}

SalidaSala::~SalidaSala()
{
	quitarVentana();
}

bool SalidaSala::eventFilter(QObject *objeto, QEvent *evento)
{
	// Alt+F4 sobre la sala.
	if (objeto == ventana_ && evento->type() == QEvent::Close) {
		evento->ignore();
		QMetaObject::invokeMethod(
			this,
			[this] {
				// ClickShare deja de compartirla: con algo al aire, se pregunta.
				if (enModoVentana() && enUso && enUso() && confirmarCierre && !confirmarCierre())
					return;
				cerrar();
			},
			Qt::QueuedConnection);
		return true;
	}
	if (objeto == operador_ && evento->type() == QEvent::WindowActivate && delante_)
		QMetaObject::invokeMethod(this, [this] { devolverAtras(); }, Qt::QueuedConnection);
	return false;
}

QWidget *SalidaSala::ventana() const
{
	return ventana_;
}

void SalidaSala::llenarMenu(QMenu &menu)
{
	int numero = 0;
	if (salida_ == Salidas::sala) {
		QAction *ventana = menu.addAction(u"En una ventana, para ClickShare"_s);
		ventana->setObjectName(u"salaEnVentana"_s);
		ventana->setCheckable(true);
		ventana->setChecked(enModoVentana());
		connect(ventana, &QAction::triggered, this, [this] { abrirEn(enVentana, false); });
		QAction *frente = menu.addAction(u"Traer al frente para elegirla en ClickShare"_s);
		frente->setObjectName(u"salaAlFrente"_s);
		frente->setEnabled(enModoVentana());
		// Después: al cerrarse el menú, el programa vuelve a quedar delante.
		connect(frente, &QAction::triggered, this, [this] { traerAlFrente(); }, Qt::QueuedConnection);
		menu.addAction(u"Cómo usarla con ClickShare…"_s, this, [this] {
				if (alAyuda)
					alAyuda();
			})->setObjectName(u"ayudaClickShare"_s);
		menu.addSeparator();
	}
	for (const QScreen *pantalla : QGuiApplication::screens()) {
		const bool principal = pantalla == QGuiApplication::primaryScreen();
		const QString id = identificador(pantalla);
		const QSize tamano = pantalla->geometry().size() * pantalla->devicePixelRatio();
		QAction *accion = menu.addAction(u"Monitor %1: %2 (%3x%4)%5"_s.arg(++numero)
											 .arg(pantalla->name())
											 .arg(tamano.width())
											 .arg(tamano.height())
											 .arg(principal ? u", pantalla del operador"_s : QString()));
		accion->setCheckable(true);
		accion->setChecked(visible() && eleccion_.id == id);
		connect(accion, &QAction::triggered, this, [this, id, principal] {
			if (principal &&
				QMessageBox::question(operador_, u"Sala en la pantalla del operador"_s,
									  u"La sala tapará este programa. Se cierra con la tecla Escape. ¿Continuar?"_s,
									  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
				return;
			abrirEn(id, principal);
		});
	}
	menu.addSeparator();
	menu.addAction(u"Identificar monitores"_s, this, [this] { identificar(); });
	QAction *prueba = menu.addAction(u"Imagen de prueba"_s);
	prueba->setCheckable(true);
	prueba->setChecked(motor_.tapa(salida_) == Tapa::Prueba);
	connect(prueba, &QAction::toggled, this,
			[this](bool poner) { motor_.ponerTapa(salida_, poner ? Tapa::Prueba : Tapa::Ninguna); });
	// Solo la sala se abre al iniciar; las demás salidas se eligen cada vez.
	if (salida_ == Salidas::sala) {
		QAction *alIniciar = menu.addAction(u"Abrir la sala al iniciar"_s);
		alIniciar->setCheckable(true);
		alIniciar->setChecked(abrirAlIniciar());
		connect(alIniciar, &QAction::toggled, this, [this](bool abrir) { ponerAbrirAlIniciar(abrir); });
	}
	QAction *cerrarla = menu.addAction(u"Cerrar la salida «%1»"_s.arg(nombre_));
	cerrarla->setEnabled(!eleccion_.id.isEmpty());
	connect(cerrarla, &QAction::triggered, this, [this] { cerrar(); });
}

void SalidaSala::abrirEn(const QString &id, bool enPrincipal)
{
	quitarVentana();
	eleccion_ = {id, enPrincipal};
	ajustes_.setValue(clave("monitor"), id);
	revisar();
}

void SalidaSala::iniciar()
{
	// Sin «enPrincipal»: al iniciar nunca tapa la pantalla del operador.
	if (abrirAlIniciar() && !monitorRecordado().isEmpty()) {
		eleccion_ = {monitorRecordado(), false};
		revisar();
	}
}

bool SalidaSala::abrirAlIniciar() const
{
	return ajustes_.value(clave("alIniciar"), false).toBool();
}

void SalidaSala::ponerAbrirAlIniciar(bool abrir)
{
	ajustes_.setValue(clave("alIniciar"), abrir);
}

QString SalidaSala::monitorRecordado() const
{
	return ajustes_.value(clave("monitor")).toString();
}

void SalidaSala::recordar(const QString &id)
{
	ajustes_.setValue(clave("monitor"), id);
}

QList<QWidget *> SalidaSala::identificar(int ms)
{
	QList<QWidget *> carteles;
	int numero = 0;
	for (QScreen *pantalla : QGuiApplication::screens()) {
		QString dice = QString::number(++numero);
		if (const QString que = rotulo ? rotulo(identificador(pantalla)) : QString(); !que.isEmpty())
			dice += u"<div style='font-size: 28px'>%1</div>"_s.arg(que.toHtmlEscaped());
		auto *cartel = new QLabel(dice, nullptr,
								  Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
		cartel->setAttribute(Qt::WA_ShowWithoutActivating);
		cartel->setAttribute(Qt::WA_DeleteOnClose);
		cartel->setAttribute(Qt::WA_QuitOnClose, false);
		cartel->setAlignment(Qt::AlignCenter);
		cartel->setStyleSheet(u"background: #17181c; color: white; font-size: 160px; font-weight: 700;"_s);
		const QRect area = pantalla->geometry();
		cartel->setScreen(pantalla);
		cartel->setGeometry(area.center().x() - 150, area.center().y() - 120, 300, 240);
		cartel->show();
		QTimer::singleShot(ms, cartel, [cartel] { cartel->close(); });
		carteles.append(cartel);
	}
	return carteles;
}

void SalidaSala::cerrar()
{
	eleccion_ = {};
	quitarVentana();
	if (alCambiar)
		alCambiar();
}

void SalidaSala::quitarVentana()
{
	if (!ventana_)
		return;
	vigilar_.stop();
	atras_.stop();
	delante_ = false;
	ventana_->soltar();
	ventana_->hide();
	ventana_->deleteLater();
	ventana_ = nullptr;
	if (alCambiar)
		alCambiar();
}

void SalidaSala::revisar()
{
	if (eleccion_.id == enVentana) {
		revisarModoVentana();
		return;
	}
	const int indice = pantallaDeSala(eleccion_, disponibles());
	if (indice < 0) {
		if (ventana_) {
			quitarVentana();
			if (alAviso)
				alAviso(salida_ == Salidas::sala
							? u"La salida de sala se cerró: su monitor ya no está disponible."_s
							: u"La salida «%1» se cerró: su monitor ya no está disponible."_s.arg(nombre_));
		}
		return;
	}
	QScreen *pantalla = QGuiApplication::screens().at(indice);
	if (!ventana_) {
		ventana_ = new Pantalla([this] {
			motor_.dibujarSalida(salida_);
		});
		ventana_->setWindowTitle(nombre_);
		ventana_->setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
		ventana_->setCursor(Qt::BlankCursor);
		ventana_->setAttribute(Qt::WA_QuitOnClose, false);
		ventana_->installEventFilter(this);
		auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), ventana_);
		connect(escape, &QShortcut::activated, this, [this] { cerrar(); });
	}
	ventana_->setScreen(pantalla);
	ventana_->setGeometry(pantalla->geometry());
	ventana_->showFullScreen();
	// El teclado sigue en el programa; en el monitor del operador, en la sala (Escape).
	if (pantalla != QGuiApplication::primaryScreen())
		operador_->activateWindow();
	if (alCambiar)
		alCambiar();
}
