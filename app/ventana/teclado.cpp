#include "teclado.h"

#define NOMINMAX
#include <windows.h>

#include "estilo.h"
#include "visca.h"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QTableWidget>
#include <QTextEdit>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace {

bool escribiendo(const QWidget *w)
{
	if (const auto *combo = qobject_cast<const QComboBox *>(w))
		return combo->isEditable();
	return qobject_cast<const QLineEdit *>(w) || qobject_cast<const QTextEdit *>(w) ||
		   qobject_cast<const QPlainTextEdit *>(w) || qobject_cast<const QAbstractSpinBox *>(w);
}

// «w» es un campo o está dentro de uno, como el botón de borrar de un buscador.
bool enCampo(const QWidget *w)
{
	for (; w && !w->isWindow(); w = w->parentWidget())
		if (escribiendo(w))
			return true;
	return false;
}

bool hayDialogo()
{
	return QApplication::activeModalWidget() || QApplication::activePopupWidget();
}

} // namespace

QList<AccionTeclado> accionesDeTeclado()
{
	QList<AccionTeclado> lista{
		{u"lanzar"_s, u"Lanzar el previo con la transición"_s},
		{u"corte"_s, u"Lanzar el previo con corte"_s},
		{u"negro"_s, u"Todo a negro"_s},
		{u"negro:youtube"_s, u"YouTube a negro"_s},
		{u"negro:sala"_s, u"Sala a negro"_s},
		{u"logo:youtube"_s, u"Logo en YouTube"_s},
		{u"logo:sala"_s, u"Logo en la sala"_s},
		{u"pausa"_s, u"Reproducir o pausar lo que está al aire"_s},
		{u"inicio"_s, u"Volver al inicio de lo que está al aire"_s},
		{u"silencio:mesa"_s, u"Silenciar o activar la mesa"_s},
		{u"silencio:general"_s, u"Silenciar o activar la transmisión"_s},
		{u"grabar"_s, u"Grabar o detener la grabación"_s},
		{u"transmitir"_s, u"Transmitir o detener la transmisión"_s},
		{u"repeticion:guardar"_s, u"Guardar la repetición (los últimos segundos)"_s},
		{u"repeticion"_s, u"Activar o desactivar la repetición"_s},
		{u"camaraVirtual"_s, u"Activar o desactivar la cámara virtual"_s},
		{u"captura:youtube"_s, u"Captura de YouTube"_s},
		{u"captura:sala"_s, u"Captura de la sala"_s},
		{u"sala"_s, u"Abrir o cerrar la sala"_s},
		{u"retorno:previo"_s, u"Enviar el Previo al retorno"_s},
		{u"retorno:igual"_s, u"Retorno igual a la Sala"_s},
		{u"retorno:negro"_s, u"Retorno a negro"_s},
		{u"patente"_s, u"Aviso de patente"_s},
		{u"himnos"_s, u"Buscar un himno"_s},
		{u"biblia"_s, u"Buscar un versículo"_s},
		{u"letra:siguiente"_s, u"Siguiente parte de la letra"_s},
		{u"letra:anterior"_s, u"Parte anterior de la letra"_s},
		{u"letra:quitar"_s, u"Quitar la letra"_s},
		{u"culto:siguiente"_s, u"Avanzar en el orden del culto"_s},
		{u"culto:anterior"_s, u"Retroceder en el orden del culto"_s},
		{u"automatizacion:cancelar"_s, u"Detener la automatización"_s},
		{u"deshacer"_s, u"Deshacer"_s},
		{u"rehacer"_s, u"Rehacer"_s},
		{u"guardar"_s, u"Guardar el proyecto"_s},
		{u"atajos"_s, u"Ver la lista de atajos"_s},
		{u"camara"_s, u"Abrir la cámara PTZ"_s},
		{u"verTodo"_s, u"Ver todas las entradas a la vez"_s},
		{u"ptz:detener"_s, u"Detener la cámara PTZ"_s},
		{u"ptz:seguir"_s, u"Seguir o pausar el seguimiento de la cámara"_s},
		{u"ptz:alternar"_s, u"Alternar cámara general y PTZ"_s},
		{u"ptz:anterior"_s, u"Posición anterior de la cámara PTZ"_s},
		{u"ptz:siguiente"_s, u"Posición siguiente de la cámara PTZ"_s},
	};
	for (int n = 1; n <= Visca::memorias; ++n)
		lista.append({u"ptz:%1"_s.arg(n), u"Cámara PTZ a la posición %1"_s.arg(n)});
	// Por su lugar en la lista de salidas: el perfil sirve para cualquier proyecto.
	for (int n = 1; n <= 4; ++n) {
		lista.append({u"negro:agregada:%1"_s.arg(n), u"Salida agregada %1 a negro"_s.arg(n)});
		lista.append({u"logo:agregada:%1"_s.arg(n), u"Logo en la salida agregada %1"_s.arg(n)});
	}
	for (int n = 1; n <= 9; ++n)
		lista.append({u"automatizacion:%1"_s.arg(n), u"Automatización %1"_s.arg(n)});
	for (int n = 1; n <= Atajos::entradas; ++n)
		lista.append({u"previo:%1"_s.arg(n), u"Poner en previo la entrada %1"_s.arg(n)});
	for (int n = 1; n <= Atajos::entradas; ++n)
		lista.append({u"lanzar:%1"_s.arg(n), u"Lanzar la entrada %1"_s.arg(n)});
	return lista;
}

