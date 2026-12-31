#include "canal_dialogos.h"

#include "estilo.h"
#include "ventana.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QRadioButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QTextBrowser>
#include <QThread>
#include <QTimeEdit>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace {

const QString filtroImagenes = u"Imágenes (*.jpg *.jpeg *.png *.webp *.bmp *.gif *.heic *.heif)"_s;
constexpr int anchoVista = 384, altoVista = 216;

void llenarPrivacidad(QComboBox *c, const QString &actual)
{
	c->addItem(u"Pública"_s, u"public"_s);
	c->addItem(u"No listada"_s, u"unlisted"_s);
	c->addItem(u"Privada"_s, u"private"_s);
	c->setCurrentIndex(std::max(0, c->findData(actual)));
}

// Un diálogo con su contenido desplazable y Aceptar/Cancelar abajo.
struct Marco {
	QDialog dialogo;
	QVBoxLayout *en = nullptr;
	QHBoxLayout *abajo = nullptr;
	QLabel *error = nullptr;
	QPushButton *aceptar = nullptr;

	Marco(QWidget *parent, const QString &nombre, const QString &titulo, const QString &si) : dialogo(parent)
	{
		dialogo.setObjectName(nombre);
		dialogo.setWindowTitle(titulo);
		auto *todo = new QVBoxLayout(&dialogo);
		auto *zona = new QScrollArea;
		zona->setWidgetResizable(true);
		zona->setFrameShape(QFrame::NoFrame);
		auto *dentro = new QWidget;
		en = new QVBoxLayout(dentro);
		en->setContentsMargins(0, 0, 8, 0);
		zona->setWidget(dentro);
		todo->addWidget(zona, 1);
		error = new QLabel;
		error->setObjectName(u"error"_s);
		error->setStyleSheet(u"color: #ffb454; font-weight: 600;"_s);
		error->setWordWrap(true);
		todo->addWidget(error);
		abajo = new QHBoxLayout;
		abajo->addStretch();
		auto *cancelar = Estilo::boton(u"Cancelar"_s);
		cancelar->setObjectName(u"cancelar"_s);
		aceptar = Estilo::boton(si, "claro");
		aceptar->setObjectName(u"aceptar"_s);
		abajo->addWidget(cancelar);
		abajo->addWidget(aceptar);
		todo->addLayout(abajo);
		QObject::connect(cancelar, &QPushButton::clicked, &dialogo, &QDialog::reject);
		dialogo.resize(640, 700);
	}
};

} // namespace

// ---- La miniatura --------------------------------------------------------------

SelectorMiniatura::SelectorMiniatura(Ventana &ventana, CanalYoutube &canal, const QString &actual, QWidget *parent)
	: QWidget(parent), ventana_(ventana), canal_(canal), actual_(actual)
{
	setObjectName(u"selectorMiniatura"_s);
	setAcceptDrops(true);
	auto *en = new QVBoxLayout(this);
	en->setContentsMargins(0, 0, 0, 0);
	imagen_ = new QLabel;
	imagen_->setObjectName(u"vistaMiniatura"_s);
	imagen_->setFixedSize(anchoVista, altoVista);
	imagen_->setAlignment(Qt::AlignCenter);
	imagen_->setStyleSheet(u"background: #101114; border-radius: 5px;"_s);
	imagen_->installEventFilter(this);
	en->addWidget(imagen_);

	forma_ = new QWidget;
	auto *formas = new QHBoxLayout(forma_);
	formas->setContentsMargins(0, 0, 0, 0);
	completa_ = new QRadioButton(u"Completa, con fondo desenfocado"_s);
	completa_->setObjectName(u"completa"_s);
	recortar_ = new QRadioButton(u"Recortar (arrástrala)"_s);
	recortar_->setObjectName(u"recortar"_s);
	completa_->setChecked(true);
	formas->addWidget(completa_);
	formas->addWidget(recortar_);
	formas->addStretch();
	forma_->hide();
	en->addWidget(forma_);
	connect(recortar_, &QRadioButton::toggled, this, [this](bool si) {
		encuadre_.recortar = si;
		rehacer();
	});

	nota_ = new QLabel;
	nota_->setObjectName(u"notaMiniatura"_s);
	nota_->setWordWrap(true);
	nota_->setProperty("tenue", true);
	en->addWidget(nota_);

	auto *botones = new QHBoxLayout;
	auto *elegir = Estilo::boton(u"Elegir imagen…"_s);
	elegir->setObjectName(u"elegirImagen"_s);
	auto *mias = Estilo::boton(u"Del programa ▾"_s, "", u"Las imágenes de la bóveda y lo recibido de los teléfonos"_s);
	mias->setObjectName(u"imagenDelPrograma"_s);
	botones->addWidget(elegir);
	botones->addWidget(mias);
	botones->addStretch();
	en->addLayout(botones);
	connect(elegir, &QPushButton::clicked, this, [this] {
		const QString ruta = ventana_.dialogos.abrirArchivo(this, u"Elegir la miniatura"_s, filtroImagenes);
		if (!ruta.isEmpty())
			cargar(ruta);
	});
	connect(mias, &QPushButton::clicked, this, [this, mias] { delPrograma(mias); });
	if (!actual_.isEmpty())
		vista_ = QImage(canal_.rutaMiniatura(actual_));
	nota_->setText(u"Arrastra aquí una imagen o elígela."_s);
	pintar();
}

