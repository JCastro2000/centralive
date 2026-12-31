#include "configurar.h"

#include "canal_pagina.h"

#include "estilo.h"
#include "mando.h"
#include "mando_pagina.h"
#include "rotulo.h"
#include "propiedades.h"
#include "teclado.h"
#include "ventana.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFontComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QNetworkInterface>
#include <QPainter>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace {

struct Seccion {
	const char *clave;
	const char *titulo;
	const char *explicacion;
};

constexpr Seccion lasSecciones[] = {
	{"general", "General", "Cómo se comporta el programa."},
	{"emision", "Emisión", "A dónde se transmite y qué hacer si se corta."},
	{"canal", "Canal de YouTube", "Prepara el título y la miniatura de cada transmisión al abrir el programa."},
	{"codificacion", "Codificación", "Cómo se comprime el video que se transmite."},
	{"grabacion", "Grabación", "Dónde y cómo se guarda lo que se graba."},
	{"video", "Video", "Resolución, cuadros y color de lo que se produce."},
	{"audio", "Audio", "Sonido que se produce y por dónde se escucha."},
	{"salidas", "Salidas", "Las pantallas que puedes usar. Aquí los cambios se aplican al momento."},
	{"transiciones", "Transiciones", "Cómo entra cada cosa en cada salida."},
	{"himnos", "Himnos y Biblia", "El aspecto de la letra en cada salida. El texto se achica solo si no cabe."},
	{"atajos", "Atajos de teclado",
	 "No actúan mientras se escribe en un campo. «En segundo plano» los deja actuar con otro programa delante."},
	{"midi", "Teclado MIDI",
	 "Teclados y botoneras MIDI: pulsa «Aprender» y toca la tecla, el botón o el control que quieras usar."},
	{"mando", "Control de juego",
	 "Un control de Xbox, PlayStation u otro para mover la cámara PTZ."},
	{"actualizaciones", "Actualizaciones",
	 "Versiones nuevas del programa. Se descargan cuando lo pidas y se instalan al cerrar; nunca al aire."},
};

using Opciones = QList<std::pair<QString, QVariant>>;

QComboBox *lista(const QString &nombre, const Opciones &opciones, const QVariant &actual)
{
	auto *c = new QComboBox;
	c->setObjectName(nombre);
	for (const auto &[texto, valor] : opciones)
		c->addItem(texto, valor);
	if (c->findData(actual) < 0)
		c->addItem(actual.toString(), actual);
	c->setCurrentIndex(c->findData(actual));
	return c;
}

void campoLista(QFormLayout *forma, const QString &rotulo, const QString &nombre, const Opciones &opciones,
				QString &destino)
{
	QComboBox *c = lista(nombre, opciones, destino);
	QObject::connect(c, &QComboBox::currentIndexChanged, c,
					 [c, &destino] { destino = c->currentData().toString(); });
	forma->addRow(rotulo, c);
}

void campoLista(QFormLayout *forma, const QString &rotulo, const QString &nombre, const Opciones &opciones,
				int &destino)
{
	QComboBox *c = lista(nombre, opciones, destino);
	QObject::connect(c, &QComboBox::currentIndexChanged, c,
					 [c, &destino] { destino = c->currentData().toInt(); });
	forma->addRow(rotulo, c);
}

void campoNumero(QFormLayout *forma, const QString &rotulo, const QString &nombre, int minimo, int maximo,
				 int &destino, const QString &sufijo = {}, const QString &cero = {})
{
	auto *n = new QSpinBox;
	n->setObjectName(nombre);
	n->setRange(minimo, maximo);
	n->setSuffix(sufijo);
	n->setSpecialValueText(cero);
	n->setValue(destino);
	QObject::connect(n, &QSpinBox::valueChanged, n, [&destino](int v) { destino = v; });
	forma->addRow(rotulo, n);
}

void campoSiNo(QFormLayout *forma, const QString &rotulo, const QString &nombre, bool &destino)
{
	auto *c = new QCheckBox(rotulo);
	c->setObjectName(nombre);
	c->setChecked(destino);
	QObject::connect(c, &QCheckBox::toggled, c, [&destino](bool v) { destino = v; });
	forma->addRow(c);
}

QLineEdit *campoTexto(QFormLayout *forma, const QString &rotulo, const QString &nombre, QString &destino)
{
	auto *t = new QLineEdit(destino);
	t->setObjectName(nombre);
	QObject::connect(t, &QLineEdit::textChanged, t, [&destino](const QString &v) { destino = v; });
	forma->addRow(rotulo, t);
	return t;
}

// «1920x1080», elegida de la lista o escrita.
void campoTamano(QFormLayout *forma, const QString &rotulo, const QString &nombre, int &ancho, int &alto,
				 const QString &cero = {})
{
	auto *c = new QComboBox;
	c->setObjectName(nombre);
	c->setEditable(true);
	if (!cero.isEmpty())
		c->addItem(cero);
	for (const char *t : {"3840x2160", "2560x1440", "1920x1080", "1600x900", "1280x720", "854x480"})
		c->addItem(QString::fromLatin1(t));
	c->setCurrentText(ancho && alto ? u"%1x%2"_s.arg(ancho).arg(alto) : cero);
	QObject::connect(c, &QComboBox::currentTextChanged, c, [&ancho, &alto, cero](const QString &texto) {
		const QStringList partes = texto.toLower().split(u'x');
		const int w = partes.value(0).trimmed().toInt();
		const int h = partes.value(1).trimmed().toInt();
		if (partes.size() == 2 && w >= 32 && h >= 32) {
			ancho = w & ~1;
			alto = h & ~1;
		} else if (!cero.isEmpty() && texto == cero) {
			ancho = alto = 0;
		}
	});
	forma->addRow(rotulo, c);
}

QLineEdit *campoRuta(QFormLayout *forma, const QString &rotulo, const QString &nombre, const QString &actual,
					 std::function<QString()> buscar, std::function<void(const QString &)> poner)
{
	auto *fila = new QWidget;
	auto *en = new QHBoxLayout(fila);
	en->setContentsMargins(0, 0, 0, 0);
	auto *t = new QLineEdit(actual);
	t->setObjectName(nombre);
	auto *b = Estilo::boton(u"Buscar…"_s);
	b->setObjectName(nombre + u"Buscar"_s);
	en->addWidget(t, 1);
	en->addWidget(b);
	QObject::connect(t, &QLineEdit::textChanged, t, std::move(poner));
	QObject::connect(b, &QPushButton::clicked, b, [t, buscar] {
		const QString ruta = buscar();
		if (!ruta.isEmpty())
			t->setText(ruta);
	});
	forma->addRow(rotulo, fila);
	return t;
}

QFormLayout *formulario(QVBoxLayout *en, const QString &titulo = {})
{
	auto *caja = new QFrame;
	caja->setObjectName(u"panel"_s);
	auto *forma = new QFormLayout(caja);
	forma->setContentsMargins(14, 14, 14, 14);
	forma->setRowWrapPolicy(QFormLayout::DontWrapRows);
	forma->setSpacing(10);
	if (!titulo.isEmpty()) {
		auto *l = new QLabel(titulo);
		l->setStyleSheet(u"font-weight: 700; font-size: 14px;"_s);
		forma->addRow(l);
	}
	en->addWidget(caja);
	return forma;
}

// Opciones de un codificador encima de las del programa. En «propios» queda solo lo
// que se aparta de ellas.
EditorPropiedades *editorCodificador(const QString &id, const QJsonObject &base, QJsonObject &propios)
{
	const QByteArray tipo = id.toLatin1();
	QJsonObject juntos = base;
	for (auto it = propios.constBegin(); it != propios.constEnd(); ++it)
		juntos.insert(it.key(), it.value());
	obs_data_t *datos = datosDe(obs_encoder_defaults(tipo.constData()), juntos);
	auto *editor = new EditorPropiedades(obs_get_encoder_properties(tipo.constData()), datos);
	obs_data_release(datos);
	editor->setObjectName(u"opcionesCodificador"_s);
	editor->alCambiar = [editor, base, &propios] {
		QJsonObject puestos = editor->ajustes();
		for (auto it = base.constBegin(); it != base.constEnd(); ++it)
			if (puestos.value(it.key()) == it.value())
				puestos.remove(it.key());
		propios = puestos;
	};
	return editor;
}

Opciones codificadores()
{
	Opciones lista{{u"Automático (NVENC H.264 si lo hay)"_s, QString()}};
	for (const Codificador &c : Motor::codificadoresVideo())
		lista.append({c.nombre, c.id});
	return lista;
}

const Opciones tasasAudio{{u"96 kbps"_s, 96}, {u"128 kbps"_s, 128}, {u"160 kbps"_s, 160},
						  {u"192 kbps"_s, 192}, {u"256 kbps"_s, 256}, {u"320 kbps"_s, 320}};

} // namespace

