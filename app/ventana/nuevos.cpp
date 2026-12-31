#include "nuevos.h"

#include "clave.h"
#include "tipos.h"
#include "web.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTime>
#include <QUrl>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace {

void botonesDeAceptar(QDialog &d, QVBoxLayout *todo)
{
	auto *botones = new QDialogButtonBox;
	botones->addButton(u"Aceptar"_s, QDialogButtonBox::AcceptRole);
	botones->addButton(u"Cancelar"_s, QDialogButtonBox::RejectRole);
	QObject::connect(botones, &QDialogButtonBox::accepted, &d, &QDialog::accept);
	QObject::connect(botones, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	todo->addWidget(botones);
}

QPushButton *botonEn(QHBoxLayout *fila, const QString &texto, const QString &nombre)
{
	auto *b = new QPushButton(texto);
	b->setObjectName(nombre);
	b->setAutoDefault(false);
	fila->addWidget(b);
	return b;
}

// Fotos o videos y audios: agregar, quitar, ordenar y activar.
bool editarElementos(QWidget *parent, const Dialogos &dialogos, Contenido &c)
{
	const bool fotos = c.tipo == TipoContenido::Fotos;
	QDialog d(parent);
	d.setObjectName(u"elementos"_s);
	d.setWindowTitle(fotos ? u"Fotos en secuencia"_s : u"Lista de videos o audios"_s);
	d.setMinimumSize(460, 420);
	auto *todo = new QVBoxLayout(&d);
	auto *lista = new QListWidget;
	lista->setObjectName(u"lista"_s);
	lista->setDragDropMode(QAbstractItemView::InternalMove);
	todo->addWidget(lista);

	const auto agregar = [lista](const Elemento &e) {
		auto *item = new QListWidgetItem(QFileInfo(e.ruta).fileName(), lista);
		item->setToolTip(e.ruta);
		item->setData(Qt::UserRole, e.ruta);
		item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
		item->setCheckState(e.activo ? Qt::Checked : Qt::Unchecked);
	};
	for (const Elemento &e : c.elementos)
		agregar(e);

	auto *fila = new QHBoxLayout;
	todo->addLayout(fila);
	QObject::connect(botonEn(fila, u"Agregar…"_s, u"agregarElementos"_s), &QPushButton::clicked, &d, [&] {
		const QString filtro = fotos ? filtroDeArchivos(TipoContenido::Imagen)
									 : filtroDeArchivos(TipoContenido::Video) + u";;"_s +
										   filtroDeArchivos(TipoContenido::Audio);
		for (const QString &ruta : dialogos.abrirArchivos(&d, u"Agregar"_s, filtro))
			agregar({QFileInfo(ruta).absoluteFilePath(), true});
	});
	QObject::connect(botonEn(fila, u"Quitar"_s, u"quitarElemento"_s), &QPushButton::clicked, &d,
					 [lista] { delete lista->takeItem(lista->currentRow()); });
	const auto mover = [lista](int paso) {
		const int i = lista->currentRow();
		if (i < 0 || i + paso < 0 || i + paso >= lista->count())
			return;
		QListWidgetItem *item = lista->takeItem(i);
		lista->insertItem(i + paso, item);
		lista->setCurrentRow(i + paso);
	};
	QObject::connect(botonEn(fila, u"Subir"_s, u"subir"_s), &QPushButton::clicked, &d, [mover] { mover(-1); });
	QObject::connect(botonEn(fila, u"Bajar"_s, u"bajar"_s), &QPushButton::clicked, &d, [mover] { mover(1); });
	fila->addStretch();

	QSpinBox *segundos = nullptr;
	QSpinBox *fundido = nullptr;
	if (fotos) {
		auto *forma = new QFormLayout;
		todo->addLayout(forma);
		segundos = new QSpinBox;
		segundos->setObjectName(u"segundos"_s);
		segundos->setRange(0, 3600);
		segundos->setSuffix(u" s"_s);
		segundos->setSpecialValueText(u"A mano"_s);
		segundos->setValue(c.ajustes[u"segundos"_s].toInt());
		forma->addRow(u"Cambiar cada"_s, segundos);
		fundido = new QSpinBox;
		fundido->setObjectName(u"fundido"_s);
		fundido->setRange(0, 5000);
		fundido->setSingleStep(100);
		fundido->setSuffix(u" ms"_s);
		fundido->setSpecialValueText(u"Sin fundido"_s);
		fundido->setValue(c.ajustes[u"fundidoMs"_s].toInt(500));
		forma->addRow(u"Fundido entre fotos"_s, fundido);
	}
	botonesDeAceptar(d, todo);
	if (d.exec() != QDialog::Accepted || !lista->count())
		return false;
	c.elementos.clear();
	for (int i = 0; i < lista->count(); ++i)
		c.elementos.append({lista->item(i)->data(Qt::UserRole).toString(),
							lista->item(i)->checkState() == Qt::Checked});
	if (fotos) {
		c.ajustes[u"segundos"_s] = segundos->value();
		c.ajustes[u"fundidoMs"_s] = fundido->value();
	}
	return true;
}

bool editarCuenta(QWidget *parent, Contenido &c)
{
	QDialog d(parent);
	d.setObjectName(u"cuenta"_s);
	d.setWindowTitle(u"Cuenta regresiva"_s);
	d.setMinimumWidth(380);
	auto *todo = new QVBoxLayout(&d);
	auto *forma = new QFormLayout;
	todo->addLayout(forma);
	auto *modo = new QComboBox;
	modo->setObjectName(u"modo"_s);
	modo->addItem(u"Durante un tiempo"_s, u"duracion"_s);
	modo->addItem(u"Hasta una hora"_s, u"hora"_s);
	modo->setCurrentIndex(std::max(0, modo->findData(c.ajustes[u"modo"_s].toString())));
	forma->addRow(u"Cuenta"_s, modo);
	const int total = int(duracionDeCuenta(c.ajustes) / 1000);
	auto *minutos = new QSpinBox;
	minutos->setObjectName(u"minutos"_s);
	minutos->setRange(0, 1440);
	minutos->setValue(total / 60);
	forma->addRow(u"Minutos"_s, minutos);
	auto *segundos = new QSpinBox;
	segundos->setObjectName(u"segundos"_s);
	segundos->setRange(0, 59);
	segundos->setValue(total % 60);
	forma->addRow(u"Segundos"_s, segundos);
	auto *hora = new QLineEdit(c.ajustes[u"hora"_s].toString(u"11:00"_s));
	hora->setObjectName(u"hora"_s);
	forma->addRow(u"Hora (24 h)"_s, hora);
	auto *final = new QLineEdit(c.ajustes[u"textoFinal"_s].toString());
	final->setObjectName(u"textoFinal"_s);
	final->setPlaceholderText(u"Se queda en 0:00"_s);
	forma->addRow(u"Al llegar a cero dice"_s, final);
	const auto activar = [=] {
		const bool aHora = modo->currentData().toString() == u"hora"_s;
		minutos->setEnabled(!aHora);
		segundos->setEnabled(!aHora);
		hora->setEnabled(aHora);
	};
	QObject::connect(modo, &QComboBox::currentIndexChanged, &d, activar);
	activar();
	botonesDeAceptar(d, todo);
	while (true) {
		if (d.exec() != QDialog::Accepted)
			return false;
		if (modo->currentData().toString() != u"hora"_s ||
			horaDe(hora->text()).isValid())
			break;
		hora->setText(u"11:00"_s);
		hora->selectAll();
		hora->setFocus();
	}
	c.ajustes[u"modo"_s] = modo->currentData().toString();
	c.ajustes[u"segundos"_s] = std::max(1, minutos->value() * 60 + segundos->value());
	c.ajustes[u"hora"_s] = hora->text().trimmed();
	c.ajustes[u"textoFinal"_s] = final->text();
	return true;
}

bool editarReloj(QWidget *parent, Contenido &c)
{
	QDialog d(parent);
	d.setObjectName(u"reloj"_s);
	d.setWindowTitle(u"Reloj"_s);
	auto *todo = new QVBoxLayout(&d);
	auto *segundos = new QCheckBox(u"Mostrar los segundos"_s);
	segundos->setObjectName(u"conSegundos"_s);
	segundos->setChecked(c.ajustes[u"conSegundos"_s].toBool());
	todo->addWidget(segundos);
	botonesDeAceptar(d, todo);
	if (d.exec() != QDialog::Accepted)
		return false;
	c.ajustes[u"conSegundos"_s] = segundos->isChecked();
	return true;
}

bool editarTitulo(QWidget *parent, const Dialogos &dialogos, Contenido &c)
{
	QDialog d(parent);
	d.setObjectName(u"titulo"_s);
	d.setWindowTitle(u"Título"_s);
	d.setMinimumWidth(440);
	auto *todo = new QVBoxLayout(&d);
	auto *forma = new QFormLayout;
	todo->addLayout(forma);
	auto *plantilla = new QComboBox;
	plantilla->setObjectName(u"plantilla"_s);
	plantilla->addItem(u"Franja abajo"_s, u"franja"_s);
	plantilla->addItem(u"Centrado"_s, u"centrado"_s);
	plantilla->addItem(u"Franja al costado"_s, u"lateral"_s);
	plantilla->setCurrentIndex(std::max(0, plantilla->findData(c.ajustes[u"plantilla"_s].toString())));
	forma->addRow(u"Diseño"_s, plantilla);
	QString color = c.ajustes[u"color"_s].toString(u"#1f3a5f"_s);
	auto *elegir = new QPushButton(color);
	elegir->setObjectName(u"color"_s);
	elegir->setAutoDefault(false);
	QObject::connect(elegir, &QPushButton::clicked, &d, [&, elegir] {
		const QColor nuevo = dialogos.color(&d, u"Color de la franja"_s, QColor(color));
		if (nuevo.isValid()) {
			color = nuevo.name();
			elegir->setText(color);
		}
	});
	forma->addRow(u"Color"_s, elegir);

	todo->addWidget(new QLabel(u"Personas guardadas. La elegida es la que se ve."_s));
	auto *lista = new QListWidget;
	lista->setObjectName(u"personas"_s);
	todo->addWidget(lista);
	auto *datos = new QFormLayout;
	todo->addLayout(datos);
	auto *nombre = new QLineEdit;
	nombre->setObjectName(u"nombrePersona"_s);
	datos->addRow(u"Nombre"_s, nombre);
	auto *cargo = new QLineEdit;
	cargo->setObjectName(u"cargo"_s);
	datos->addRow(u"Cargo"_s, cargo);
	auto *fila = new QHBoxLayout;
	todo->addLayout(fila);
	QPushButton *nueva = botonEn(fila, u"Otra persona"_s, u"agregarPersona"_s);
	QPushButton *quitar = botonEn(fila, u"Quitar"_s, u"quitarPersona"_s);
	fila->addStretch();

	const auto rotulo = [](const Persona &p) {
		return p.cargo.isEmpty() ? p.nombre : u"%1 · %2"_s.arg(p.nombre, p.cargo);
	};
	QList<Persona> gente = personas(c.ajustes);
	if (gente.isEmpty())
		gente.append(Persona());
	for (const Persona &p : gente)
		lista->addItem(rotulo(p));
	bool cargando = false;
	const auto mostrar = [&](int i) {
		if (i < 0 || i >= gente.size())
			return;
		cargando = true;
		nombre->setText(gente.at(i).nombre);
		cargo->setText(gente.at(i).cargo);
		cargando = false;
	};
	const auto escrito = [&] {
		const int i = lista->currentRow();
		if (cargando || i < 0)
			return;
		gente[i] = {nombre->text(), cargo->text()};
		lista->item(i)->setText(rotulo(gente.at(i)));
	};
	QObject::connect(lista, &QListWidget::currentRowChanged, &d, mostrar);
	QObject::connect(nombre, &QLineEdit::textChanged, &d, escrito);
	QObject::connect(cargo, &QLineEdit::textChanged, &d, escrito);
	QObject::connect(nueva, &QPushButton::clicked, &d, [&] {
		gente.append(Persona());
		lista->addItem(QString());
		lista->setCurrentRow(lista->count() - 1);
		nombre->setFocus();
	});
	QObject::connect(quitar, &QPushButton::clicked, &d, [&] {
		const int i = lista->currentRow();
		if (i < 0 || gente.size() < 2)
			return;
		gente.removeAt(i);
		delete lista->takeItem(i);
		mostrar(lista->currentRow());
	});
	lista->setCurrentRow(std::max(0, personaActual(c.ajustes)));
	botonesDeAceptar(d, todo);
	if (d.exec() != QDialog::Accepted)
		return false;
	c.ajustes[u"plantilla"_s] = plantilla->currentData().toString();
	c.ajustes[u"color"_s] = color;
	c.ajustes = conPersonas(c.ajustes, gente, lista->currentRow());
	return true;
}

// Elegir una pantalla, una ventana o una entrada de audio.
bool editarDispositivo(QWidget *parent, Contenido &c, const QList<Motor::Camara> &hay)
{
	const bool audio = c.tipo == TipoContenido::EntradaAudio;
	QDialog d(parent);
	d.setObjectName(u"dispositivo"_s);
	d.setWindowTitle(nombreDeTipoNuevo(c.tipo));
	d.setMinimumWidth(420);
	auto *todo = new QVBoxLayout(&d);
	auto *lista = new QComboBox;
	lista->setObjectName(u"cual"_s);
	for (const Motor::Camara &uno : hay)
		lista->addItem(uno.nombre, uno.id);
	if (!c.dato.isEmpty() && lista->findData(c.dato) < 0)
		lista->addItem(u"La actual (no está ahora)"_s, c.dato);
	lista->setCurrentIndex(std::max(0, lista->findData(c.dato)));
	todo->addWidget(lista);
	QCheckBox *cursor = nullptr;
	QCheckBox *compatible = nullptr;
	if (!audio) {
		cursor = new QCheckBox(u"Mostrar el puntero del ratón"_s);
		cursor->setObjectName(u"cursor"_s);
		cursor->setChecked(c.ajustes[u"cursor"_s].toBool(true));
		todo->addWidget(cursor);
	}
	if (c.tipo == TipoContenido::Ventana) {
		compatible = new QCheckBox(u"Modo compatible (si se ve negra)"_s);
		compatible->setObjectName(u"compatible"_s);
		compatible->setChecked(c.ajustes[u"compatible"_s].toBool());
		todo->addWidget(compatible);
	}
	if (!lista->count())
		todo->addWidget(new QLabel(u"No se encontró ninguno."_s));
	botonesDeAceptar(d, todo);
	if (d.exec() != QDialog::Accepted || !lista->count())
		return false;
	c.dato = lista->currentData().toString();
	if (cursor)
		c.ajustes[u"cursor"_s] = cursor->isChecked();
	if (compatible)
		c.ajustes[u"compatible"_s] = compatible->isChecked();
	return true;
}

bool editarCamaraRed(QWidget *parent, Contenido &c)
{
	QDialog d(parent);
	d.setObjectName(u"camaraRed"_s);
	d.setWindowTitle(u"Cámara por red"_s);
	d.setMinimumWidth(480);
	auto *todo = new QVBoxLayout(&d);
	auto *forma = new QFormLayout;
	todo->addLayout(forma);
	auto *direccion = new QLineEdit(c.dato);
	direccion->setObjectName(u"direccion"_s);
	direccion->setPlaceholderText(u"rtsp://192.168.1.20/stream1 o srt://…"_s);
	forma->addRow(u"Dirección"_s, direccion);
	auto *usuario = new QLineEdit(c.ajustes[u"usuario"_s].toString());
	usuario->setObjectName(u"usuario"_s);
	forma->addRow(u"Usuario"_s, usuario);
	auto *clave = new QLineEdit(descifrarTexto(c.ajustes[u"clave"_s].toString()));
	clave->setObjectName(u"claveRed"_s);
	clave->setEchoMode(QLineEdit::Password);
	forma->addRow(u"Clave"_s, clave);
	auto *nota = new QLabel(u"La clave y los parámetros secretos de la dirección (token, password…) se "
							u"guardan cifrados con tu cuenta de Windows y se ven como ***. En otro PC hay que "
							u"volver a escribirlos."_s);
	nota->setWordWrap(true);
	nota->setProperty("tenue", true);
	todo->addWidget(nota);
	botonesDeAceptar(d, todo);
	const auto anteriores = secretosDeTexto(descifrarTexto(c.ajustes[u"secretos"_s].toString()));
	Direccion partes;
	do {
		if (d.exec() != QDialog::Accepted)
			return false;
		partes = separarDireccion(direccion->text(), anteriores);
		direccion->setFocus();
	} while (!partes.limpia.contains(u"://"_s));
	// Si venían dentro de la dirección, pasan a sus campos.
	c.dato = partes.limpia;
	c.ajustes[u"usuario"_s] = partes.usuario.isEmpty() ? usuario->text() : partes.usuario;
	c.ajustes[u"clave"_s] = cifrarTexto(partes.clave.isEmpty() ? clave->text() : partes.clave);
	c.ajustes[u"secretos"_s] = cifrarTexto(textoDeSecretos(partes.secretos));
	c.audio = false;
	return true;
}

bool editarWeb(QWidget *parent, const Dialogos &dialogos, Contenido &c)
{
	QDialog d(parent);
	d.setObjectName(u"web"_s);
	d.setWindowTitle(u"Página web"_s);
	d.setMinimumWidth(520);
	auto *todo = new QVBoxLayout(&d);
	auto *forma = new QFormLayout;
	todo->addLayout(forma);
	auto *fila = new QHBoxLayout;
	auto *direccion = new QLineEdit(c.dato);
	direccion->setObjectName(u"direccion"_s);
	direccion->setPlaceholderText(u"https://… o un archivo de este PC"_s);
	fila->addWidget(direccion, 1);
	QObject::connect(botonEn(fila, u"Archivo…"_s, u"archivoWeb"_s), &QPushButton::clicked, &d, [&] {
		const QString ruta =
			dialogos.abrirArchivo(&d, u"Página web"_s, u"Páginas web (*.html *.htm *.svg);;Todos (*)"_s);
		if (!ruta.isEmpty())
			direccion->setText(ruta);
	});
	forma->addRow(u"Dirección"_s, fila);
	const auto lado = [&](const QString &nombre, const char *clave, int normal) {
		auto *n = new QSpinBox;
		n->setObjectName(QString::fromLatin1(clave));
		n->setRange(16, 4096);
		n->setSuffix(u" px"_s);
		n->setValue(c.ajustes[QLatin1StringView(clave)].toInt(normal));
		forma->addRow(nombre, n);
		return n;
	};
	auto *ancho = lado(u"Ancho"_s, "ancho", 1920);
	auto *alto = lado(u"Alto"_s, "alto", 1080);
	const auto casilla = [&](const QString &texto, const QString &nombre, bool puesta) {
		auto *b = new QCheckBox(texto);
		b->setObjectName(nombre);
		b->setChecked(puesta);
		forma->addRow(b);
		return b;
	};
	auto *transparente =
		casilla(u"Fondo transparente"_s, u"transparente"_s, c.ajustes[u"transparente"_s].toBool(true));
	auto *sonido = casilla(u"Usar su sonido (entra por el mezclador)"_s, u"sonidoWeb"_s, c.audio);
	auto *cerrar = casilla(u"Cerrarla cuando no se vea (ahorra memoria; vuelve a cargar)"_s, u"cerrarOculta"_s,
						   c.ajustes[u"cerrarOculta"_s].toBool());
	auto *recargar = casilla(u"Actualizarla cada vez que salga al aire"_s, u"recargarAlMostrar"_s,
							 c.ajustes[u"recargarAlMostrar"_s].toBool());
	auto *css = new QPlainTextEdit(c.ajustes[u"css"_s].toString());
	css->setObjectName(u"css"_s);
	css->setPlaceholderText(u"Estilo propio (CSS), si hace falta"_s);
	css->setFixedHeight(80);
	forma->addRow(u"Estilo (CSS)"_s, css);
	auto *nota = new QLabel(u"La página no puede usar la cámara ni el micrófono, ni controlar el programa. "
							"Pon solo páginas en las que confíes."_s);
	nota->setWordWrap(true);
	nota->setProperty("tenue", true);
	todo->addWidget(nota);
	auto *error = new QLabel;
	error->setObjectName(u"errorWeb"_s);
	error->setWordWrap(true);
	error->hide();
	todo->addWidget(error);
	botonesDeAceptar(d, todo);
	std::optional<DireccionWeb> a;
	do {
		if (d.exec() != QDialog::Accepted)
			return false;
		QString motivo;
		a = direccionWeb(direccion->text(), &motivo);
		error->setText(motivo);
		error->setVisible(!a);
		direccion->setFocus();
	} while (!a);
	c.dato = a->valor;
	c.audio = sonido->isChecked();
	c.ajustes[u"ancho"_s] = ancho->value();
	c.ajustes[u"alto"_s] = alto->value();
	c.ajustes[u"transparente"_s] = transparente->isChecked();
	c.ajustes[u"cerrarOculta"_s] = cerrar->isChecked();
	c.ajustes[u"recargarAlMostrar"_s] = recargar->isChecked();
	c.ajustes[u"css"_s] = css->toPlainText();
	return true;
}

bool esDispositivo(TipoContenido tipo)
{
	return tipo == TipoContenido::Pantalla || tipo == TipoContenido::Ventana || tipo == TipoContenido::EntradaAudio;
}

} // namespace