void SelectorMiniatura::delPrograma(QPushButton *boton)
{
	auto *menu = new QMenu(this);
	menu->setAttribute(Qt::WA_DeleteOnClose);
	for (const Entrada &e : ventana_.proyecto().entradas())
		if (e.contenido.tipo == TipoContenido::Imagen)
			menu->addAction(e.nombre, this, [this, ruta = e.contenido.dato] { cargar(ruta); });
	const QDir recibidos(canal_.entorno().carpeta + u"/recibidos"_s);
	for (const QFileInfo &f : recibidos.entryInfoList({u"*.jpg"_s, u"*.jpeg"_s, u"*.png"_s, u"*.webp"_s, u"*.heic"_s},
													  QDir::Files, QDir::Time)) {
		menu->addAction(u"Recibido: "_s + f.fileName(), this, [this, ruta = f.filePath()] { cargar(ruta); });
		if (menu->actions().size() >= 30)
			break;
	}
	if (menu->isEmpty())
		menu->addAction(u"No hay imágenes en el programa"_s)->setEnabled(false);
	menu->popup(boton->mapToGlobal(QPoint(0, boton->height())));
}

void SelectorMiniatura::cargar(const QString &ruta)
{
	const int esta = ++vuelta_;
	ocupado_ = true;
	nota_->setText(u"Preparando la imagen…"_s);
	if (alCambiar)
		alCambiar();
	auto resultado = std::make_shared<std::pair<MiniaturaLeida, MiniaturaHecha>>();
	QThread *hilo = QThread::create([ruta, resultado] {
		resultado->first = leerMiniatura(ruta);
		if (resultado->first.motivo.isEmpty())
			resultado->second = hacerMiniatura(resultado->first, {});
	});
	connect(hilo, &QThread::finished, this, [this, esta, resultado] {
		if (esta != vuelta_)
			return;
		ocupado_ = false;
		auto &[leida, hecha] = *resultado;
		if (!leida.motivo.isEmpty() || hecha.datos.isEmpty()) {
			// La que había se queda.
			nota_->setText(leida.motivo.isEmpty() ? u"No se pudo ajustar esa imagen."_s : leida.motivo);
		} else {
			leida_ = std::move(leida);
			hecha_ = std::move(hecha);
			encuadre_ = {};
			const QSignalBlocker bloqueo(recortar_);
			completa_->setChecked(true);
			forma_->setVisible(!leida_.apaisada);
			vista_ = componerMiniatura(leida_.imagen, encuadre_, anchoVista * 2);
			nota_->setText(hecha_.aviso.isEmpty() ? hecha_.nota : hecha_.nota + u". "_s + hecha_.aviso);
		}
		pintar();
		if (alCambiar)
			alCambiar();
	});
	connect(hilo, &QThread::finished, hilo, &QObject::deleteLater);
	hilo->start();
}