QStringList PantallaConfiguracion::secciones()
{
	QStringList lista;
	for (const Seccion &s : lasSecciones)
		lista.append(QString::fromLatin1(s.clave));
	return lista;
}

PantallaConfiguracion::PantallaConfiguracion(Ventana &ventana) : ventana_(ventana)
{
	setObjectName(u"configuracion"_s);
	copia_ = ventana_.configuracion();
	clave_ = ventana_.clave();
	mesa_ = mesaAntes_ = ventana_.proyecto().mesa();
	entradaAmbiente_ = entradaAmbienteAntes_ = ventana_.proyecto().ambiente();
	actual_ = secciones().first();
	armar();
	armarPaginas();
}

void PantallaConfiguracion::armar()
{
	auto *todo = new QVBoxLayout(this);
	todo->setContentsMargins(0, 0, 0, 0);

	auto *barra = new QFrame;
	barra->setObjectName(u"barra"_s);
	barra->setFixedHeight(54);
	auto *arriba = new QHBoxLayout(barra);
	arriba->setContentsMargins(16, 0, 16, 0);
	auto *volver = Estilo::boton(u"Volver"_s);
	volver->setObjectName(u"volver"_s);
	auto *titulo = new QLabel(u"Configuración"_s);
	titulo->setObjectName(u"titulo"_s);
	perfil_ = Estilo::boton({});
	perfil_->setObjectName(u"perfil"_s);
	auto *rotulo = new QLabel(u"Perfil"_s);
	rotulo->setProperty("tenue", true);
	arriba->addWidget(volver);
	arriba->addSpacing(10);
	arriba->addWidget(titulo);
	arriba->addStretch();
	arriba->addWidget(rotulo);
	arriba->addWidget(perfil_);
	todo->addWidget(barra);
	connect(volver, &QPushButton::clicked, this, [this] { ventana_.cerrarConfiguracion(); });
	connect(perfil_, &QPushButton::clicked, this, [this] { menuPerfil(); });

	auto *centro = new QHBoxLayout;
	centro->setContentsMargins(12, 8, 12, 12);
	centro->setSpacing(12);
	todo->addLayout(centro, 1);

	auto *lado = new QFrame;
	lado->setObjectName(u"panel"_s);
	lado->setFixedWidth(240);
	auto *indice = new QVBoxLayout(lado);
	busqueda_ = new QLineEdit;
	busqueda_->setObjectName(u"buscar"_s);
	busqueda_->setPlaceholderText(u"Buscar una opción"_s);
	busqueda_->setClearButtonEnabled(true);
	indice->addWidget(busqueda_);
	auto *nombres = new QWidget;
	nombres->setObjectName(u"secciones"_s);
	auto *filas = new QVBoxLayout(nombres);
	filas->setContentsMargins(0, 8, 0, 0);
	for (const Seccion &s : lasSecciones) {
		auto *b = Estilo::boton(QString::fromUtf8(s.titulo));
		b->setCheckable(true);
		const QString clave = QString::fromLatin1(s.clave);
		b->setObjectName(u"seccion_"_s + clave);
		connect(b, &QPushButton::clicked, this, [this, clave] { mostrarSeccion(clave); });
		botones_.append(b);
		filas->addWidget(b);
	}
	filas->addStretch();
	indice->addWidget(nombres, 1);
	centro->addWidget(lado);
	connect(busqueda_, &QLineEdit::textChanged, this, [this](const QString &t) { buscar(t); });

	auto *derecha = new QVBoxLayout;
	centro->addLayout(derecha, 1);
	aviso_ = new QLabel;
	aviso_->setObjectName(u"bloqueo"_s);
	aviso_->setWordWrap(true);
	derecha->addWidget(aviso_);
	paginas_ = new QStackedWidget;
	derecha->addWidget(paginas_, 1);
	error_ = new QLabel;
	error_->setObjectName(u"error"_s);
	error_->setStyleSheet(u"color: #ffb454; font-weight: 600;"_s);
	error_->setWordWrap(true);
	derecha->addWidget(error_);

	auto *abajo = new QHBoxLayout;
	auto *restablecer = Estilo::boton(u"Restablecer esta sección"_s);
	restablecer->setObjectName(u"restablecer"_s);
	auto *cancelar = Estilo::boton(u"Cancelar"_s);
	cancelar->setObjectName(u"cancelar"_s);
	auto *poner = Estilo::boton(u"Aplicar"_s, "claro");
	poner->setObjectName(u"aplicar"_s);
	abajo->addWidget(restablecer);
	abajo->addStretch();
	abajo->addWidget(cancelar);
	abajo->addWidget(poner);
	derecha->addLayout(abajo);
	connect(restablecer, &QPushButton::clicked, this, [this] {
		// Lo que se le enseñó a cada control no es un ajuste: se conserva.
		const QJsonObject ensenados = Mando::Ajustes::deJson(copia_.mando).ensenados;
		copia_.restablecer(actual_);
		if (actual_ == u"mando"_s && !ensenados.isEmpty()) {
			Mando::Ajustes a;
			a.ensenados = ensenados;
			copia_.mando = a.aJson();
		}
		if (actual_ == u"grabacion"_s)
			copia_.restablecer(u"codificacionGrabacion"_s);
		armarPaginas();
	});
	connect(cancelar, &QPushButton::clicked, this, [this] { recargar(); });
	connect(poner, &QPushButton::clicked, this, [this] { aplicar(); });
}

void PantallaConfiguracion::recargar()
{
	copia_ = ventana_.configuracion();
	clave_ = ventana_.clave();
	apagados_.clear();
	claveCambiada_ = false;
	mesa_ = mesaAntes_ = ventana_.proyecto().mesa();
	entradaAmbiente_ = entradaAmbienteAntes_ = ventana_.proyecto().ambiente();
	error_->clear();
	armarPaginas();
}

bool PantallaConfiguracion::aplicar()
{
	const QString motivo =
		ventana_.aplicarConfiguracion(copia_, claveCambiada_ ? std::optional<QString>(clave_) : std::nullopt);
	// Si no se aplicó, se conserva lo elegido para corregirlo.
	error_->setText(motivo);
	if (!motivo.isEmpty())
		return false;
	if (canal_)
		if (const QString fallo = canal_->aplicar(); !fallo.isEmpty()) {
			error_->setText(fallo);
			return false;
		}
	if (mesa_ != mesaAntes_)
		ventana_.ponerMesa(mesa_);
	if (entradaAmbiente_ != entradaAmbienteAntes_)
		ventana_.cambiarDesdeAsistente([this](Proyecto &p) { p.marcarAmbiente(entradaAmbiente_); });
	recargar();
	return true;
}

void PantallaConfiguracion::armarPaginas()
{
	perfil_->setText(ventana_.perfiles().activo());
	ventana_.aprenderMidi({});
	ambiente_ = AjustesAmbiente::deJson(copia_.ambiente);
	while (paginas_->count()) {
		QWidget *w = paginas_->widget(0);
		paginas_->removeWidget(w);
		// Puede ser uno de sus botones quien pidió rehacerlas.
		for (QWidget *hijo : w->findChildren<QWidget *>())
			hijo->setObjectName({});
		w->deleteLater();
	}
	bloqueo_ = ventana_.motivoBloqueo();
	for (const Seccion &s : lasSecciones) {
		auto *area = new QScrollArea;
		area->setWidgetResizable(true);
		auto *dentro = new QWidget;
		auto *en = new QVBoxLayout(dentro);
		en->setContentsMargins(0, 0, 8, 0);
		auto *titulo = new QLabel(QString::fromUtf8(s.titulo));
		titulo->setStyleSheet(u"font-size: 20px; font-weight: 700;"_s);
		auto *explicacion = new QLabel(QString::fromUtf8(s.explicacion));
		explicacion->setProperty("tenue", true);
		en->addWidget(titulo);
		en->addWidget(explicacion);
		QWidget *cuerpo = pagina(QString::fromLatin1(s.clave));
		cuerpo->setObjectName(u"pagina_"_s + QString::fromLatin1(s.clave));
		en->addWidget(cuerpo);
		en->addStretch();
		area->setWidget(dentro);
		paginas_->addWidget(area);
	}
	mostrarSeccion(actual_);
	buscar(busqueda_->text());
}

void PantallaConfiguracion::revisarBloqueo()
{
	if (ventana_.motivoBloqueo() != bloqueo_)
		armarPaginas();
}

