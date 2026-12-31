#include "biblia_panel.h"

#include "dialogos.h"
#include "estilo.h"

#include <QJsonArray>
#include <QAction>
#include <QComboBox>
#include <QDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

QString corto(const QString &texto)
{
	return texto.size() > 70 ? texto.left(68) + u"…"_s : texto;
}

} // namespace

PanelBiblia::PanelBiblia(Motor &motor, const QString &carpeta, const Dialogos &dialogos, QSettings &ajustes)
	: PanelLetra(motor, u"biblia"_s), dialogos_(dialogos), ajustes_(ajustes), biblias_(carpeta)
{
	armar(u"Juan 3:16 o palabras"_s);

	version_ = new QComboBox;
	version_->setObjectName(u"versionBiblia"_s);
	version_->setFocusPolicy(Qt::NoFocus);
	version_->setMaximumWidth(130);
	// En la misma fila que el capítulo, para dejar alto a los versículos.
	auto *cabecera = new QHBoxLayout;
	const int sitio = filas_->indexOf(titulo_);
	filas_->removeWidget(titulo_);
	cabecera->addWidget(titulo_, 1);
	cabecera->addWidget(version_);
	filas_->insertLayout(sitio, cabecera);
	connect(version_, &QComboBox::currentTextChanged, this, [this](const QString &nombre) {
		if (nombre.isEmpty())
			return;
		ajustes_.setValue(u"biblia/version"_s, nombre);
		if (!cita_.libro)
			return;
		// La misma cita en la otra versión.
		const bool puesto = alAire();
		const Biblia *b = biblia();
		if (b && b->hay(cita_)) {
			cita_.versiculo = b->comienzo(cita_.libro, cita_.capitulo, cita_.versiculo);
			listarCapitulo();
			if (puesto)
				mostrar(cita_);
			actualizar();
		} else {
			if (puesto)
				motor_.quitarLetra();
			partes_->clear();
			titulo_->clear();
			avisar(u"Esa versión no tiene %1."_s.arg(nombreDeCita(cita_.libro, cita_.capitulo, cita_.versiculo)));
			actualizar();
		}
	});

	vacio_ = new QWidget;
	auto *en = new QVBoxLayout(vacio_);
	en->setContentsMargins(0, 0, 0, 0);
	auto *explicacion = new QLabel(u"Todavía no hay ninguna Biblia. Importa la tuya: Zefania, OpenSong, OSIS, USFM "
								   "o USX."_s);
	explicacion->setWordWrap(true);
	en->addWidget(explicacion);
	auto *elegirla = Estilo::boton(u"Importar Biblia…"_s, "claro");
	elegirla->setObjectName(u"elegirBiblia"_s);
	connect(elegirla, &QPushButton::clicked, this, [this] { importar(); });
	en->addWidget(elegirla);
	filas_->insertWidget(0, vacio_);

	verCapitulo_ = Estilo::boton(u"Ver capítulo"_s, "", u"Abre el resto del capítulo"_s);
	verCapitulo_->setObjectName(u"bibliaCapitulo"_s);
	verCapitulo_->setStyleSheet(u"padding: 3px 6px;"_s);
	verCapitulo_->hide();
	filas_->insertWidget(filas_->indexOf(partes_), verCapitulo_);
	connect(verCapitulo_, &QPushButton::clicked, this, [this] {
		hasta_ = desde_ = 0;
		listarCapitulo();
		actualizar();
	});

	conVersion_ = accion(u"Nombre de la versión en la referencia"_s, u"conVersion"_s);
	conVersion_->setCheckable(true);
	conVersion_->setChecked(ajustes_.value(u"biblia/conVersion"_s, false).toBool());
	connect(conVersion_, &QAction::toggled, this, [this](bool si) {
		ajustes_.setValue(u"biblia/conVersion"_s, si);
		if (alAire())
			mostrar(cita_, trozo_);
	});

	connect(accion(u"Importar Biblia…"_s, u"importarBiblia"_s), &QAction::triggered, this,
			[this] { importar(); });
	quitarVersion_ = accion(u"Borrar esta versión…"_s, u"quitarBiblia"_s);
	connect(quitarVersion_, &QAction::triggered, this, [this] {
		const QString nombre = version_->currentText();
		if (nombre.isEmpty() || !dialogos_.confirmar(this, u"Quitar versión"_s,
													 u"¿Quitar «%1» de este programa? Para usarla habrá que importarla."_s.arg(nombre),
													 u"Quitar"_s))
			return;
		if (alAire())
			motor_.quitarLetra();
		biblias_.quitar(nombre);
		cita_ = {};
		hasta_ = desde_ = 0;
		partes_->clear();
		titulo_->clear();
		listarVersiones();
	});
	listarVersiones();
}