// Cambió el encuadre: la vista, ya; el archivo, en otro hilo.
void SelectorMiniatura::rehacer()
{
	if (leida_.imagen.isNull())
		return;
	vista_ = componerMiniatura(leida_.imagen, encuadre_, anchoVista * 2);
	pintar();
	if (arrastrando_)
		return;
	const int esta = ++vuelta_;
	ocupado_ = true;
	if (alCambiar)
		alCambiar();
	auto resultado = std::make_shared<MiniaturaHecha>();
	QThread *hilo = QThread::create([leida = leida_, encuadre = encuadre_, resultado] {
		*resultado = hacerMiniatura(leida, encuadre);
	});
	connect(hilo, &QThread::finished, this, [this, esta, resultado] {
		if (esta != vuelta_)
			return;
		ocupado_ = false;
		hecha_ = *resultado;
		nota_->setText(hecha_.aviso.isEmpty() ? hecha_.nota : hecha_.nota + u". "_s + hecha_.aviso);
		if (alCambiar)
			alCambiar();
	});
	connect(hilo, &QThread::finished, hilo, &QObject::deleteLater);
	hilo->start();
}

void SelectorMiniatura::pintar()
{
	if (vista_.isNull()) {
		imagen_->setText(u"Sin miniatura"_s);
		return;
	}
	imagen_->setPixmap(
		QPixmap::fromImage(vista_.scaled(anchoVista, altoVista, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
}

QString SelectorMiniatura::archivo()
{
	if (!hecha_.datos.isEmpty())
		if (const QString nombre = canal_.guardarMiniatura(hecha_); !nombre.isEmpty())
			actual_ = nombre;
	return actual_;
}

void SelectorMiniatura::dragEnterEvent(QDragEnterEvent *e)
{
	if (e->mimeData()->hasUrls() && !e->mimeData()->urls().first().toLocalFile().isEmpty())
		e->acceptProposedAction();
}

void SelectorMiniatura::dropEvent(QDropEvent *e)
{
	e->acceptProposedAction();
	cargar(e->mimeData()->urls().first().toLocalFile());
}

bool SelectorMiniatura::eventFilter(QObject *objeto, QEvent *evento)
{
	if (objeto != imagen_ || !encuadre_.recortar || leida_.imagen.isNull())
		return false;
	if (evento->type() == QEvent::MouseButtonPress) {
		agarre_ = static_cast<QMouseEvent *>(evento)->position();
		arrastrando_ = true;
		return true;
	}
	if (evento->type() == QEvent::MouseMove && arrastrando_) {
		const QPointF ahora = static_cast<QMouseEvent *>(evento)->position();
		// Arrastrar la imagen mueve el encuadre al revés.
		encuadre_.x = std::clamp(encuadre_.x - (ahora.x() - agarre_.x()) / anchoVista, 0.0, 1.0);
		encuadre_.y = std::clamp(encuadre_.y - (ahora.y() - agarre_.y()) / altoVista, 0.0, 1.0);
		agarre_ = ahora;
		rehacer();
		return true;
	}
	if (evento->type() == QEvent::MouseButtonRelease && arrastrando_) {
		arrastrando_ = false;
		rehacer();
		return true;
	}
	return false;
}

// ---- Los diálogos --------------------------------------------------------------

AlEditar editarPrograma(QWidget *parent, Ventana &ventana, CanalYoutube &canal, const Canal::Ajustes &ajustes,
						Canal::Programa &programa, bool nuevo)
{
	Marco m(parent, u"editarPrograma"_s, nuevo ? u"Agregar programa"_s : u"Editar programa"_s, u"Aceptar"_s);
	auto *f = new QFormLayout;
	m.en->addLayout(f);
	auto *nombre = new QLineEdit(programa.nombre);
	nombre->setObjectName(u"nombrePrograma"_s);
	nombre->setPlaceholderText(u"El que va en el título"_s);
	f->addRow(u"Nombre"_s, nombre);
	auto *vista = new QLabel;
	vista->setObjectName(u"vistaTitulo"_s);
	vista->setWordWrap(true);
	vista->setProperty("tenue", true);
	f->addRow(u"Título"_s, vista);
	auto *dia = new QComboBox;
	dia->setObjectName(u"dia"_s);
	for (int i = 1; i <= 7; ++i)
		dia->addItem(Canal::nombreDelDia(i), i);
	dia->setCurrentIndex(programa.dia - 1);
	f->addRow(u"Día"_s, dia);
	auto *hora = new QTimeEdit(programa.hora);
	hora->setObjectName(u"hora"_s);
	hora->setDisplayFormat(u"HH:mm"_s);
	f->addRow(u"Hora"_s, hora);
	const auto horas = [&](const char *nombreDe, int minutos) {
		auto *s = new QDoubleSpinBox;
		s->setObjectName(QString::fromLatin1(nombreDe));
		s->setRange(0, 12);
		s->setSingleStep(0.5);
		s->setDecimals(1);
		s->setSuffix(u" horas"_s);
		s->setValue(minutos / 60.0);
		return s;
	};
	auto *antes = horas("antes", programa.antesMin);
	auto *despues = horas("despues", programa.despuesMin);
	f->addRow(u"Se prepara desde"_s, antes);
	f->addRow(u"Hasta después de la hora"_s, despues);
	auto *privacidad = new QComboBox;
	privacidad->setObjectName(u"privacidad"_s);
	llenarPrivacidad(privacidad, programa.privacidad);
	f->addRow(u"Privacidad si se crea"_s, privacidad);
	auto *descripcion = new QPlainTextEdit(programa.descripcion);
	descripcion->setObjectName(u"descripcion"_s);
	descripcion->setFixedHeight(64);
	descripcion->setPlaceholderText(u"Opcional. Vacía: no se cambia la que tenga."_s);
	f->addRow(u"Descripción"_s, descripcion);
	auto *selector = new SelectorMiniatura(ventana, canal, programa.miniatura);
	f->addRow(u"Miniatura"_s, selector);
	selector->alCambiar = [&] { m.aceptar->setEnabled(!selector->ocupado()); };

	const auto ver = [&] {
		const QDate hoy = canal.entorno().ahora().date();
		const QDate cuando = hoy.addDays((dia->currentData().toInt() - hoy.dayOfWeek() + 7) % 7);
		const QString titulo = Canal::titulo(ajustes.formato, nombre->text().simplified(), cuando, ajustes.fecha);
		const QString motivo = Canal::revisarTitulo(titulo);
		vista->setText(motivo.isEmpty() ? titulo : titulo + u"\n"_s + motivo);
	};
	QObject::connect(nombre, &QLineEdit::textChanged, &m.dialogo, ver);
	QObject::connect(dia, &QComboBox::currentIndexChanged, &m.dialogo, ver);
	ver();

	AlEditar que = AlEditar::Cancelar;
	if (!nuevo) {
		auto *duplicar = Estilo::boton(u"Duplicar"_s);
		duplicar->setObjectName(u"duplicar"_s);
		auto *quitar = Estilo::boton(u"Quitar"_s);
		quitar->setObjectName(u"quitar"_s);
		m.abajo->insertWidget(0, duplicar);
		m.abajo->insertWidget(1, quitar);
		QObject::connect(duplicar, &QPushButton::clicked, &m.dialogo, [&] {
			que = AlEditar::Duplicar;
			m.dialogo.accept();
		});
		QObject::connect(quitar, &QPushButton::clicked, &m.dialogo, [&] {
			if (ventana.dialogos.confirmar(&m.dialogo, u"Quitar programa"_s, u"¿Quitar este programa?"_s, u"Quitar"_s)) {
				que = AlEditar::Quitar;
				m.dialogo.accept();
			}
		});
	}
	QObject::connect(m.aceptar, &QPushButton::clicked, &m.dialogo, [&] {
		que = AlEditar::Guardar;
		m.dialogo.accept();
	});
	if (m.dialogo.exec() != QDialog::Accepted)
		return AlEditar::Cancelar;
	if (que == AlEditar::Guardar || que == AlEditar::Duplicar) {
		programa.nombre = nombre->text().simplified();
		programa.dia = dia->currentData().toInt();
		programa.hora = hora->time();
		programa.antesMin = qRound(antes->value() * 60);
		programa.despuesMin = qRound(despues->value() * 60);
		programa.privacidad = privacidad->currentData().toString();
		programa.descripcion = descripcion->toPlainText().trimmed();
		programa.miniatura = selector->archivo();
	}
	return que;
}

bool editarEspecial(QWidget *parent, Ventana &ventana, CanalYoutube &canal, Canal::Programa &p)
{
	Marco m(parent, u"editarEspecial"_s, u"Programa especial"_s, u"Poner"_s);
	const Canal::Ajustes &ajustes = canal.ajustes();
	auto *explicacion = new QLabel(u"Vale solo para una transmisión: después vuelve la elección automática."_s);
	explicacion->setProperty("tenue", true);
	explicacion->setWordWrap(true);
	m.en->addWidget(explicacion);
	auto *f = new QFormLayout;
	m.en->addLayout(f);
	auto *nombre = new QLineEdit(p.nombre);
	nombre->setObjectName(u"nombrePrograma"_s);
	f->addRow(u"Nombre"_s, nombre);
	auto *entero = new QLineEdit(p.tituloEntero);
	entero->setObjectName(u"tituloEntero"_s);
	entero->setPlaceholderText(u"Vacío: se arma con el nombre y la fecha"_s);
	f->addRow(u"Título a mano"_s, entero);
	auto *vista = new QLabel;
	vista->setObjectName(u"vistaTitulo"_s);
	vista->setWordWrap(true);
	f->addRow(u"Quedará"_s, vista);
	auto *selector = new SelectorMiniatura(ventana, canal, p.miniatura);
	f->addRow(u"Miniatura"_s, selector);

	const QDateTime ahora = canal.entorno().ahora();
	auto *conFecha = new QCheckBox(u"Dejarlo preparado para otro día"_s);
	conFecha->setObjectName(u"conFecha"_s);
	auto *fecha = new QDateEdit(p.fecha.isValid() && p.fecha >= ahora.date() ? p.fecha : ahora.date());
	fecha->setObjectName(u"fechaEspecial"_s);
	fecha->setDisplayFormat(u"dd-MM-yyyy"_s);
	fecha->setCalendarPopup(true);
	fecha->setMinimumDate(ahora.date());
	auto *conHora = new QCheckBox(u"A las"_s);
	conHora->setObjectName(u"conHora"_s);
	auto *hora = new QTimeEdit(p.hora);
	hora->setObjectName(u"hora"_s);
	hora->setDisplayFormat(u"HH:mm"_s);
	auto *cuando = new QHBoxLayout;
	cuando->addWidget(fecha);
	cuando->addWidget(conHora);
	cuando->addWidget(hora);
	cuando->addStretch();
	f->addRow(conFecha);
	f->addRow(cuando);
	auto *gana = new QLabel(u"Ese día gana al programa regular."_s);
	gana->setProperty("tenue", true);
	f->addRow(gana);
	auto *privacidad = new QComboBox;
	privacidad->setObjectName(u"privacidad"_s);
	llenarPrivacidad(privacidad, p.privacidad);
	f->addRow(u"Privacidad si se crea"_s, privacidad);
	auto *descripcion = new QPlainTextEdit(p.descripcion);
	descripcion->setObjectName(u"descripcion"_s);
	descripcion->setFixedHeight(56);
	descripcion->setPlaceholderText(u"Opcional"_s);
	f->addRow(u"Descripción"_s, descripcion);

	const auto ver = [&] {
		const bool otro = conFecha->isChecked();
		fecha->setEnabled(otro);
		conHora->setEnabled(otro);
		hora->setEnabled(otro && conHora->isChecked());
		Canal::Programa x = p;
		x.especial = true;
		x.nombre = nombre->text().simplified();
		x.tituloEntero = entero->text();
		const QString titulo = Canal::tituloDe(ajustes, x, otro ? fecha->date() : ahora.date());
		const bool falta = x.nombre.isEmpty() && x.tituloEntero.trimmed().isEmpty();
		const QString motivo = falta ? u"Escribe un nombre o un título."_s : Canal::revisarTitulo(titulo);
		vista->setText(falta ? motivo : motivo.isEmpty() ? titulo : titulo + u"\n"_s + motivo);
		m.aceptar->setEnabled(motivo.isEmpty() && selector->tiene() && !selector->ocupado());
		m.aceptar->setText(otro ? u"Dejar preparado"_s : u"Poner"_s);
	};
	selector->alCambiar = ver;
	QObject::connect(nombre, &QLineEdit::textChanged, &m.dialogo, ver);
	QObject::connect(entero, &QLineEdit::textChanged, &m.dialogo, ver);
	QObject::connect(conFecha, &QCheckBox::toggled, &m.dialogo, ver);
	QObject::connect(conHora, &QCheckBox::toggled, &m.dialogo, ver);
	QObject::connect(fecha, &QDateEdit::dateChanged, &m.dialogo, ver);
	QObject::connect(m.aceptar, &QPushButton::clicked, &m.dialogo, &QDialog::accept);
	ver();
	if (m.dialogo.exec() != QDialog::Accepted)
		return false;
	p.especial = true;
	p.nombre = nombre->text().simplified();
	p.tituloEntero = entero->text().simplified();
	p.miniatura = selector->archivo();
	p.fecha = conFecha->isChecked() ? fecha->date() : QDate();
	p.conHora = conFecha->isChecked() && conHora->isChecked();
	if (p.conHora)
		p.hora = hora->time();
	p.privacidad = privacidad->currentData().toString();
	p.descripcion = descripcion->toPlainText().trimmed();
	return true;
}

QString pedirMiniatura(QWidget *parent, Ventana &ventana, CanalYoutube &canal, const QString &ruta)
{
	Marco m(parent, u"otraMiniatura"_s, u"Otra miniatura"_s, u"Usar esta"_s);
	auto *explicacion = new QLabel(u"Solo para esta transmisión."_s);
	explicacion->setProperty("tenue", true);
	m.en->addWidget(explicacion);
	auto *selector = new SelectorMiniatura(ventana, canal, {});
	m.en->addWidget(selector);
	m.en->addStretch();
	m.aceptar->setEnabled(false);
	selector->alCambiar = [&] { m.aceptar->setEnabled(selector->tiene() && !selector->ocupado()); };
	QObject::connect(m.aceptar, &QPushButton::clicked, &m.dialogo, &QDialog::accept);
	m.dialogo.resize(460, 440);
	if (!ruta.isEmpty())
		selector->cargar(ruta);
	return m.dialogo.exec() == QDialog::Accepted ? selector->archivo() : QString();
}

static void cargarGuia()
{
	Q_INIT_RESOURCE(canal_guia);
}

void mostrarGuiaCanal(QWidget *parent)
{
	cargarGuia();
	QDialog d(parent);
	d.setObjectName(u"guiaCanal"_s);
	d.setWindowTitle(u"Cómo conectar el canal de YouTube"_s);
	d.resize(720, 640);
	auto *en = new QVBoxLayout(&d);
	auto *texto = new QTextBrowser;
	texto->setOpenExternalLinks(true);
	QFile guia(u":/canal/guia.md"_s);
	if (guia.open(QIODevice::ReadOnly))
		texto->setMarkdown(QString::fromUtf8(guia.readAll()));
	en->addWidget(texto);
	auto *cerrar = Estilo::boton(u"Cerrar"_s);
	QObject::connect(cerrar, &QPushButton::clicked, &d, &QDialog::accept);
	en->addWidget(cerrar, 0, Qt::AlignRight);
	d.exec();
}