void PantallaConfiguracion::mostrarSeccion(const QString &seccion)
{
	const int i = int(secciones().indexOf(seccion));
	if (i < 0)
		return;
	actual_ = seccion;
	paginas_->setCurrentIndex(i);
	for (int j = 0; j < botones_.size(); ++j)
		botones_[j]->setChecked(i == j);
	const bool afecta = !bloqueo_.isEmpty() && (seccion == u"emision"_s || seccion == u"codificacion"_s ||
												seccion == u"grabacion"_s || seccion == u"video"_s ||
												seccion == u"audio"_s);
	aviso_->setVisible(afecta);
	aviso_->setText(bloqueo_);
}

void PantallaConfiguracion::buscar(const QString &texto)
{
	const QString buscado = texto.trimmed();
	int primera = -1;
	for (int i = 0; i < paginas_->count(); ++i) {
		QWidget *p = paginas_->widget(i);
		bool hallado = false;
		const auto mirar = [&](QWidget *w, const QString &suyo) {
			const bool esta = !buscado.isEmpty() && suyo.contains(buscado, Qt::CaseInsensitive);
			hallado |= esta;
			Estilo::marcar(w, "hallado", esta ? u"si"_s : QString());
			const QString antes = w->property("estiloAntes").toString();
			if (!w->property("estiloAntes").isValid())
				w->setProperty("estiloAntes", w->styleSheet());
			w->setStyleSheet(esta ? antes + u"background: #6b4a12;"_s : w->property("estiloAntes").toString());
		};
		for (QLabel *l : p->findChildren<QLabel *>())
			mirar(l, l->text());
		for (QCheckBox *c : p->findChildren<QCheckBox *>())
			mirar(c, c->text());
		botones_[i]->setVisible(buscado.isEmpty() || hallado);
		if (hallado && primera < 0)
			primera = i;
	}
	if (primera >= 0 && !botones_[paginas_->currentIndex()]->isVisibleTo(this))
		mostrarSeccion(secciones().at(primera));
}

// Los atajos de una acción: hasta dos, cada uno con sus teclas y si vale en segundo plano.
void PantallaConfiguracion::llenarAtajos(const QString &accion)
{
	QWidget *fila = filasAtajos_.value(accion);
	if (!fila)
		return;
	for (QWidget *hijo : fila->findChildren<QWidget *>(Qt::FindDirectChildrenOnly)) {
		hijo->setObjectName({});
		hijo->hide();
		hijo->deleteLater();
	}
	auto *en = static_cast<QHBoxLayout *>(fila->layout());
	while (QLayoutItem *item = en->takeAt(0))
		delete item;
	auto *nombre = new QLabel(nombreDeAccion(accion));
	en->addWidget(nombre, 1);
	const QList<Atajo> atajos = Atajos::de(copia_.atajos, accion);
	const QList<Atajo> puestos = Atajos::de(ventana_.configuracion().atajos, accion);
	// Uno de más, vacío, para agregar.
	const int huecos = std::min(Atajos::porAccion, int(atajos.size()) + 1);
	for (int i = 0; i < huecos; ++i) {
		const bool hay = i < atajos.size();
		const QString numero = u"_%1_%2"_s.arg(accion).arg(i);
		auto *teclas = new CapturaTeclas(hay ? atajos.at(i).teclas : QString(),
										 [this, accion, i](const QString &t) { ponerAtajo(accion, i, t); });
		teclas->setObjectName(u"tecla"_s + numero);
		teclas->setMinimumWidth(130);
		en->addWidget(teclas);
		if (!hay)
			continue;
		const bool vale = Atajos::valeEnSegundoPlano(atajos.at(i).teclas);
		// Un perfil puede traerlo puesto con teclas que no se admiten: se apaga, y al
		// aplicar queda apagado.
		if (!vale && atajos.at(i).global) {
			QList<Atajo> lista = Atajos::de(copia_.atajos, accion);
			lista[i].global = false;
			Atajos::poner(copia_.atajos, accion, lista);
			apagados_.insert(accion + u' ' + atajos.at(i).teclas);
		}
		auto *global = new QCheckBox(vale ? u"En segundo plano"_s : u"En segundo plano (pide Ctrl, Alt o Windows)"_s);
		global->setObjectName(u"global"_s + numero);
		global->setChecked(vale && atajos.at(i).global);
		global->setEnabled(vale);
		connect(global, &QCheckBox::toggled, this, [this, accion, i](bool si) {
			QList<Atajo> lista = Atajos::de(copia_.atajos, accion);
			if (i < lista.size()) {
				lista[i].global = si;
				Atajos::poner(copia_.atajos, accion, lista);
			}
		});
		en->addWidget(global);
		auto *fuera = Estilo::boton(u"Quitar"_s);
		fuera->setObjectName(u"quitarTecla"_s + numero);
		connect(fuera, &QPushButton::clicked, this, [this, accion, i] {
			QList<Atajo> lista = Atajos::de(copia_.atajos, accion);
			if (i < lista.size()) {
				lista.removeAt(i);
				Atajos::poner(copia_.atajos, accion, lista);
			}
			llenarAtajos(accion);
		});
		en->addWidget(fuera);
		const auto advertir = [&](const QString &texto) {
			auto *l = new QLabel(texto);
			l->setObjectName(u"fallo"_s + numero);
			l->setStyleSheet(u"color: #ffb454; font-weight: 600;"_s);
			en->addWidget(l);
		};
		// Solo de los que ya están aplicados se sabe qué dijo Windows.
		const Teclado::Fallo fallo = puestos.contains(atajos.at(i))
										 ? ventana_.teclado().fallo(accion, atajos.at(i).teclas)
										 : Teclado::Fallo::Ninguno;
		if (apagados_.contains(accion + u' ' + atajos.at(i).teclas))
			advertir(u"Se apagó «En segundo plano»"_s);
		else if (fallo == Teclado::Fallo::Ocupado)
			advertir(u"Otra aplicación usa esas teclas"_s);
		else if (fallo == Teclado::Fallo::Rechazado)
			advertir(u"Windows no admite esas teclas"_s);
	}
}

void PantallaConfiguracion::ponerAtajo(const QString &accion, int cual, const QString &teclas)
{
	QStringList acciones;
	for (const AccionTeclado &a : accionesDeTeclado())
		acciones.append(a.id);
	QList<Atajo> lista = Atajos::de(copia_.atajos, accion);
	for (const Atajo &a : lista)
		if (a.teclas == teclas)
			return;
	const QString otra = Atajos::usadoPor(copia_.atajos, acciones, teclas, accion);
	if (!otra.isEmpty()) {
		if (!ventana_.dialogos.confirmar(
				this, u"Atajo repetido"_s,
				u"«%1» ya se usa en «%2». ¿Moverlo a «%3»?"_s.arg(nombreDeTeclas(teclas), nombreDeAccion(otra),
																   nombreDeAccion(accion)),
				u"Mover"_s))
			return;
		QList<Atajo> suyas = Atajos::de(copia_.atajos, otra);
		suyas.removeIf([&teclas](const Atajo &a) { return a.teclas.compare(teclas, Qt::CaseInsensitive) == 0; });
		Atajos::poner(copia_.atajos, otra, suyas);
		llenarAtajos(otra);
	}
	if (cual < lista.size()) {
		lista[cual].teclas = teclas;
		if (lista[cual].global && !Atajos::valeEnSegundoPlano(teclas)) {
			lista[cual].global = false;
			apagados_.insert(accion + u' ' + teclas);
		}
	}
	else {
		lista.append({teclas});
	}
	Atajos::poner(copia_.atajos, accion, lista);
	llenarAtajos(accion);
}