bool PanelBiblia::conVersion() const
{
	return conVersion_->isChecked();
}

const Biblia *PanelBiblia::biblia()
{
	return biblias_.abrir(version_->currentText());
}

void PanelBiblia::listarVersiones()
{
	const QString elegida = ajustes_.value(u"biblia/version"_s).toString();
	const QSignalBlocker quieto(version_);
	version_->clear();
	version_->addItems(biblias_.nombres());
	version_->setCurrentIndex(std::max(0, version_->findText(elegida)));
	actualizar();
}

void PanelBiblia::actualizar()
{
	PanelLetra::actualizar();
	const bool hay = version_->count() > 0;
	version_->setVisible(hay);
	vacio_->setVisible(!hay);
	// Sin Biblia no hay nada que listar: ese sitio es para importarla.
	if (!hay) {
		resultados_->hide();
		partes_->hide();
		titulo_->hide();
	} else if (resultados_->isHidden()) {
		partes_->show();
		titulo_->show();
	}
	quitarVersion_->setEnabled(hay);
	verCapitulo_->setVisible(hasta_ && !titulo_->isHidden() && partes_->count() > 0);
	const Biblia *b = cita_.libro ? biblia() : nullptr;
	Cita antes = cita_, despues = cita_;
	anterior_->setEnabled(b && (trozo_ > 0 || otroVersiculo(*b, antes, -1)));
	siguiente_->setEnabled(b && (trozo_ + 1 < trocear(b->texto(cita_.libro, cita_.capitulo, cita_.versiculo)).size() ||
								 otroVersiculo(*b, despues, 1)));
}

bool PanelBiblia::otroVersiculo(const Biblia &b, Cita &cita, int sentido) const
{
	Cita otra = cita;
	if (!b.mover(otra, sentido))
		return false;
	if (hasta_ && (otra.libro != cita.libro || otra.capitulo != cita.capitulo || otra.versiculo > hasta_ ||
				   b.fin(otra.libro, otra.capitulo, otra.versiculo) < desde_))
		return false;
	cita = otra;
	return true;
}

void PanelBiblia::buscar(const QString &texto)
{
	resultados_->clear();
	halladas_.clear();
	const bool hay = version_->count() > 0;
	const bool buscando = hay && !texto.trimmed().isEmpty();
	resultados_->setVisible(buscando);
	partes_->setVisible(hay && !buscando);
	titulo_->setVisible(hay && !buscando);
	verCapitulo_->setVisible(!buscando && hasta_ && partes_->count() > 0);
	const Biblia *b = buscando ? biblia() : nullptr;
	if (!b)
		return;
	if (const std::optional<Cita> c = leerCita(texto)) {
		if (c->hasta && c->hasta < c->versiculo)
			avisar(u"El rango está al revés: escribe primero el versículo menor."_s);
		else if (!b->hay(*c))
			avisar(u"%1 no está en esta versión."_s.arg(nombreDeCita(c->libro, c->capitulo, c->versiculo)));
		else if (c->hasta > b->ultimo(c->libro, c->capitulo))
			avisar(u"El rango se sale: %1 %2 llega hasta el versículo %3."_s
					   .arg(Libros::nombre(c->libro))
					   .arg(c->capitulo)
					   .arg(b->ultimo(c->libro, c->capitulo)));
		else
			halladas_.append(*c);
	} else {
		halladas_ = b->buscar(texto);
		if (halladas_.isEmpty() && texto.trimmed().size() >= 3)
			avisar(u"No se encontró."_s);
	}
	for (const Cita &c : std::as_const(halladas_)) {
		const int v = b->comienzo(c.libro, c.capitulo, c.versiculo);
		resultados_->addItem(u"%1\n%2"_s.arg(
			c.hasta ? nombreDeCita(c.libro, c.capitulo, c.versiculo, c.hasta)
					: nombreDeCita(c.libro, c.capitulo, v, b->fin(c.libro, c.capitulo, v)),
			corto(b->texto(c.libro, c.capitulo, c.versiculo))));
	}
}