QString nombreDeAccion(const QString &id)
{
	for (const AccionTeclado &a : accionesDeTeclado())
		if (a.id == id)
			return a.nombre;
	return id;
}

QString nombreDeTeclas(const QString &teclas)
{
	static const std::pair<QString, QString> nombres[] = {
		{u"Space"_s, u"Espacio"_s}, {u"Shift"_s, u"Mayús"_s},       {u"Del"_s, u"Supr"_s},
		{u"Ins"_s, u"Insert"_s},    {u"PgUp"_s, u"RePág"_s},        {u"PgDown"_s, u"AvPág"_s},
		{u"Home"_s, u"Inicio"_s},   {u"End"_s, u"Fin"_s},           {u"Return"_s, u"Enter"_s},
		{u"Left"_s, u"Izquierda"_s},{u"Right"_s, u"Derecha"_s},     {u"Up"_s, u"Arriba"_s},
		{u"Down"_s, u"Abajo"_s},    {u"Backspace"_s, u"Retroceso"_s}};
	QStringList partes = teclas.split(u'+', Qt::SkipEmptyParts);
	for (QString &parte : partes)
		for (const auto &[de, a] : nombres)
			if (parte == de) {
				parte = a;
				break;
			}
	// La tecla «+» se pierde al partir.
	if (teclas.endsWith(u'+'))
		partes.append(u"+"_s);
	return partes.join(u'+');
}

QString teclasDe(const QKeyEvent &evento)
{
	const int tecla = evento.key();
	if (tecla == 0 || tecla == Qt::Key_unknown || tecla == Qt::Key_Control || tecla == Qt::Key_Shift ||
		tecla == Qt::Key_Alt || tecla == Qt::Key_AltGr || tecla == Qt::Key_Meta)
		return {};
	const Qt::KeyboardModifiers m = evento.modifiers() & (Qt::ControlModifier | Qt::ShiftModifier |
														  Qt::AltModifier | Qt::MetaModifier);
	return QKeySequence(QKeyCombination(m, Qt::Key(tecla))).toString(QKeySequence::PortableText);
}

Teclado::Teclado(QMainWindow &ventana) : ventana_(ventana)
{
	qApp->installEventFilter(this);
}

Teclado::~Teclado()
{
	soltarGlobales();
}

void Teclado::soltarGlobales()
{
	if (quitar_)
		for (auto it = globales_.constBegin(); it != globales_.constEnd(); ++it)
			quitar_(it.key());
	globales_.clear();
}

QStringList Teclado::poner(const QJsonObject &cambios, const Registrar &registrar, const Quitar &quitar)
{
	soltarGlobales();
	cambios_ = cambios;
	quitar_ = quitar;
	QStringList fallidas;
	fallos_.clear();
	int id = 0;
	for (const AccionTeclado &accion : accionesDeTeclado())
		for (const Atajo &a : Atajos::de(cambios_, accion.id)) {
			if (!a.global)
				continue;
			Fallo motivo = Fallo::NoVale;
			if (Atajos::valeEnSegundoPlano(a.teclas)) {
				++id;
				const RegistroGlobal r = registrar
											 ? registrar(id, QKeySequence(a.teclas, QKeySequence::PortableText))
											 : RegistroGlobal::Rechazado;
				if (r == RegistroGlobal::Puesto) {
					globales_.insert(id, {accion.id, a.teclas});
					continue;
				}
				motivo = r == RegistroGlobal::Ocupado ? Fallo::Ocupado : Fallo::Rechazado;
			}
			fallos_.insert(accion.id + u' ' + a.teclas, motivo);
			fallidas.append(accion.id);
		}
	return fallidas;
}

bool Teclado::global(const QString &accion, const QString &teclas) const
{
	return std::ranges::any_of(globales_,
							   [&](const Global &g) { return g.accion == accion && g.teclas == teclas; });
}

Teclado::Fallo Teclado::fallo(const QString &accion, const QString &teclas) const
{
	return fallos_.value(accion + u' ' + teclas, Fallo::Ninguno);
}