QWidget *PantallaConfiguracion::pagina(const QString &seccion)
{
	auto *cuerpo = new QWidget;
	auto *en = new QVBoxLayout(cuerpo);
	en->setContentsMargins(0, 8, 0, 0);
	Motor &motor = ventana_.motor();
	const bool transmite = motor.transmitiendo();
	const bool graba = motor.grabando();

	if (seccion == u"atajos"_s) {
		auto *filtro = new QLineEdit;
		filtro->setObjectName(u"buscarAtajo"_s);
		filtro->setPlaceholderText(u"Buscar una acción por su nombre"_s);
		filtro->setClearButtonEnabled(true);
		en->addWidget(filtro);
		filasAtajos_.clear();
		for (const AccionTeclado &a : accionesDeTeclado()) {
			auto *fila = new QWidget;
			fila->setObjectName(u"atajo_"_s + a.id);
			auto *enFila = new QHBoxLayout(fila);
			enFila->setContentsMargins(0, 0, 0, 0);
			filasAtajos_.insert(a.id, fila);
			llenarAtajos(a.id);
			en->addWidget(fila);
		}
		connect(filtro, &QLineEdit::textChanged, cuerpo, [this](const QString &t) {
			for (auto it = filasAtajos_.constBegin(); it != filasAtajos_.constEnd(); ++it)
				it.value()->setVisible(nombreDeAccion(it.key()).contains(t.trimmed(), Qt::CaseInsensitive));
		});
	} else if (seccion == u"general"_s) {
		QFormLayout *f = formulario(en);
		campoSiNo(f, u"Grabar siempre que se transmite"_s, u"grabarAlTransmitir"_s, copia_.grabarAlTransmitir);
		campoSiNo(f, u"Preguntar antes de detener la transmisión"_s, u"confirmarDetener"_s,
				  copia_.confirmarDetener);
		campoSiNo(f, u"Preguntar antes de detener la grabación"_s, u"confirmarDetenerGrabacion"_s,
				  copia_.confirmarDetenerGrabacion);
		campoSiNo(f, u"Avisar cuando quede poco disco"_s, u"avisarDisco"_s, copia_.avisarDisco);
		QFormLayout *r = formulario(en, u"Rendimiento"_s);
		campoLista(r, u"Prioridad frente a otros programas"_s, u"prioridad"_s,
				   {{u"Alta"_s, u"alta"_s},
					{u"Por encima de lo normal"_s, u"encima"_s},
					{u"Normal"_s, u"normal"_s},
					{u"Por debajo de lo normal"_s, u"debajo"_s}},
				   copia_.prioridad);
		campoSiNo(r, u"Dibujar las páginas web con la tarjeta gráfica (al volver a abrir)"_s,
				  u"navegadorAcelerado"_s, copia_.navegadorAcelerado);
		auto *sala = new QCheckBox(u"Abrir la sala al iniciar"_s);
		sala->setObjectName(u"salaAlIniciar"_s);
		sala->setChecked(ventana_.sala().abrirAlIniciar());
		connect(sala, &QCheckBox::toggled, this, [this](bool v) { ventana_.sala().ponerAbrirAlIniciar(v); });
		f->addRow(sala);
		auto *preparar = Estilo::boton(u"Preparar este PC…"_s, "", u"El asistente de cámaras, sala, mesa y YouTube"_s);
		preparar->setObjectName(u"abrirAsistente"_s);
		connect(preparar, &QPushButton::clicked, this, [this] {
			// Cierra esta pantalla, así que se deja terminar el clic.
			QMetaObject::invokeMethod(&ventana_, [v = &ventana_] { v->abrirAsistente(); }, Qt::QueuedConnection);
		});
		f->addRow(preparar);
	} else if (seccion == u"canal"_s) {
		canal_ = new PaginaCanal(ventana_);
		en->addWidget(canal_);
	} else if (seccion == u"emision"_s) {
		QFormLayout *f = formulario(en, u"Destino"_s);
		campoLista(f, u"Servicio"_s, u"servicio"_s,
				   {{u"YouTube (RTMPS)"_s, u"youtube"_s}, {u"Servidor personalizado"_s, u"personalizado"_s}},
				   copia_.servicio);
		auto *servidor = campoTexto(f, u"Servidor"_s, u"servidor"_s, copia_.servidor);
		servidor->setPlaceholderText(u"rtmp://, rtmps:// o srt://"_s);
		auto *usuario = campoTexto(f, u"Usuario (si lo pide)"_s, u"usuario"_s, copia_.usuario);
		auto *servicio = cuerpo->findChild<QComboBox *>(u"servicio"_s);
		const auto propio = [servicio, servidor, usuario] {
			const bool si = servicio->currentData().toString() == u"personalizado"_s;
			servidor->setEnabled(si);
			usuario->setEnabled(si);
		};
		connect(servicio, &QComboBox::currentIndexChanged, cuerpo, propio);
		propio();
		auto *fila = new QWidget;
		auto *enFila = new QHBoxLayout(fila);
		enFila->setContentsMargins(0, 0, 0, 0);
		auto *clave = new QLineEdit(clave_);
		clave->setObjectName(u"clave"_s);
		clave->setEchoMode(QLineEdit::Password);
		auto *ver = Estilo::boton(u"Mostrar"_s);
		ver->setObjectName(u"mostrarClave"_s);
		ver->setCheckable(true);
		enFila->addWidget(clave, 1);
		enFila->addWidget(ver);
		f->addRow(u"Clave de transmisión"_s, fila);
		connect(clave, &QLineEdit::textChanged, this, [this](const QString &v) {
			clave_ = v.trimmed();
			claveCambiada_ = true;
		});
		connect(ver, &QPushButton::toggled, clave, [clave, ver](bool v) {
			clave->setEchoMode(v ? QLineEdit::Normal : QLineEdit::Password);
			ver->setText(v ? u"Ocultar"_s : u"Mostrar"_s);
		});
		if (const QString ilegible = ventana_.claveIlegible(); !ilegible.isEmpty()) {
			auto *aviso = new QLabel(ilegible);
			aviso->setObjectName(u"claveIlegible"_s);
			aviso->setStyleSheet(u"color: #ffb454; font-weight: 600;"_s);
			f->addRow(aviso);
		}
		auto *nota = new QLabel(u"Se guarda cifrada en este PC, fuera del proyecto. No se exporta con el perfil."_s);
		nota->setProperty("tenue", true);
		f->addRow(nota);
		QFormLayout *r = formulario(en, u"Si se corta internet"_s);
		campoSiNo(r, u"Reconectar solo"_s, u"reconectar"_s, copia_.reconectar);
		campoNumero(r, u"Intentos"_s, u"reintentos"_s, 0, 1000, copia_.reintentos, {}, u"Sin límite"_s);
		campoNumero(r, u"Espera entre intentos"_s, u"esperaReintentoS"_s, 2, 10, copia_.esperaReintentoS, u" s"_s);
		QFormLayout *red = formulario(en, u"Red (vale desde la próxima transmisión)"_s);
		campoNumero(red, u"Retraso de la emisión"_s, u"retrasoS"_s, 0, 600, copia_.retrasoS, u" s"_s,
					u"Sin retraso"_s);
		campoSiNo(red, u"Bajar la tasa de bits si la red no da (solo RTMP)"_s, u"tasaDinamica"_s,
				  copia_.tasaDinamica);
		campoSiNo(red, u"Optimizar el envío para redes lentas (solo RTMP)"_s, u"optimizarRed"_s,
				  copia_.optimizarRed);
		Opciones direcciones{{u"La que elija Windows"_s, QString()}};
		for (const QHostAddress &d : QNetworkInterface::allAddresses())
			if (!d.isLoopback() && !d.isLinkLocal())
				direcciones.append({d.toString(), d.toString()});
		campoLista(red, u"Salir por esta dirección de red (solo RTMP)"_s, u"ipLocal"_s, direcciones,
				   copia_.ipLocal);
		cuerpo->setEnabled(!transmite);
	} else if (seccion == u"codificacion"_s) {
		QFormLayout *f = formulario(en, u"Video"_s);
		campoLista(f, u"Codificador"_s, u"codificador"_s, codificadores(), copia_.codificador);
		campoTamano(f, u"Cambiar la escala de salida"_s, u"escala"_s, copia_.escalaAncho, copia_.escalaAlto,
					u"Desactivado"_s);
		const QString id =
			copia_.codificador.isEmpty() ? Motor::codificadorPredeterminado() : copia_.codificador;
		QJsonObject base{{u"rate_control"_s, u"CBR"_s}, {u"bitrate"_s, 6000}, {u"keyint_sec"_s, 2}};
		if (id == u"obs_x264"_s)
			base.insert(u"preset"_s, u"veryfast"_s);
		auto *editor = editorCodificador(id, base, copia_.ajustesCodificador);
		f->addRow(editor);
		QFormLayout *a = formulario(en, u"Audio (AAC)"_s);
		campoLista(a, u"Tasa de bits del audio"_s, u"audioKbps"_s, tasasAudio, copia_.audioKbps);
		auto *codificador = cuerpo->findChild<QComboBox *>(u"codificador"_s);
		// Cada codificador tiene sus opciones.
		connect(codificador, &QComboBox::currentIndexChanged, this, [this] {
			copia_.ajustesCodificador = {};
			QMetaObject::invokeMethod(this, [this] { armarPaginas(); }, Qt::QueuedConnection);
		});
		if (transmite) {
			editor->soloActivas({u"bitrate"_s});
			codificador->setEnabled(false);
			cuerpo->findChild<QComboBox *>(u"escala"_s)->setEnabled(false);
			cuerpo->findChild<QComboBox *>(u"audioKbps"_s)->setEnabled(false);
		}
	} else if (seccion == u"grabacion"_s) {
		QFormLayout *f = formulario(en, u"Archivo"_s);
		QLineEdit *carpeta = campoRuta(
			f, u"Carpeta"_s, u"carpeta"_s, copia_.carpeta,
			[this] { return ventana_.dialogos.carpeta(this, u"Carpeta de grabaciones"_s, copia_.carpeta); },
			[this](const QString &v) { copia_.carpeta = v; });
		carpeta->setPlaceholderText(u"La carpeta de videos del usuario"_s);
		campoLista(f, u"Formato"_s, u"formato"_s,
				   {{u"MKV (no se pierde si se apaga el PC)"_s, u"mkv"_s}, {u"MP4 fragmentado"_s, u"mp4"_s}},
				   copia_.formato);
		campoNumero(f, u"Archivo nuevo cada"_s, u"dividirMinutos"_s, 0, 600, copia_.dividirMinutos, u" min"_s,
					u"Sin dividir por tiempo"_s);
		campoNumero(f, u"Archivo nuevo al llegar a"_s, u"dividirMB"_s, 0, 100000, copia_.dividirMB, u" MB"_s,
					u"Sin dividir por tamaño"_s);
		campoTexto(f, u"Nombre de los archivos"_s, u"nombreArchivo"_s, copia_.nombreArchivo)
			->setToolTip(u"%CCYY año, %MM mes, %DD día, %hh hora, %mm minutos, %ss segundos"_s);
		campoSiNo(f, u"Al terminar, hacer además una copia en MP4 de cada MKV"_s, u"convertirAMp4"_s,
				  copia_.convertirAMp4);
		QFormLayout *rep = formulario(en, u"Repetición (los últimos segundos)"_s);
		campoNumero(rep, u"Cuánto se guarda"_s, u"repeticionSegundos"_s, 5, 600, copia_.repeticionSegundos,
					u" s"_s);
		campoNumero(rep, u"Memoria como máximo"_s, u"repeticionMB"_s, 64, 8192, copia_.repeticionMB, u" MB"_s);
		campoSiNo(rep, u"Ponerla en marcha sola al grabar o transmitir"_s, u"repeticionSola"_s,
				  copia_.repeticionSola);
		campoSiNo(rep, u"Agregar a la bóveda lo que se guarde"_s, u"repeticionABoveda"_s, copia_.repeticionABoveda);
		auto *nota = new QLabel(u"Para pausar, pulsa «Grabando» y elige «Pausar»."_s);
		nota->setProperty("tenue", true);
		f->addRow(nota);
		QFormLayout *c = formulario(en, u"Codificación"_s);
		campoSiNo(c, u"Modo simple (solo calidad)"_s, u"grabacionSimple"_s, copia_.grabacionSimple);
		if (copia_.grabacionSimple) {
			campoNumero(c, u"Calidad (menos es mejor)"_s, u"calidad"_s, 1, 51, copia_.calidad);
		} else {
			campoLista(c, u"Codificador"_s, u"codificadorGrabacion"_s, codificadores(),
					   copia_.codificadorGrabacion);
			const QString id = copia_.codificadorGrabacion.isEmpty() ? Motor::codificadorPredeterminado()
																	 : copia_.codificadorGrabacion;
			c->addRow(editorCodificador(id, {}, copia_.ajustesGrabacion));
			connect(cuerpo->findChild<QComboBox *>(u"codificadorGrabacion"_s), &QComboBox::currentIndexChanged,
					this, [this] {
						copia_.ajustesGrabacion = {};
						QMetaObject::invokeMethod(this, [this] { armarPaginas(); }, Qt::QueuedConnection);
					});
		}
		campoLista(c, u"Tasa de bits del audio"_s, u"audioKbpsGrabacion"_s, tasasAudio, copia_.audioKbpsGrabacion);
		connect(cuerpo->findChild<QCheckBox *>(u"grabacionSimple"_s), &QCheckBox::toggled, this, [this] {
			QMetaObject::invokeMethod(this, [this] { armarPaginas(); }, Qt::QueuedConnection);
		});
		cuerpo->setEnabled(!graba);
	} else if (seccion == u"video"_s) {
		QFormLayout *f = formulario(en);
		campoTamano(f, u"Resolución de base (lienzo)"_s, u"base"_s, copia_.baseAncho, copia_.baseAlto);
		campoTamano(f, u"Resolución de salida"_s, u"salida"_s, copia_.salidaAncho, copia_.salidaAlto);
		campoLista(f, u"Cuadros por segundo"_s, u"cuadros"_s,
				   {{u"24"_s, 24}, {u"25"_s, 25}, {u"30"_s, 30}, {u"50"_s, 50}, {u"60"_s, 60}}, copia_.cuadros);
		campoLista(f, u"Escalado"_s, u"escalado"_s,
				   {{u"Bilineal (rápido)"_s, u"bilinear"_s},
					{u"Bicúbico"_s, u"bicubic"_s},
					{u"Lanczos (nítido)"_s, u"lanczos"_s},
					{u"Área (para reducir)"_s, u"area"_s}},
				   copia_.escalado);
		campoLista(f, u"Formato de color"_s, u"formatoColor"_s,
				   {{u"NV12"_s, u"NV12"_s}, {u"I420"_s, u"I420"_s}, {u"I444"_s, u"I444"_s}, {u"P010"_s, u"P010"_s}},
				   copia_.formatoColor);
		campoLista(f, u"Espacio de color"_s, u"espacioColor"_s,
				   {{u"Rec. 709"_s, u"709"_s}, {u"Rec. 601"_s, u"601"_s}, {u"sRGB"_s, u"srgb"_s}},
				   copia_.espacioColor);
		campoLista(f, u"Rango de color"_s, u"rangoColor"_s,
				   {{u"Limitado"_s, u"partial"_s}, {u"Completo"_s, u"full"_s}}, copia_.rangoColor);
		cuerpo->setEnabled(!transmite && !graba);
	} else if (seccion == u"audio"_s) {
		QFormLayout *f = formulario(en, u"Mezcla"_s);
		campoLista(f, u"Frecuencia"_s, u"frecuencia"_s, {{u"44,1 kHz"_s, 44100}, {u"48 kHz"_s, 48000}},
				   copia_.frecuencia);
		Opciones canales;
		for (const char *c : {"mono", "estereo", "2.1", "4.0", "4.1", "5.1", "7.1"}) {
			const QString v = QString::fromLatin1(c);
			canales.append({v == u"mono"_s ? u"Mono"_s : v == u"estereo"_s ? u"Estéreo"_s : v, v});
		}
		campoLista(f, u"Canales"_s, u"canales"_s, canales, copia_.canales);
		QFormLayout *e = formulario(en, u"Escucha"_s);
		Opciones dispositivos{{u"Predeterminado"_s, u"default"_s}};
		for (const Motor::Camara &d : ventana_.dialogos.salidasDeAudio())
			dispositivos.append({d.nombre, d.id});
		campoLista(e, u"Audífonos"_s, u"escucha"_s, dispositivos, copia_.escucha);
		QFormLayout *m = formulario(en, u"Mesa de sonido"_s);
		Opciones salidas = dispositivos;
		salidas.prepend({u"Ninguna"_s, QString()});
		campoLista(m, u"Salida hacia la mesa"_s, u"salidaMesa"_s, salidas, copia_.salidaMesa);
		// Cuál de las entradas es la mesa se guarda en el proyecto, no en el perfil.
		auto *mesa = new QComboBox;
		mesa->setObjectName(u"entradaMesa"_s);
		mesa->addItem(u"Sin decir"_s, QString());
		for (const Entrada &x : ventana_.proyecto().entradas())
			if (x.contenido.tipo == TipoContenido::EntradaAudio)
				mesa->addItem(x.nombre, x.id.toString());
		mesa->setCurrentIndex(std::max(0, mesa->findData(mesa_.toString())));
		connect(mesa, &QComboBox::currentIndexChanged, this,
				[this, mesa] { mesa_ = QUuid::fromString(mesa->currentData().toString()); });
		m->addRow(u"Entrada que es la mesa"_s, mesa);
		campoNumero(m, u"Sin señal por debajo de"_s, u"umbralMesaDb"_s, -100, -20, copia_.umbralMesaDb, u" dB"_s);
		for (QWidget *w : {cuerpo->findChild<QWidget *>(u"frecuencia"_s), cuerpo->findChild<QWidget *>(u"canales"_s)})
			w->setEnabled(!transmite && !graba);
		paginaAmbiente(en);
	} else if (seccion == u"midi"_s) {
		paginaMidi(en);
	} else if (seccion == u"mando"_s) {
		en->addWidget(crearPaginaMando(ventana_, copia_.mando));
	} else if (seccion == u"actualizaciones"_s) {
		paginaActualizaciones(en);
	} else if (seccion == u"salidas"_s) {
		int numero = 0;
		for (const Salida &salida : ventana_.proyecto().salidas()) {
			const QUuid id = salida.id;
			const QString idTexto = id.toString(QUuid::WithoutBraces);
			const bool fija = id == Salidas::youtube || id == Salidas::sala;
			const QString n = QString::number(numero++);
			QFormLayout *f = formulario(en, salida.nombre);
			if (!fija) {
				auto *nombre = new QLineEdit(salida.nombre);
				nombre->setObjectName(u"nombreSalida"_s + n);
				connect(nombre, &QLineEdit::editingFinished, this, [this, id, nombre] {
					ventana_.renombrarSalida(id, nombre->text().trimmed());
				});
				f->addRow(u"Nombre"_s, nombre);
			}
			if (id != Salidas::youtube) {
				auto *monitor = Estilo::boton(u"Elegir monitor…"_s);
				monitor->setObjectName(u"monitorSalida"_s + n);
				connect(monitor, &QPushButton::clicked, this, [this, id, monitor] {
					QMenu menu(this);
					ventana_.salidaDe(id).llenarMenu(menu);
					menu.exec(monitor->mapToGlobal(QPoint(0, monitor->height())));
				});
				f->addRow(u"Pantalla"_s, monitor);
			}
			if (id == Salidas::sala)
				filasClickShare(f);
			campoRuta(
				f, u"Imagen del logo"_s, u"logo"_s + n, copia_.logos.value(idTexto).toString(),
				[this] {
					return ventana_.dialogos.abrirArchivo(this, u"Logo"_s,
														  filtroDeArchivos(TipoContenido::Imagen));
				},
				[this, idTexto](const QString &ruta) {
					// El logo se aplica al momento, como el resto de la sección.
					Configuracion c = ventana_.configuracion();
					c.logos[idTexto] = ruta;
					copia_.logos = c.logos;
					ventana_.aplicarConfiguracion(c, std::nullopt);
				});
			if (!fija) {
				Sesion &sesion = ventana_.sesion();
				auto *negro = Estilo::boton(u"Poner en negro"_s);
				negro->setObjectName(u"negroSalida"_s + n);
				negro->setCheckable(true);
				negro->setChecked(sesion.enNegro(id));
				connect(negro, &QPushButton::toggled, this,
						[this, id](bool poner) { ventana_.sesion().ponerNegro(id, poner); });
				auto *vaciar = Estilo::boton(u"Quitar lo que muestra"_s);
				vaciar->setObjectName(u"vaciarSalida"_s + n);
				connect(vaciar, &QPushButton::clicked, this, [this, id] { ventana_.sesion().vaciar(id); });
				f->addRow(negro);
				f->addRow(vaciar);
				auto *quitar = Estilo::boton(u"Quitar salida"_s);
				quitar->setObjectName(u"quitarSalida"_s + n);
				connect(quitar, &QPushButton::clicked, this, [this, id] {
					ventana_.quitarSalida(id);
					QMetaObject::invokeMethod(this, [this] { armarPaginas(); }, Qt::QueuedConnection);
				});
				f->addRow(quitar);
			}
		}
		auto *agregar = Estilo::boton(u"Agregar salida"_s, "claro");
		agregar->setObjectName(u"agregarSalida"_s);
		connect(agregar, &QPushButton::clicked, this, [this] {
			const QString nombre = ventana_.dialogos.texto(this, u"Nombre de la salida"_s, {}, false).trimmed();
			if (nombre.isEmpty())
				return;
			ventana_.agregarSalida(nombre);
			QMetaObject::invokeMethod(this, [this] { armarPaginas(); }, Qt::QueuedConnection);
		});
		paginaRetorno(en);
		en->addWidget(agregar, 0, Qt::AlignLeft);
	} else if (seccion == u"himnos"_s) {
		int numero = 0;
		for (const Salida &salida : ventana_.proyecto().salidas())
			estiloDeLetra(en, salida, QString::number(numero++));
	} else if (seccion == u"transiciones"_s) {
		int numero = 0;
		for (const Salida &salida : ventana_.proyecto().salidas()) {
			const QString id = salida.id.toString(QUuid::WithoutBraces);
			const QString n = QString::number(numero++);
			const QJsonObject puesta = copia_.transiciones.value(id).toObject();
			QFormLayout *f = formulario(en, salida.nombre);
			auto *tipo = lista(u"tipo"_s + n,
							   {{u"Fundido"_s, u"fade_transition"_s},
								{u"Corte"_s, u"cut_transition"_s},
								{u"Deslizar"_s, u"slide_transition"_s},
								{u"Barrido"_s, u"swipe_transition"_s},
								{u"Fundido a color"_s, u"fade_to_color_transition"_s}},
							   puesta.value(u"tipo"_s).toString(u"fade_transition"_s));
			auto *ms = new QSpinBox;
			ms->setObjectName(u"ms"_s + n);
			ms->setRange(50, 10000);
			ms->setSingleStep(100);
			ms->setSuffix(u" ms"_s);
			ms->setValue(puesta.value(u"ms"_s).toInt(Motor::duracionPredeterminadaMs));
			const auto poner = [this, id, tipo, ms] {
				copia_.transiciones[id] =
					QJsonObject{{u"tipo"_s, tipo->currentData().toString()}, {u"ms"_s, ms->value()}};
			};
			connect(tipo, &QComboBox::currentIndexChanged, this, poner);
			connect(ms, &QSpinBox::valueChanged, this, poner);
			f->addRow(u"Transición"_s, tipo);
			f->addRow(u"Duración"_s, ms);
		}
	}
	return cuerpo;
}