QJsonObject PanelBiblia::buscarRemoto(const QString &texto)
{
	const Biblia *b = biblia();
	if (!b)
		return {{u"mensaje"_s, u"El PC todavía no tiene ninguna Biblia."_s}};
	QList<Cita> citas;
	if (const std::optional<Cita> c = leerCita(texto)) {
		if (!b->hay(*c) || (c->hasta && c->hasta < c->versiculo))
			return {{u"mensaje"_s, u"Esa cita no está en esta versión."_s}};
		// Desde el citado hasta el final del rango o, sin rango, del capítulo: para seguir.
		const int fin = c->hasta ? c->hasta : b->ultimo(c->libro, c->capitulo);
		for (int v = c->versiculo; v <= fin && citas.size() < 200; ++v)
			if (b->comienzo(c->libro, c->capitulo, v) == v || v == c->versiculo)
				citas.append({c->libro, c->capitulo, v, c->hasta});
	} else {
		citas = b->buscar(texto, 30);
	}
	QJsonArray lista;
	for (const Cita &c : std::as_const(citas)) {
		const int v = b->comienzo(c.libro, c.capitulo, c.versiculo);
		lista.append(QJsonObject{
			{u"libro"_s, c.libro},
			{u"capitulo"_s, c.capitulo},
			{u"versiculo"_s, c.versiculo},
			{u"hasta"_s, c.hasta},
			{u"cita"_s, nombreDeCita(c.libro, c.capitulo, v, b->fin(c.libro, c.capitulo, v))},
			{u"texto"_s, b->texto(c.libro, c.capitulo, c.versiculo)},
		});
	}
	QJsonObject o{{u"versiculos"_s, lista}};
	if (lista.isEmpty())
		o[u"mensaje"_s] = u"No se encontró."_s;
	return o;
}

QString PanelBiblia::ponerRemoto(const Cita &cita)
{
	const Biblia *b = biblia();
	if (!b || !b->hay(cita))
		return u"Ese versículo no está en la versión elegida en el PC."_s;
	if (!destinos || destinos().isEmpty())
		return u"En el PC no hay ningún destino marcado para la letra."_s;
	hasta_ = cita.hasta >= cita.versiculo ? cita.hasta : 0;
	// El rango empieza donde empezaba, aunque ahora se pida uno de en medio.
	desde_ = !hasta_ ? 0 : (desde_ && desde_ <= cita.versiculo && cita.libro == cita_.libro &&
								cita.capitulo == cita_.capitulo)
							   ? desde_
							   : cita.versiculo;
	partes_->clear();
	mostrar(cita);
	return {};
}

void PanelBiblia::listarCapitulo()
{
	const Biblia *b = biblia();
	partes_->clear();
	if (!b)
		return;
	QString titulo = u"%1 %2"_s.arg(Libros::nombre(cita_.libro)).arg(cita_.capitulo);
	if (hasta_)
		titulo += u":%1-%2"_s.arg(desde_).arg(hasta_);
	titulo_->setText(titulo);
	actual_ = -1;
	const Biblia::Capitulo capitulo = b->libros.value(cita_.libro).value(cita_.capitulo);
	for (auto v = capitulo.constBegin(); v != capitulo.constEnd(); ++v) {
		const int fin = b->fin(cita_.libro, cita_.capitulo, v.key());
		if (hasta_ && (fin < desde_ || v.key() > hasta_))
			continue;
		const QString numero = fin > v.key() ? u"%1-%2"_s.arg(v.key()).arg(fin) : QString::number(v.key());
		auto *item = new QListWidgetItem(u"%1  %2"_s.arg(numero, corto(v.value())), partes_);
		item->setData(Qt::UserRole, v.key());
		if (v.key() == cita_.versiculo)
			actual_ = partes_->count() - 1;
	}
	resultados_->hide();
	partes_->show();
	titulo_->show();
}