bool Teclado::puede(const QString &accion) const
{
	// Parar la cámara no espera a que se cierre nada.
	return accion == u"ptz:detener"_s || (!hayDialogo() && (!admite || admite(accion)));
}

void Teclado::pulsadoGlobal(int id)
{
	const auto it = globales_.constFind(id);
	if (it == globales_.constEnd() || !puede(it->accion))
		return;
	// Con el programa delante, un campo en el que se escribe también manda.
	if (it->accion != u"ptz:detener"_s && QApplication::activeWindow() == &ventana_ &&
		escribiendo(ventana_.focusWidget()))
		return;
	if (ejecutar)
		ejecutar(it->accion);
}

bool Teclado::eventFilter(QObject *objeto, QEvent *evento)
{
	const bool pulsa = evento->type() == QEvent::MouseButtonPress;
	if ((!pulsa && evento->type() != QEvent::KeyPress) || !objeto->isWidgetType())
		return false;
	auto *donde = static_cast<QWidget *>(objeto);
	if (donde->window() != &ventana_ || hayDialogo())
		return false;
	// En la pantalla principal, Escape o un clic fuera de un campo le quitan el cursor:
	// si no, el Espacio escribiría en él en vez de lanzar.
	QWidget *con = ventana_.focusWidget();
	const bool escape = !pulsa && static_cast<QKeyEvent *>(evento)->key() == Qt::Key_Escape;
	if (con && escribiendo(con) && (!admite || admite(u"lanzar"_s)) && (escape || (pulsa && !enCampo(donde)))) {
		con->clearFocus();
		ventana_.setFocus();
		return escape;
	}
	if (pulsa)
		return false;
	// La pulsación sube por los padres: también hay que mirar quién tiene el cursor.
	if (escribiendo(donde) || escribiendo(ventana_.focusWidget()))
		return false;
	// Una captura en marcha se queda con todo.
	if (dynamic_cast<CapturaTeclas *>(donde))
		return false;
	auto *tecla = static_cast<QKeyEvent *>(evento);
	const QString teclas = teclasDe(*tecla);
	if (teclas.isEmpty())
		return false;
	for (const AccionTeclado &accion : accionesDeTeclado())
		for (const Atajo &a : Atajos::de(cambios_, accion.id))
			if (a.teclas.compare(teclas, Qt::CaseInsensitive) == 0 && puede(accion.id)) {
				if (!tecla->isAutoRepeat() && ejecutar)
					ejecutar(accion.id);
				return true;
			}
	return false;
}

CapturaTeclas::CapturaTeclas(const QString &teclas, std::function<void(const QString &)> alCapturar)
	: teclas_(teclas), alCapturar_(std::move(alCapturar))
{
	setText(teclas_.isEmpty() ? u"Agregar"_s : nombreDeTeclas(teclas_));
	setCursor(Qt::PointingHandCursor);
	connect(this, &QPushButton::clicked, this, [this] {
		capturando_ = true;
		setText(u"Pulsa las teclas… (Esc cancela)"_s);
		setFocus();
	});
}

void CapturaTeclas::terminar()
{
	capturando_ = false;
	setText(teclas_.isEmpty() ? u"Agregar"_s : nombreDeTeclas(teclas_));
}

bool CapturaTeclas::event(QEvent *evento)
{
	if (capturando_ && evento->type() == QEvent::ShortcutOverride) {
		evento->accept();
		return true;
	}
	// El tabulador y el espacio también se pueden capturar.
	if (capturando_ && evento->type() == QEvent::KeyRelease)
		return true;
	if (capturando_ && evento->type() == QEvent::KeyPress) {
		auto *tecla = static_cast<QKeyEvent *>(evento);
		if (tecla->key() == Qt::Key_Escape) {
			terminar();
			return true;
		}
		const QString teclas = teclasDe(*tecla);
		if (teclas.isEmpty() || tecla->isAutoRepeat())
			return true;
		terminar();
		if (alCapturar_)
			alCapturar_(teclas);
		return true;
	}
	return QPushButton::event(evento);
}

void CapturaTeclas::focusOutEvent(QFocusEvent *evento)
{
	if (capturando_)
		terminar();
	QPushButton::focusOutEvent(evento);
}