void PantallaConfiguracion::estiloDeLetra(QVBoxLayout *en, const Salida &salida, const QString &n)
{
	const QString id = salida.id.toString(QUuid::WithoutBraces);
	QFormLayout *f = formulario(en, salida.nombre);
	const auto e = std::make_shared<EstiloLetra>(EstiloLetra::deJson(
		copia_.letras.value(id).toObject(), EstiloLetra::deFabrica(salida.id == Salidas::youtube)));
	auto *vista = new QLabel;
	vista->setObjectName(u"vistaLetra"_s + n);
	vista->setFixedSize(384, 216);
	const auto ver = [e, vista] {
		// Un gris detrás, como una cámara, para que la franja se note.
		QImage fondo(384, 216, QImage::Format_ARGB32_Premultiplied);
		fondo.fill(QColor(0x70, 0x70, 0x70));
		QPainter p(&fondo);
		const Letra muestra{u"Primera línea de una estrofa de muestra,\nsegunda línea de la muestra."_s,
							u"Himno 1 · 1 de 6"_s};
		p.drawImage(0, 0, pintarLetra(*e, muestra, fondo.size()));
		p.end();
		vista->setPixmap(QPixmap::fromImage(fondo));
	};
	const auto cambiado = [this, id, e, ver] {
		copia_.letras[id] = e->aJson();
		ver();
	};
	const auto opciones = [&](const QString &rotulo, const QString &nombre, const Opciones &o, const QString &actual,
							  std::function<void(const QString &)> poner) {
		QComboBox *c = lista(nombre + n, o, actual);
		connect(c, &QComboBox::currentIndexChanged, this, [c, poner, cambiado] {
			poner(c->currentData().toString());
			cambiado();
		});
		f->addRow(rotulo, c);
	};
	const auto cifra = [&](const QString &rotulo, const QString &nombre, int minimo, int maximo, int *destino,
						   const QString &sufijo) {
		auto *s = new QSpinBox;
		s->setObjectName(nombre + n);
		s->setRange(minimo, maximo);
		s->setSuffix(sufijo);
		s->setValue(*destino);
		connect(s, &QSpinBox::valueChanged, this, [destino, e, cambiado](int v) {
			*destino = v;
			cambiado();
		});
		f->addRow(rotulo, s);
	};
	const auto casilla = [&](const QString &rotulo, const QString &nombre, bool *destino) {
		auto *c = new QCheckBox(rotulo);
		c->setObjectName(nombre + n);
		c->setChecked(*destino);
		connect(c, &QCheckBox::toggled, this, [destino, e, cambiado](bool v) {
			*destino = v;
			cambiado();
		});
		f->addRow(c);
	};
	const auto tono = [&](const QString &rotulo, const QString &nombre, QString *destino) {
		auto *b = Estilo::boton(*destino);
		b->setObjectName(nombre + n);
		connect(b, &QPushButton::clicked, this, [this, b, destino, e, cambiado] {
			const QColor color = ventana_.dialogos.color(this, u"Color"_s, QColor(*destino));
			if (!color.isValid())
				return;
			*destino = color.name();
			b->setText(*destino);
			cambiado();
		});
		f->addRow(rotulo, b);
	};

	f->addRow(vista);
	opciones(u"Forma"_s, u"formaLetra"_s,
			 {{u"Pantalla completa"_s, u"pantalla"_s}, {u"Franja inferior"_s, u"franja"_s}},
			 e->franja ? u"franja"_s : u"pantalla"_s, [e](const QString &v) { e->franja = v == u"franja"_s; });
	auto *fuente = new QFontComboBox;
	fuente->setObjectName(u"fuenteLetra"_s + n);
	fuente->setCurrentFont(QFont(e->fuente));
	connect(fuente, &QFontComboBox::currentFontChanged, this, [e, cambiado](const QFont &letra) {
		e->fuente = letra.family();
		cambiado();
	});
	f->addRow(u"Letra"_s, fuente);
	cifra(u"Tamaño"_s, u"tamanoLetra"_s, 30, 200, &e->tamano, u" px"_s);
	casilla(u"Negrita"_s, u"negritaLetra"_s, &e->negrita);
	tono(u"Color"_s, u"colorLetra"_s, &e->color);
	cifra(u"Contorno"_s, u"contornoLetra"_s, 0, 12, &e->contorno, u" px"_s);
	casilla(u"Sombra"_s, u"sombraLetra"_s, &e->sombra);
	opciones(u"Posición"_s, u"posicionLetra"_s,
			 {{u"Arriba"_s, u"arriba"_s}, {u"Centro"_s, u"centro"_s}, {u"Abajo"_s, u"abajo"_s}}, e->posicion,
			 [e](const QString &v) { e->posicion = v; });
	cifra(u"Márgenes"_s, u"margenLetra"_s, 0, 400, &e->margen, u" px"_s);
	opciones(u"Fondo (pantalla completa)"_s, u"fondoLetra"_s,
			 {{u"Color"_s, u"color"_s}, {u"Imagen"_s, u"imagen"_s}, {u"Video en bucle, sin sonido"_s, u"video"_s}},
			 e->fondo, [e](const QString &v) { e->fondo = v; });
	tono(u"Color del fondo o de la franja"_s, u"colorFondoLetra"_s, &e->colorFondo);
	campoRuta(
		f, u"Imagen o video de fondo"_s, u"archivoFondoLetra"_s + n, e->archivoFondo,
		[this, e] {
			return ventana_.dialogos.abrirArchivo(
				this, u"Fondo de la letra"_s,
				filtroDeArchivos(e->fondo == u"video"_s ? TipoContenido::Video : TipoContenido::Imagen));
		},
		[e, cambiado](const QString &ruta) {
			e->archivoFondo = ruta;
			cambiado();
		});
	cifra(u"Opacidad de la franja"_s, u"opacidadLetra"_s, 0, 100, &e->opacidad, u" %"_s);
	casilla(u"Mostrar número de himno o cita"_s, u"referenciaLetra"_s, &e->referencia);
	ver();
}