void PanelBiblia::mostrar(const Cita &cita, int trozo)
{
	const Biblia *b = biblia();
	if (!b || !b->hay(cita))
		return;
	const bool otroCapitulo = cita.libro != cita_.libro || cita.capitulo != cita_.capitulo || partes_->count() == 0;
	cita_ = cita;
	cita_.versiculo = b->comienzo(cita.libro, cita.capitulo, cita.versiculo);
	cita_.hasta = 0;
	const QStringList trozos = trocear(b->texto(cita.libro, cita.capitulo, cita.versiculo));
	trozo_ = std::clamp<int>(trozo, 0, int(trozos.size()) - 1);
	if (otroCapitulo)
		listarCapitulo();
	resultados_->hide();
	partes_->show();
	titulo_->show();
	for (int i = 0; i < partes_->count(); ++i)
		if (partes_->item(i)->data(Qt::UserRole).toInt() == cita_.versiculo)
			actual_ = i;
	QString pie = nombreDeCita(cita_.libro, cita_.capitulo, cita_.versiculo,
							   b->fin(cita_.libro, cita_.capitulo, cita_.versiculo));
	if (conVersion_->isChecked())
		pie += u" · "_s + b->nombre;
	if (trozos.size() > 1)
		pie += u" · %1 de %2"_s.arg(trozo_ + 1).arg(trozos.size());
	if (hayDestino())
		poner({trozos.value(trozo_), pie});
	actualizar();
}

void PanelBiblia::elegir(int resultado)
{
	if (resultado < 0 || resultado >= halladas_.size())
		return;
	aviso_->hide();
	const Cita cita = halladas_.at(resultado);
	hasta_ = cita.hasta;
	desde_ = hasta_ ? cita.versiculo : 0;
	// La lista se vuelve a hacer: puede haber cambiado el rango.
	partes_->clear();
	mostrar(cita);
	// El teclado vuelve a las teclas de la letra.
	campo_->clearFocus();
	window()->setFocus();
}

void PanelBiblia::ir(int parte)
{
	if (const QListWidgetItem *item = partes_->item(parte))
		mostrar({cita_.libro, cita_.capitulo, item->data(Qt::UserRole).toInt(), 0});
}

void PanelBiblia::paso(int sentido)
{
	const Biblia *b = cita_.libro ? biblia() : nullptr;
	if (!b)
		return;
	const int trozos = int(trocear(b->texto(cita_.libro, cita_.capitulo, cita_.versiculo)).size());
	if (const int otro = trozo_ + sentido; otro >= 0 && otro < trozos) {
		mostrar(cita_, otro);
		return;
	}
	Cita otra = cita_;
	if (!otroVersiculo(*b, otra, sentido))
		return;
	// Hacia atrás se entra por el último trozo.
	mostrar(otra, sentido < 0 ? 1000000 : 0);
}

void PanelBiblia::importar()
{
	const QStringList rutas = dialogos_.abrirArchivos(
		this, u"Biblia"_s, u"Biblias (*.xml *.osis *.usfm *.sfm *.usx *.xmm *.ont *.txt *.sqlite3 *.mybible *.bblx *.bbli);;Todos (*)"_s);
	if (rutas.isEmpty())
		return;
	aviso_->hide();
	QString motivo;
	const std::optional<Biblia> nueva = importarBiblia(rutas, &motivo);
	if (!nueva) {
		avisar(motivo);
		return;
	}
	previsualizar(*nueva);
}