QDialog *listaDeAtajos(QWidget *parent, const QJsonObject &cambios)
{
	auto *d = new QDialog(parent);
	d->setObjectName(u"listaAtajos"_s);
	d->setWindowTitle(u"Atajos de teclado"_s);
	d->setAttribute(Qt::WA_DeleteOnClose);
	d->resize(560, 620);
	auto *en = new QVBoxLayout(d);
	auto *tabla = new QTableWidget(0, 2);
	tabla->setObjectName(u"tablaAtajos"_s);
	tabla->setHorizontalHeaderLabels({u"Acción"_s, u"Teclas"_s});
	tabla->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
	tabla->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	tabla->verticalHeader()->hide();
	tabla->setEditTriggers(QAbstractItemView::NoEditTriggers);
	tabla->setSelectionMode(QAbstractItemView::NoSelection);
	tabla->setShowGrid(false);
	for (const AccionTeclado &accion : accionesDeTeclado()) {
		QStringList teclas;
		for (const Atajo &a : Atajos::de(cambios, accion.id))
			teclas.append(nombreDeTeclas(a.teclas) + (a.global ? u" (en segundo plano)"_s : QString()));
		// Solo las que tienen alguno: el resto se asigna en Configuración.
		if (teclas.isEmpty())
			continue;
		const int fila = tabla->rowCount();
		tabla->insertRow(fila);
		tabla->setItem(fila, 0, new QTableWidgetItem(accion.nombre));
		tabla->setItem(fila, 1, new QTableWidgetItem(teclas.join(u",  "_s)));
	}
	en->addWidget(tabla);
	auto *nota = new QLabel(u"Se cambian en Configuración, Atajos de teclado."_s);
	nota->setProperty("tenue", true);
	en->addWidget(nota);
	auto *botones = new QDialogButtonBox;
	botones->addButton(u"Cerrar"_s, QDialogButtonBox::RejectRole);
	QObject::connect(botones, &QDialogButtonBox::rejected, d, &QDialog::reject);
	en->addWidget(botones);
	return d;
}

namespace {

// La tecla de Windows de una tecla de Qt; 0 si no se sabe.
UINT teclaDeWindows(int tecla)
{
	if (tecla >= Qt::Key_A && tecla <= Qt::Key_Z)
		return UINT(tecla);
	if (tecla >= Qt::Key_0 && tecla <= Qt::Key_9)
		return UINT(tecla);
	if (tecla >= Qt::Key_F1 && tecla <= Qt::Key_F24)
		return VK_F1 + UINT(tecla - Qt::Key_F1);
	switch (tecla) {
	case Qt::Key_Space: return VK_SPACE;
	case Qt::Key_Return:
	case Qt::Key_Enter: return VK_RETURN;
	case Qt::Key_Escape: return VK_ESCAPE;
	case Qt::Key_Tab: return VK_TAB;
	case Qt::Key_Backspace: return VK_BACK;
	case Qt::Key_Insert: return VK_INSERT;
	case Qt::Key_Delete: return VK_DELETE;
	case Qt::Key_Home: return VK_HOME;
	case Qt::Key_End: return VK_END;
	case Qt::Key_PageUp: return VK_PRIOR;
	case Qt::Key_PageDown: return VK_NEXT;
	case Qt::Key_Left: return VK_LEFT;
	case Qt::Key_Right: return VK_RIGHT;
	case Qt::Key_Up: return VK_UP;
	case Qt::Key_Down: return VK_DOWN;
	case Qt::Key_Pause: return VK_PAUSE;
	}
	// Los signos dependen del teclado.
	if (tecla < 0x100) {
		const SHORT v = VkKeyScanW(wchar_t(tecla));
		if (v != -1)
			return UINT(v & 0xFF);
	}
	return 0;
}

} // namespace

RegistroGlobal registrarAtajoGlobal(quintptr ventana, int id, const QKeySequence &teclas)
{
	if (teclas.isEmpty())
		return RegistroGlobal::Rechazado;
	const QKeyCombination combinacion = teclas[0];
	const Qt::KeyboardModifiers m = combinacion.keyboardModifiers();
	const UINT tecla = teclaDeWindows(combinacion.key());
	const UINT modificadores = MOD_NOREPEAT | (m & Qt::ControlModifier ? MOD_CONTROL : 0) |
							   (m & Qt::ShiftModifier ? MOD_SHIFT : 0) | (m & Qt::AltModifier ? MOD_ALT : 0) |
							   (m & Qt::MetaModifier ? MOD_WIN : 0);
	if (!tecla)
		return RegistroGlobal::Rechazado;
	if (RegisterHotKey(reinterpret_cast<HWND>(ventana), id, modificadores, tecla))
		return RegistroGlobal::Puesto;
	return GetLastError() == ERROR_HOTKEY_ALREADY_REGISTERED ? RegistroGlobal::Ocupado : RegistroGlobal::Rechazado;
}

void quitarAtajoGlobal(quintptr ventana, int id)
{
	UnregisterHotKey(reinterpret_cast<HWND>(ventana), id);
}

int atajoGlobalDe(const void *mensaje)
{
	const MSG *m = static_cast<const MSG *>(mensaje);
	return m->message == WM_HOTKEY ? int(m->wParam) : -1;
}