void PantallaConfiguracion::menuPerfil()
{
	auto *menu = new QMenu(this);
	menu->setObjectName(u"menuPerfil"_s);
	connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
	Perfiles &perfiles = ventana_.perfiles();
	const auto accion = [this, menu](const QString &nombre, std::function<void()> hacer) {
		QAction *a = menu->addAction(nombre);
		connect(a, &QAction::triggered, this, std::move(hacer), Qt::QueuedConnection);
		return a;
	};
	for (const QString &nombre : perfiles.nombres()) {
		QAction *a = accion(nombre, [this, nombre] {
			error_->setText(ventana_.cambiarPerfil(nombre));
			recargar();
		});
		a->setCheckable(true);
		a->setChecked(nombre == perfiles.activo());
	}
	menu->addSeparator();
	const auto crear = [this](const Configuracion &base) {
		const QString nombre = ventana_.dialogos.texto(this, u"Nombre del perfil"_s, {}, false).trimmed();
		if (nombre.isEmpty())
			return;
		error_->setText(ventana_.crearPerfil(nombre, base));
		recargar();
	};
	accion(u"Nuevo…"_s, [crear] { crear({}); });
	accion(u"Duplicar…"_s, [this, crear] { crear(ventana_.configuracion()); });
	accion(u"Quitar este perfil"_s, [this] {
		if (!ventana_.dialogos.confirmar(this, u"Quitar perfil"_s,
										 u"¿Quitar el perfil «%1» y su clave?"_s.arg(ventana_.perfiles().activo()),
										 u"Quitar"_s))
			return;
		error_->setText(ventana_.quitarPerfil());
		recargar();
	});
	menu->addSeparator();
	accion(u"Exportar…"_s, [this] {
		const QString ruta = ventana_.dialogos.guardarArchivo(
			this, u"Exportar perfil"_s, ventana_.perfiles().activo() + u".json"_s, u"Perfil (*.json)"_s);
		if (!ruta.isEmpty())
			error_->setText(ventana_.perfiles().exportar(ruta));
	});
	accion(u"Importar…"_s, [this] {
		const QString ruta = ventana_.dialogos.abrirArchivo(this, u"Importar perfil"_s, u"Perfil (*.json)"_s);
		if (ruta.isEmpty())
			return;
		error_->setText(ventana_.importarPerfil(ruta));
		recargar();
	});
	menu->popup(perfil_->mapToGlobal(QPoint(0, perfil_->height())));
}