void PanelBiblia::previsualizar(const Biblia &nueva)
{
	auto *d = new QDialog(window());
	d->setObjectName(u"vistaBiblia"_s);
	d->setAttribute(Qt::WA_DeleteOnClose);
	d->setWindowModality(Qt::WindowModal);
	d->setWindowTitle(u"Importar Biblia"_s);
	d->resize(560, 500);
	auto *en = new QVBoxLayout(d);
	en->addWidget(new QLabel(u"Nombre de la versión"_s));
	auto *nombre = new QLineEdit(nueva.nombre);
	nombre->setObjectName(u"nombreBiblia"_s);
	nombre->setMaxLength(60);
	en->addWidget(nombre);

	int capitulos = 0;
	for (const Biblia::Libro &l : nueva.libros)
		capitulos += int(l.size());
	QString texto = u"%1 libros, %2 capítulos, %3 versículos.\n\n"_s.arg(nueva.libros.size())
						.arg(capitulos)
						.arg(nueva.versiculos());
	// El primero que traiga y uno conocido, para ver que las tildes y los libros van bien.
	const Cita primero{nueva.libros.firstKey(), nueva.libros.first().firstKey(),
					   nueva.libros.first().first().firstKey(), 0};
	for (const Cita &c : {primero, Cita{43, 3, 16, 0}})
		if (nueva.hay(c))
			texto += u"%1\n%2\n\n"_s.arg(nombreDeCita(c.libro, c.capitulo, c.versiculo),
										 corto(nueva.texto(c.libro, c.capitulo, c.versiculo)));
	const QStringList faltas = nueva.faltas();
	texto += faltas.isEmpty() ? u"Está completa: no faltan libros ni capítulos."_s
							  : u"Atención, está incompleta:\n"_s + faltas.mid(0, 40).join(u'\n') +
									(faltas.size() > 40 ? u"\n…"_s : QString());
	if (!nueva.omitidos.isEmpty())
		texto = u"No se reconocieron estos libros y quedan fuera: %1.\n\n"_s.arg(nueva.omitidos.join(u", "_s)) + texto;
	// Se mira el nombre escrito, no el del archivo.
	auto *repetido = new QLabel(u"Ya hay una versión con ese nombre: se sustituirá."_s);
	repetido->setObjectName(u"nombreRepetido"_s);
	repetido->setWordWrap(true);
	repetido->setStyleSheet(u"color: #ffb454;"_s);
	en->addWidget(repetido);
	const auto existe = [this](const QString &escrito) {
		return biblias_.nombres().contains(Biblias::nombreLimpio(escrito), Qt::CaseInsensitive);
	};
	repetido->setVisible(existe(nueva.nombre));
	connect(nombre, &QLineEdit::textChanged, d,
			[repetido, existe](const QString &escrito) { repetido->setVisible(existe(escrito)); });
	auto *vista = new QPlainTextEdit(texto);
	vista->setObjectName(u"resumenBiblia"_s);
	vista->setReadOnly(true);
	en->addWidget(vista, 1);

	auto *botones = new QHBoxLayout;
	auto *cancelar = Estilo::boton(u"Cancelar"_s);
	cancelar->setObjectName(u"cancelarBiblia"_s);
	auto *agregar = Estilo::boton(u"Agregar"_s, "claro");
	agregar->setObjectName(u"agregarBiblia"_s);
	botones->addStretch();
	botones->addWidget(cancelar);
	botones->addWidget(agregar);
	en->addLayout(botones);
	connect(cancelar, &QPushButton::clicked, d, &QDialog::close);
	connect(agregar, &QPushButton::clicked, d, [this, d, nombre, nueva, existe] {
		Biblia b = nueva;
		b.nombre = Biblias::nombreLimpio(nombre->text());
		const QPointer<QDialog> sigue(d);
		if (existe(b.nombre) &&
			(!dialogos_.confirmar(d, u"Sustituir versión"_s,
								  u"Ya hay una versión «%1». ¿Sustituirla por la importada?"_s.arg(b.nombre),
								  u"Sustituir"_s) ||
			 !sigue))
			return;
		const QString motivo = biblias_.guardar(b);
		d->close();
		if (!motivo.isEmpty()) {
			avisar(motivo);
			return;
		}
		ajustes_.setValue(u"biblia/version"_s, b.nombre);
		listarVersiones();
		if (cita_.libro && biblia() && biblia()->hay(cita_))
			listarCapitulo();
		actualizar();
	});
	d->open();
}