bool tieneVentanaPropia(TipoContenido tipo)
{
	return tieneElementos(tipo) || tipo == TipoContenido::CuentaRegresiva || tipo == TipoContenido::Reloj ||
		   tipo == TipoContenido::Titulo || tipo == TipoContenido::Presentacion || esDispositivo(tipo) ||
		   tipo == TipoContenido::CamaraRed || tipo == TipoContenido::Himnos || tipo == TipoContenido::Web;
}

QList<TipoContenido> tiposNuevos()
{
	return {TipoContenido::Fotos,  TipoContenido::Lista,  TipoContenido::Presentacion,
			TipoContenido::CuentaRegresiva, TipoContenido::Reloj, TipoContenido::Titulo,
			TipoContenido::Pantalla, TipoContenido::Ventana, TipoContenido::EntradaAudio,
			TipoContenido::CamaraRed, TipoContenido::Web,   TipoContenido::Himnos};
}

bool editarContenidoDeTipo(QWidget *parent, const Dialogos &dialogos, Contenido &contenido)
{
	if (tieneElementos(contenido.tipo))
		return editarElementos(parent, dialogos, contenido);
	if (contenido.tipo == TipoContenido::CuentaRegresiva)
		return editarCuenta(parent, contenido);
	if (contenido.tipo == TipoContenido::Reloj)
		return editarReloj(parent, contenido);
	if (contenido.tipo == TipoContenido::Pantalla)
		return editarDispositivo(parent, contenido, dialogos.pantallas());
	if (contenido.tipo == TipoContenido::Ventana)
		return editarDispositivo(parent, contenido, dialogos.ventanas());
	if (contenido.tipo == TipoContenido::EntradaAudio)
		return editarDispositivo(parent, contenido, dialogos.microfonos());
	if (contenido.tipo == TipoContenido::CamaraRed)
		return editarCamaraRed(parent, contenido);
	if (contenido.tipo == TipoContenido::Titulo)
		return editarTitulo(parent, dialogos, contenido);
	if (contenido.tipo == TipoContenido::Himnos) {
		const int cual = dialogos.elegir(parent, u"Letra de himnos y versículos"_s,
										 u"Enseña la parte que esté puesta. ¿Cómo se ve?"_s,
										 {u"Pantalla completa"_s, u"Franja inferior"_s, u"Cancelar"_s});
		if (cual != 0 && cual != 1)
			return false;
		contenido.ajustes[u"estilo"_s] = cual ? u"franja"_s : u"pantalla"_s;
		return true;
	}
	if (contenido.tipo == TipoContenido::Web)
		return editarWeb(parent, dialogos, contenido);
	if (contenido.tipo == TipoContenido::Presentacion) {
		const QString ruta = dialogos.abrirArchivo(parent, u"Presentación (PDF o PowerPoint)"_s,
												   u"Presentaciones (*.pdf *.pptx *.ppt)"_s);
		if (ruta.isEmpty())
			return false;
		contenido.dato = QFileInfo(ruta).absoluteFilePath();
		return true;
	}
	return false;
}