void PantallaConfiguracion::paginaAmbiente(QVBoxLayout *en)
{
	QFormLayout *f = formulario(en, u"Micrófono ambiente"_s);
	auto *cual = new QComboBox;
	cual->setObjectName(u"entradaAmbiente"_s);
	cual->addItem(u"Ninguno"_s, QString());
	for (const Entrada &x : ventana_.proyecto().entradas())
		if (x.contenido.tipo == TipoContenido::EntradaAudio)
			cual->addItem(x.nombre, x.id.toString());
	cual->setCurrentIndex(std::max(0, cual->findData(entradaAmbiente_.toString())));
	connect(cual, &QComboBox::currentIndexChanged, this,
			[this, cual] { entradaAmbiente_ = QUuid::fromString(cual->currentData().toString()); });
	f->addRow(u"Entrada"_s, cual);
	auto *automatico = new QCheckBox(u"Subir solo mientras hay un himno puesto"_s);
	automatico->setObjectName(u"ambienteAutomatico"_s);
	automatico->setChecked(ambiente_.automatico);
	connect(automatico, &QCheckBox::toggled, this, [this](bool v) {
		ambiente_.automatico = v;
		copia_.ambiente = ambiente_.aJson();
	});
	f->addRow(automatico);
	const auto numero = [this, f](const QString &rotulo, const QString &nombre, int minimo, int maximo, int paso,
								  int &destino, const QString &sufijo, const QString &menor) {
		auto *n = new QSpinBox;
		n->setObjectName(nombre);
		n->setRange(minimo, maximo);
		n->setSingleStep(paso);
		n->setSuffix(sufijo);
		n->setSpecialValueText(menor);
		n->setValue(destino);
		connect(n, &QSpinBox::valueChanged, this, [this, &destino](int v) {
			destino = v;
			copia_.ambiente = ambiente_.aJson();
		});
		f->addRow(rotulo, n);
	};
	numero(u"Nivel durante el himno"_s, u"ambienteHimno"_s, silencioDeAmbienteDb, 0, 1, ambiente_.himnoDb, u" dB"_s,
		   u"Silencio"_s);
	numero(u"Nivel en reposo"_s, u"ambienteReposo"_s, silencioDeAmbienteDb, 0, 1, ambiente_.reposoDb, u" dB"_s,
		   u"Silencio"_s);
	numero(u"Tarda en subir"_s, u"ambienteSubida"_s, 0, 10000, 100, ambiente_.subidaMs, u" ms"_s, {});
	numero(u"Tarda en bajar"_s, u"ambienteBajada"_s, 0, 10000, 100, ambiente_.bajadaMs, u" ms"_s, {});
	numero(u"Espera antes de bajar"_s, u"ambienteRetraso"_s, 0, 30000, 100, ambiente_.retrasoBajadaMs, u" ms"_s, {});
	auto *nota = new QLabel(u"No debe ser la mesa ni ir también en la mezcla que vuelve por USB: sonaría dos veces. "
							u"Si mueves su volumen, mandas tú hasta el siguiente himno."_s);
	nota->setProperty("tenue", true);
	nota->setWordWrap(true);
	f->addRow(nota);
}

void PantallaConfiguracion::paginaMidi(QVBoxLayout *en)
{
	auto *aparatos = new QLabel;
	aparatos->setObjectName(u"aparatosMidi"_s);
	const QStringList hay = ventana_.aparatosMidi();
	aparatos->setText(hay.isEmpty() ? u"No hay ningún aparato MIDI conectado. Se detecta solo al enchufarlo."_s
									: u"Conectado: "_s + hay.join(u", "_s));
	auto *mirar = new QTimer(aparatos);
	connect(mirar, &QTimer::timeout, aparatos, [this, aparatos] {
		const QStringList ahora = ventana_.aparatosMidi();
		aparatos->setText(ahora.isEmpty() ? u"No hay ningún aparato MIDI conectado. Se detecta solo al enchufarlo."_s
										  : u"Conectado: "_s + ahora.join(u", "_s));
	});
	mirar->start(1000);
	en->addWidget(aparatos);

	QList<AccionTeclado> acciones{{u"volumen:general"_s, u"Volumen de la transmisión"_s},
								  {u"volumen:mesa"_s, u"Volumen de la mesa"_s},
								  {u"volumen:ambiente"_s, u"Volumen del micrófono ambiente"_s}};
	for (int n = 1; n <= Atajos::entradas; ++n)
		acciones.append({u"volumen:entrada:%1"_s.arg(n), u"Volumen de la entrada %1"_s.arg(n)});
	acciones += accionesDeTeclado();
	filasMidi_.clear();
	for (const AccionTeclado &a : std::as_const(acciones)) {
		auto *fila = new QWidget;
		fila->setObjectName(u"midi_"_s + a.id);
		auto *h = new QHBoxLayout(fila);
		h->setContentsMargins(0, 0, 0, 0);
		h->addWidget(new QLabel(a.nombre), 1);
		auto *puesto = new QLabel;
		puesto->setProperty("tenue", true);
		h->addWidget(puesto);
		filasMidi_.insert(a.id, puesto);
		auto *aprender = Estilo::boton(u"Aprender"_s);
		aprender->setObjectName(u"aprender"_s);
		connect(aprender, &QPushButton::clicked, this, [this, id = a.id] {
			llenarMidi();
			filasMidi_[id]->setText(esVolumenMidi(id) ? u"Mueve un control…"_s : u"Toca una tecla o un botón…"_s);
			ventana_.aprenderMidi([this, id](const MensajeMidi &m) {
				llenarMidi();
				if (esVolumenMidi(id) && m.tipo != MensajeMidi::Tipo::Mando) {
					filasMidi_[id]->setText(u"Para un volumen hace falta un control deslizante o giratorio."_s);
					return;
				}
				asignarMidi(copia_.midi, m.clave(), id);
				llenarMidi();
			});
		});
		h->addWidget(aprender);
		auto *quitar = Estilo::boton(u"Quitar"_s);
		quitar->setObjectName(u"quitarMidi"_s);
		connect(quitar, &QPushButton::clicked, this, [this, id = a.id] {
			ventana_.aprenderMidi({});
			quitarMidi(copia_.midi, id);
			llenarMidi();
		});
		h->addWidget(quitar);
		en->addWidget(fila);
	}
	llenarMidi();
}

void PantallaConfiguracion::llenarMidi()
{
	for (auto it = filasMidi_.constBegin(); it != filasMidi_.constEnd(); ++it) {
		const QString clave = claveMidiDe(copia_.midi, it.key());
		it.value()->setText(clave.isEmpty() ? u"Sin asignar"_s : nombreDeClaveMidi(clave));
	}
}

void PantallaConfiguracion::paginaActualizaciones(QVBoxLayout *en)
{
	QFormLayout *f = formulario(en);
	auto *direccion = campoTexto(f, u"Dónde buscar"_s, u"direccionVersiones"_s, copia_.actualizaciones);
	direccion->setPlaceholderText(u"Vacío: no se consulta nada. https://…/version.json"_s);
	auto *estado = new QLabel;
	estado->setObjectName(u"estadoVersion"_s);
	estado->setWordWrap(true);
	f->addRow(estado);
	auto *fila = new QWidget;
	auto *h = new QHBoxLayout(fila);
	h->setContentsMargins(0, 0, 0, 0);
	const auto boton = [h](const QString &texto, const QString &nombre) {
		auto *b = Estilo::boton(texto);
		b->setObjectName(nombre);
		h->addWidget(b);
		return b;
	};
	auto *buscar = boton(u"Buscar ahora"_s, u"buscarVersion"_s);
	auto *descargar = boton(u"Descargar"_s, u"descargarVersion"_s);
	auto *volver = boton(u"Volver a la versión anterior"_s, u"volverVersion"_s);
	auto *cancelar = boton(u"No instalar"_s, u"cancelarVersion"_s);
	h->addStretch();
	f->addRow(fila);

	const auto poner = [this, estado, buscar, descargar, volver, cancelar] {
		Actualizador &a = ventana_.actualizador();
		const bool libre = !ventana_.motor().ocupado();
		const QString anterior = a.anterior();
		estado->setText(a.texto() + (libre ? QString() : u" (No se actualiza mientras se transmite o se graba.)"_s));
		buscar->setEnabled(libre && !copia_.actualizaciones.trimmed().isEmpty());
		descargar->setVisible(a.estado() == Actualizador::Estado::Disponible);
		descargar->setEnabled(libre);
		volver->setVisible(!anterior.isEmpty());
		volver->setEnabled(libre);
		volver->setText(u"Volver a la versión %1"_s.arg(anterior));
		cancelar->setVisible(!a.pendiente().isEmpty());
	};
	connect(buscar, &QPushButton::clicked, this, [this, poner] {
		ventana_.actualizador().ponerDireccion(copia_.actualizaciones);
		ventana_.actualizador().buscar();
		poner();
	});
	connect(descargar, &QPushButton::clicked, this, [this, poner] {
		ventana_.actualizador().descargar();
		poner();
	});
	connect(volver, &QPushButton::clicked, this, [this, poner, estado] {
		const QString motivo = ventana_.actualizador().volverAAnterior();
		poner();
		if (!motivo.isEmpty())
			estado->setText(motivo);
	});
	connect(cancelar, &QPushButton::clicked, this, [this, poner] {
		ventana_.actualizador().cancelarPendiente();
		poner();
	});
	auto *mirar = new QTimer(estado);
	connect(mirar, &QTimer::timeout, estado, poner);
	mirar->start(300);
	poner();
}

// La sala en una ventana, para que ClickShare la comparta.
void PantallaConfiguracion::filasClickShare(QFormLayout *f)
{
	auto *ventana = new QCheckBox(u"En una ventana, para ClickShare"_s);
	ventana->setObjectName(u"salaVentana"_s);
	ventana->setChecked(ventana_.sala().monitorRecordado() == SalidaSala::enVentana);
	connect(ventana, &QCheckBox::toggled, this, [this](bool poner) {
		SalidaSala &sala = ventana_.sala();
		if (poner) {
			sala.abrirEn(SalidaSala::enVentana, false);
		} else {
			sala.cerrar();
			sala.recordar({});
		}
	});
	f->addRow(ventana);
	auto *fila = new QHBoxLayout;
	auto *frente = Estilo::boton(u"Traer al frente"_s, "", u"Para elegirla en ClickShare"_s);
	frente->setObjectName(u"salaTraer"_s);
	connect(frente, &QPushButton::clicked, this, [this] { ventana_.sala().traerAlFrente(); });
	auto *ayuda = Estilo::boton(u"Cómo usarla con ClickShare…"_s);
	ayuda->setObjectName(u"ayudaClickShare"_s);
	connect(ayuda, &QPushButton::clicked, this, [this] {
		if (ventana_.sala().alAyuda)
			ventana_.sala().alAyuda();
	});
	fila->addWidget(frente);
	fila->addWidget(ayuda);
	fila->addStretch();
	f->addRow(fila);
}

void PantallaConfiguracion::paginaRetorno(QVBoxLayout *en)
{
	QFormLayout *f = formulario(en, u"Retorno (pantalla del escenario)"_s);
	auto *activo = new QCheckBox(u"Usar el retorno: enseña lo de la Sala, o algo distinto cuando se le pida"_s);
	activo->setObjectName(u"retornoActivo"_s);
	activo->setChecked(ventana_.retornoActivo());
	connect(activo, &QCheckBox::toggled, this, [this](bool v) { ventana_.ponerRetorno(v); });
	f->addRow(activo);
	auto *pantalla = Estilo::boton(u"Elegir pantalla…"_s);
	pantalla->setObjectName(u"monitorRetorno"_s);
	connect(pantalla, &QPushButton::clicked, this, [this, pantalla] {
		QMenu menu(this);
		ventana_.retorno().llenarMenu(menu);
		menu.exec(pantalla->mapToGlobal(QPoint(0, pantalla->height())));
	});
	f->addRow(u"Pantalla"_s, pantalla);
	auto *patente = new QCheckBox(u"Mostrar también ahí el aviso de patente"_s);
	patente->setObjectName(u"retornoPatente"_s);
	patente->setChecked(ventana_.patenteEnRetorno());
	connect(patente, &QCheckBox::toggled, this, [this](bool v) { ventana_.ponerPatenteEnRetorno(v); });
	f->addRow(patente);
	auto *nota = new QLabel(u"El retorno nunca tiene sonido propio: un video que solo esté ahí se ve sin sonido."_s);
	nota->setWordWrap(true);
	nota->setProperty("tenue", true);
	f->addRow(nota);
}