QString nombreDeTipoNuevo(TipoContenido tipo)
{
	switch (tipo) {
	case TipoContenido::Fotos:
		return u"Fotos en secuencia"_s;
	case TipoContenido::Lista:
		return u"Lista de videos o audios"_s;
	case TipoContenido::CuentaRegresiva:
		return u"Cuenta regresiva"_s;
	case TipoContenido::Reloj:
		return u"Reloj"_s;
	case TipoContenido::Titulo:
		return u"Título"_s;
	case TipoContenido::Presentacion:
		return u"Presentación"_s;
	case TipoContenido::Pantalla:
		return u"Pantalla"_s;
	case TipoContenido::Ventana:
		return u"Ventana"_s;
	case TipoContenido::EntradaAudio:
		return u"Entrada de audio"_s;
	case TipoContenido::CamaraRed:
		return u"Cámara por red"_s;
	case TipoContenido::Himnos:
		return u"Letra de himnos"_s;
	case TipoContenido::Web:
		return u"Página web"_s;
	default:
		return u"Entrada"_s;
	}
}

std::optional<Entrada> crearDeTipo(QWidget *parent, const Dialogos &dialogos, TipoContenido tipo)
{
	Entrada e = nuevaEntrada(tipo, nombreDeTipoNuevo(tipo));
	if (tieneElementos(tipo)) {
		const QString filtro = tipo == TipoContenido::Fotos
								   ? filtroDeArchivos(TipoContenido::Imagen)
								   : filtroDeArchivos(TipoContenido::Video) + u";;"_s +
										 filtroDeArchivos(TipoContenido::Audio);
		const QStringList rutas = dialogos.abrirArchivos(parent, e.nombre, filtro);
		if (rutas.isEmpty())
			return std::nullopt;
		for (const QString &ruta : rutas)
			e.contenido.elementos.append({QFileInfo(ruta).absoluteFilePath(), true});
	}
	if (!editarContenidoDeTipo(parent, dialogos, e.contenido))
		return std::nullopt;
	if (tipo == TipoContenido::Presentacion)
		e.nombre = QFileInfo(e.contenido.dato).completeBaseName();
	if (tipo == TipoContenido::Web) {
		const std::optional<DireccionWeb> a = direccionWeb(e.contenido.dato);
		if (a)
			e.nombre = a->local ? QFileInfo(a->valor).completeBaseName() : QUrl(a->valor).host();
	}
	if (tipo == TipoContenido::Titulo) {
		const QList<Persona> gente = personas(e.contenido.ajustes);
		if (const int i = personaActual(e.contenido.ajustes); i >= 0 && !gente.at(i).nombre.trimmed().isEmpty())
			e.nombre = gente.at(i).nombre.trimmed();
	}
	return e;
}
