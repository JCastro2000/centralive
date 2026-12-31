#include "culto_dialogos.h"

#include "estilo.h"
#include "teclado.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;

namespace {

QDialog *ventanaDe(QWidget *parent, const char16_t *nombre, const QString &titulo, int ancho, int alto)
{
	auto *d = new QDialog(parent);
	d->setObjectName(QString::fromUtf16(nombre));
	d->setWindowTitle(titulo);
	d->setAttribute(Qt::WA_DeleteOnClose);
	d->resize(ancho, alto);
	return d;
}

QPushButton *boton(const QString &texto, const QString &nombre, const char *clase = "")
{
	QPushButton *b = Estilo::boton(texto, clase);
	b->setObjectName(nombre);
	return b;
}

QPushButton *abajo(QDialog *d, QVBoxLayout *en, const QString &texto, const QString &nombre)
{
	auto *fila = new QHBoxLayout;
	QPushButton *cancelar = boton(u"Cancelar"_s, u"cancelar"_s);
	QPushButton *aceptar = boton(texto, nombre, "claro");
	fila->addStretch();
	fila->addWidget(cancelar);
	fila->addWidget(aceptar);
	en->addLayout(fila);
	QObject::connect(cancelar, &QPushButton::clicked, d, &QDialog::close);
	return aceptar;
}

// La foto, ajustada al hueco, con la línea elegida recuadrada.
class Foto : public QWidget {
public:
	explicit Foto(const QImage &imagen) : imagen_(imagen)
	{
		setObjectName(u"foto"_s);
		setMinimumSize(280, 280);
	}
	void marcar(const QRectF &caja)
	{
		caja_ = caja;
		update();
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		const QSize medida = imagen_.size().scaled(size(), Qt::KeepAspectRatio);
		const QRect sitio(QPoint((width() - medida.width()) / 2, (height() - medida.height()) / 2), medida);
		p.setRenderHint(QPainter::SmoothPixmapTransform);
		p.drawImage(sitio, imagen_);
		if (caja_.isEmpty())
			return;
		const double escala = double(medida.width()) / imagen_.width();
		p.setPen(QPen(Estilo::previo, 3));
		p.drawRect(QRectF(sitio.x() + caja_.x() * escala, sitio.y() + caja_.y() * escala, caja_.width() * escala,
						  caja_.height() * escala)
					   .adjusted(-4, -4, 4, 4));
	}

private:
	const QImage imagen_;
	QRectF caja_;
};

// Avisa al pasar por una fila qué trozo de la foto es.
class Fila : public QFrame {
public:
	std::function<void()> alMirar;

protected:
	void enterEvent(QEnterEvent *) override
	{
		if (alMirar)
			alMirar();
	}
	void mousePressEvent(QMouseEvent *) override
	{
		if (alMirar)
			alMirar();
	}
};

QString nombreDe(const Proyecto &proyecto, const QUuid &id)
{
	const Entrada *e = proyecto.buscar(id);
	return e ? u"«%1»"_s.arg(e->nombre) : u"una entrada que ya no está"_s;
}

} // namespace

QString nombreDeDestino(DestinoCulto destino)
{
	switch (destino) {
	case DestinoCulto::Habitual: return u"Lo habitual"_s;
	case DestinoCulto::YouTube: return u"YouTube"_s;
	case DestinoCulto::Sala: return u"Sala"_s;
	case DestinoCulto::Ambas: return u"YouTube y Sala"_s;
	case DestinoCulto::Pantalla: return u"Pantalla principal"_s;
	}
	return {};
}

QString describirPaso(const Paso &p, const Proyecto &proyecto, const Culto &culto)
{
	const QString que = p.rol == Rol::General ? u"la cámara general"_s
						: p.rol == Rol::Ptz   ? u"la cámara PTZ"_s
											  : nombreDe(proyecto, p.entrada);
	const QString donde =
		p.destino == DestinoCulto::Habitual ? QString() : u" en "_s + nombreDeDestino(p.destino);
	switch (p.tipo) {
	case TipoPaso::Lanzar:
		return u"Lanzar "_s + que + donde + (p.corte ? u" (corte)"_s : QString());
	case TipoPaso::Himno:
		return (p.numero ? u"Mostrar la letra del himno %1"_s.arg(p.numero) : u"Mostrar la letra del himno"_s) + donde;
	case TipoPaso::Versiculo: return u"Mostrar %1"_s.arg(p.texto) + donde;
	case TipoPaso::QuitarLetra: return u"Quitar la letra"_s;
	case TipoPaso::RetornoPrevio: return u"Enviar el Previo al retorno"_s;
	case TipoPaso::RetornoIgual: return u"Retorno igual a la Sala"_s;
	case TipoPaso::RetornoNegro: return p.activar ? u"Retorno a negro"_s : u"Quitar el negro del retorno"_s;
	case TipoPaso::Patente: return p.activar ? u"Mostrar la patente escrita"_s : u"Quitar el aviso de patente"_s;
	case TipoPaso::Video:
		return (p.activar ? u"Reproducir "_s : u"Pausar "_s) +
			   (p.entrada.isNull() ? u"el video que está al aire"_s : que);
	case TipoPaso::Volumen:
		return u"Volumen de %1 al %2 %"_s.arg(p.entrada.isNull() ? u"la transmisión"_s : que).arg(p.volumen);
	case TipoPaso::Silencio:
		return (p.activar ? u"Silenciar "_s : u"Activar el sonido de "_s) +
			   (p.entrada.isNull() ? u"la transmisión"_s : que);
	case TipoPaso::Negro: return (p.activar ? u"Poner a negro"_s : u"Quitar el negro"_s) + donde;
	case TipoPaso::Logo: return (p.activar ? u"Poner el logo"_s : u"Quitar el logo"_s) + donde;
	case TipoPaso::Grabar: return p.activar ? u"Empezar a grabar"_s : u"Detener la grabación"_s;
	case TipoPaso::Ptz: return u"Mover la PTZ a «%1»"_s.arg(p.texto);
	case TipoPaso::Esperar: return u"Esperar %1 s"_s.arg(p.ms / 1000.0);
	case TipoPaso::EsperarCamara: return u"Esperar a que la cámara llegue"_s;
	case TipoPaso::Alternar: return u"Alternar cámara general y PTZ"_s;
	case TipoPaso::Seguimiento: return p.activar ? u"Reanudar el seguimiento"_s : u"Pausar el seguimiento"_s;
	case TipoPaso::Automatizacion: {
		const Automatizacion *a = culto.automatizacion(p.automatizacion);
		return u"Ejecutar "_s + (a ? u"«%1»"_s.arg(a->nombre) : u"una automatización que ya no está"_s);
	}
	}
	return {};
}

QDialog *revisarPrograma(QWidget *parent, const QImage &imagen, const QList<Propuesta> &propuestas,
						 const TituloDeHimno &titulo, std::function<void(const QList<Propuesta> &)> aceptar)
{
	QDialog *d = ventanaDe(parent, u"revisarPrograma", u"Revisar antes de agregar"_s,
						   imagen.isNull() ? 560 : 980, 620);
	auto *todo = new QVBoxLayout(d);
	auto *explicacion = new QLabel(u"La lectura puede equivocarse. Corrige, desmarca lo que sobre y agrega. "
								   "Lo marcado en amarillo hay que mirarlo."_s);
	explicacion->setWordWrap(true);
	todo->addWidget(explicacion);
	auto *fila = new QHBoxLayout;
	todo->addLayout(fila, 1);
	Foto *foto = nullptr;
	if (!imagen.isNull()) {
		foto = new Foto(imagen);
		fila->addWidget(foto, 1);
	}
	auto *zona = new QScrollArea;
	zona->setWidgetResizable(true);
	auto *cuerpo = new QWidget;
	auto *lineas = new QVBoxLayout(cuerpo);
	lineas->setSpacing(4);
	zona->setWidget(cuerpo);
	fila->addWidget(zona, 1);

	struct Linea {
		QCheckBox *incluir;
		QLineEdit *texto;
		Propuesta propuesta;
	};
	auto filas = std::make_shared<QList<Linea>>();
	for (const Propuesta &p : propuestas) {
		const int n = int(filas->size());
		auto *marco = new Fila;
		auto *en = new QVBoxLayout(marco);
		en->setContentsMargins(4, 2, 4, 2);
		en->setSpacing(1);
		auto *arriba = new QHBoxLayout;
		auto *incluir = new QCheckBox;
		incluir->setObjectName(u"incluir:%1"_s.arg(n));
		incluir->setChecked(p.incluir);
		auto *texto = new QLineEdit(p.texto);
		texto->setObjectName(u"linea:%1"_s.arg(n));
		arriba->addWidget(incluir);
		arriba->addWidget(texto, 1);
		en->addLayout(arriba);
		auto *nota = new QLabel;
		nota->setObjectName(u"nota:%1"_s.arg(n));
		nota->setTextFormat(Qt::PlainText);
		nota->setWordWrap(true);
		en->addWidget(nota);
		const auto explicar = [nota, titulo](const Propuesta &q) {
			QStringList partes;
			if (q.tipo == TipoPunto::Himno) {
				const QString suyo = titulo ? titulo(q.himno) : QString();
				partes.append(suyo.isEmpty() ? u"No está en el himnario"_s : u"%1. %2"_s.arg(q.himno).arg(suyo));
			} else {
				partes.append(q.tipo == TipoPunto::Lectura ? u"Lectura"_s : u"Parte sin contenido"_s);
			}
			if (!q.duda.isEmpty())
				partes.append(u"MIRA: "_s + q.duda);
			if (q.leido != q.texto && !q.leido.isEmpty())
				partes.append(u"Se leyó: "_s + q.leido);
			nota->setText(partes.join(u" · "_s));
			const bool duda = !q.duda.isEmpty() || (q.tipo == TipoPunto::Himno && titulo && titulo(q.himno).isEmpty());
			nota->setStyleSheet(duda ? u"color: #ffb454;"_s : u"color: #9a9da5;"_s);
			nota->setProperty("duda", duda);
		};
		explicar(p);
		if (foto) {
			marco->alMirar = [foto, caja = p.caja] { foto->marcar(caja); };
			QObject::connect(texto, &QLineEdit::cursorPositionChanged, d, [foto, caja = p.caja] { foto->marcar(caja); });
		}
		QObject::connect(texto, &QLineEdit::textEdited, d, [explicar, incluir, leido = p.leido](const QString &t) {
			Propuesta q = puntoDeTexto(t);
			q.leido = leido;
			explicar(q);
			incluir->setChecked(!t.trimmed().isEmpty());
		});
		lineas->addWidget(marco);
		filas->append({incluir, texto, p});
	}
	lineas->addStretch();

	QPushButton *agregar = abajo(d, todo, u"Agregar al orden"_s, u"agregarLeido"_s);
	QObject::connect(agregar, &QPushButton::clicked, d, [d, filas, aceptar = std::move(aceptar)] {
		QList<Propuesta> elegidas;
		for (const Linea &l : std::as_const(*filas)) {
			if (!l.incluir->isChecked() || l.texto->text().trimmed().isEmpty())
				continue;
			// Lo que no se ha tocado queda como se entendió.
			elegidas.append(l.texto->text() == l.propuesta.texto ? l.propuesta : puntoDeTexto(l.texto->text()));
		}
		d->close();
		aceptar(elegidas);
	});
	d->show();
	return d;
}

QDialog *pegarPrograma(QWidget *parent, std::function<void(const QString &)> leer)
{
	QDialog *d = ventanaDe(parent, u"pegarPrograma", u"Programa en texto"_s, 460, 420);
	auto *en = new QVBoxLayout(d);
	en->addWidget(new QLabel(u"Escribe o pega el programa, una parte por línea."_s));
	auto *texto = new QPlainTextEdit;
	texto->setObjectName(u"textoPrograma"_s);
	en->addWidget(texto, 1);
	QPushButton *seguir = abajo(d, en, u"Revisar"_s, u"leerTexto"_s);
	QObject::connect(seguir, &QPushButton::clicked, d, [d, texto, leer = std::move(leer)] {
		const QString t = texto->toPlainText();
		if (t.trimmed().isEmpty())
			return;
		d->close();
		leer(t);
	});
	d->show();
	return d;
}

QDialog *asignarRoles(QWidget *parent, const Proyecto &proyecto, const QUuid &principal,
					  std::function<void(const QUuid &, const QUuid &, const QUuid &)> guardar)
{
	QDialog *d = ventanaDe(parent, u"roles", u"Roles"_s, 440, 220);
	auto *en = new QVBoxLayout(d);
	auto *explicacion = new QLabel(u"Las automatizaciones usan estos roles: si cambia el equipo, se reasignan aquí."_s);
	explicacion->setWordWrap(true);
	en->addWidget(explicacion);
	auto *forma = new QFormLayout;
	const auto entradas = [&](const QString &nombre, const QUuid &puesta) {
		auto *c = new QComboBox;
		c->setObjectName(nombre);
		c->addItem(u"Sin asignar"_s, QUuid());
		for (const Entrada &e : proyecto.entradas())
			if (!soloAudio(e.contenido) && e.contenido.tipo != TipoContenido::Composicion) {
				c->addItem(e.nombre, e.id);
				if (e.id == puesta)
					c->setCurrentIndex(c->count() - 1);
			}
		return c;
	};
	QComboBox *general = entradas(u"rolGeneral"_s, proyecto.camaraGeneral());
	QComboBox *ptz = entradas(u"rolPtz"_s, proyecto.camaraPtz());
	auto *pantalla = new QComboBox;
	pantalla->setObjectName(u"rolPantalla"_s);
	for (const Salida &s : proyecto.salidas())
		if (s.id != Salidas::youtube) {
			pantalla->addItem(s.nombre, s.id);
			if (s.id == principal)
				pantalla->setCurrentIndex(pantalla->count() - 1);
		}
	forma->addRow(u"Cámara general"_s, general);
	forma->addRow(u"Cámara PTZ"_s, ptz);
	forma->addRow(u"Pantalla principal"_s, pantalla);
	en->addLayout(forma);
	en->addStretch();
	QPushButton *aceptar = abajo(d, en, u"Guardar"_s, u"guardarRoles"_s);
	QObject::connect(aceptar, &QPushButton::clicked, d,
					 [d, general, ptz, pantalla, guardar = std::move(guardar)] {
						 const QUuid g = general->currentData().toUuid(), c = ptz->currentData().toUuid(),
									 s = pantalla->currentData().toUuid();
						 d->close();
						 guardar(c, g, s);
					 });
	d->show();
	return d;
}

namespace {

// Los pasos que se pueden agregar. La transmisión no está, a propósito.
const std::pair<const char *, TipoPaso> tiposDePaso[] = {
	{"Lanzar una cámara o entrada", TipoPaso::Lanzar},
	{"Mostrar la letra de un himno", TipoPaso::Himno},
	{"Mostrar un versículo", TipoPaso::Versiculo},
	{"Quitar la letra", TipoPaso::QuitarLetra},
	{"Aviso de patente", TipoPaso::Patente},
	{"Reproducir o pausar un video", TipoPaso::Video},
	{"Volumen", TipoPaso::Volumen},
	{"Silencio", TipoPaso::Silencio},
	{"Negro", TipoPaso::Negro},
	{"Logo", TipoPaso::Logo},
	{"Grabar", TipoPaso::Grabar},
	{"Mover la PTZ a una posición", TipoPaso::Ptz},
	{"Esperar un tiempo", TipoPaso::Esperar},
	{"Esperar a que la cámara llegue", TipoPaso::EsperarCamara},
	{"Pausar o reanudar el seguimiento", TipoPaso::Seguimiento},
	{"Alternar cámara general y PTZ", TipoPaso::Alternar},
	{"Ejecutar otra automatización", TipoPaso::Automatizacion},
	{"Enviar el Previo al retorno", TipoPaso::RetornoPrevio},
	{"Retorno igual a la Sala", TipoPaso::RetornoIgual},
	{"Retorno a negro", TipoPaso::RetornoNegro},
};

class EditorAutomatizaciones : public QDialog {
public:
	EditorAutomatizaciones(QWidget *parent, const Proyecto &proyecto, const Culto &culto, const Mandos &mandos,
						   const QJsonObject &atajos, std::function<void(const QList<Automatizacion> &)> guardar)
		: QDialog(parent), proyecto_(proyecto), culto_(culto), mandos_(mandos), atajos_(atajos),
		  guardar_(std::move(guardar))
	{
		setObjectName(u"automatizaciones"_s);
		setWindowTitle(u"Automatizaciones"_s);
		setAttribute(Qt::WA_DeleteOnClose);
		resize(820, 560);
		auto *todo = new QVBoxLayout(this);
		auto *fila = new QHBoxLayout;
		todo->addLayout(fila, 1);

		auto *izquierda = new QVBoxLayout;
		lista_ = new QListWidget;
		lista_->setObjectName(u"listaAutomatizaciones"_s);
		lista_->setFixedWidth(200);
		izquierda->addWidget(lista_, 1);
		QPushButton *nueva = boton(u"Nueva…"_s, u"nuevaAutomatizacion"_s);
		auto *plantillas = new QMenu(this);
		plantillas->setObjectName(u"plantillas"_s);
		const auto crear = [this, plantillas](const QString &texto, const QString &nombre, auto hacer) {
			QAction *a = plantillas->addAction(texto);
			a->setObjectName(nombre);
			connect(a, &QAction::triggered, this, [this, hacer] { agregar(hacer()); });
		};
		crear(u"Himno: general, PTZ a músicos y letra"_s, u"plantillaHimno"_s, [] { return plantillaHimno(); });
		crear(u"Cámara general"_s, u"plantillaGeneral"_s, [] {
			Paso p;
			p.tipo = TipoPaso::Lanzar;
			p.rol = Rol::General;
			return Automatizacion{QUuid::createUuid(), u"Cámara general"_s, 0, {p}};
		});
		crear(u"Vacía"_s, u"plantillaVacia"_s,
			  [] { return Automatizacion{QUuid::createUuid(), u"Automatización"_s, 0, {}}; });
		nueva->setMenu(plantillas);
		izquierda->addWidget(nueva);
		QPushButton *borrar = boton(u"Borrar"_s, u"borrarAutomatizacion"_s);
		izquierda->addWidget(borrar);
		fila->addLayout(izquierda);

		auto *medio = new QVBoxLayout;
		nombre_ = new QLineEdit;
		nombre_->setObjectName(u"nombreAutomatizacion"_s);
		nombre_->setPlaceholderText(u"Nombre"_s);
		medio->addWidget(nombre_);
		atajo_ = new QLabel;
		atajo_->setObjectName(u"atajoAutomatizacion"_s);
		atajo_->setWordWrap(true);
		atajo_->setProperty("tenue", true);
		medio->addWidget(atajo_);
		pasos_ = new QListWidget;
		pasos_->setObjectName(u"listaPasos"_s);
		pasos_->setWordWrap(true);
		medio->addWidget(pasos_, 1);
		auto *botones = new QHBoxLayout;
		QPushButton *mas = boton(u"Agregar paso…"_s, u"agregarPaso"_s, "claro");
		auto *tipos = new QMenu(this);
		tipos->setObjectName(u"tiposDePaso"_s);
		for (const auto &[texto, tipo] : tiposDePaso) {
			QAction *a = tipos->addAction(QString::fromUtf8(texto));
			a->setObjectName(u"paso:%1"_s.arg(int(tipo)));
			Paso nuevo;
			nuevo.tipo = tipo;
			const QString falta = noDisponible(mandos_, nuevo);
			if (!falta.isEmpty())
				a->setText(a->text() + u" (no disponible)"_s);
			connect(a, &QAction::triggered, this, [this, nuevo] { agregarPaso(nuevo); });
		}
		mas->setMenu(tipos);
		botones->addWidget(mas);
		QPushButton *subir = boton(u"Subir"_s, u"subirPaso"_s);
		QPushButton *bajar = boton(u"Bajar"_s, u"bajarPaso"_s);
		QPushButton *quitar = boton(u"Quitar"_s, u"quitarPaso"_s);
		for (QPushButton *b : {subir, bajar, quitar})
			botones->addWidget(b);
		medio->addLayout(botones);
		fila->addLayout(medio, 1);

		campos_ = new QWidget;
		campos_->setFixedWidth(240);
		fila->addWidget(campos_);
		new QVBoxLayout(campos_);

		QPushButton *aceptar = abajo(this, todo, u"Guardar"_s, u"guardarAutomatizaciones"_s);
		connect(aceptar, &QPushButton::clicked, this, [this] {
			const auto lista = culto_.automatizaciones;
			const auto guardar = guardar_;
			close();
			guardar(lista);
		});
		connect(borrar, &QPushButton::clicked, this, [this] {
			if (Automatizacion *a = actual()) {
				culto_.automatizaciones.removeAt(lista_->currentRow());
				listar(0);
			}
		});
		connect(lista_, &QListWidget::currentRowChanged, this, [this] { mostrar(0); });
		connect(nombre_, &QLineEdit::textEdited, this, [this](const QString &t) {
			if (Automatizacion *a = actual()) {
				a->nombre = t.trimmed().isEmpty() ? u"Automatización"_s : t.trimmed();
				lista_->currentItem()->setText(a->nombre);
			}
		});
		connect(pasos_, &QListWidget::currentRowChanged, this, [this] { armarCampos(); });
		connect(subir, &QPushButton::clicked, this, [this] { mover(-1); });
		connect(bajar, &QPushButton::clicked, this, [this] { mover(1); });
		connect(quitar, &QPushButton::clicked, this, [this] {
			Automatizacion *a = actual();
			const int i = pasos_->currentRow();
			if (a && i >= 0) {
				a->pasos.removeAt(i);
				mostrar(std::min<int>(i, int(a->pasos.size()) - 1));
			}
		});
		listar(0);
	}

private:
	Automatizacion *actual()
	{
		const int i = lista_->currentRow();
		return i >= 0 && i < culto_.automatizaciones.size() ? &culto_.automatizaciones[i] : nullptr;
	}
	Paso *paso()
	{
		Automatizacion *a = actual();
		const int i = pasos_->currentRow();
		return a && i >= 0 && i < a->pasos.size() ? &a->pasos[i] : nullptr;
	}
	void listar(int elegida)
	{
		{
			const QSignalBlocker quieto(lista_);
			lista_->clear();
			for (const Automatizacion &a : std::as_const(culto_.automatizaciones))
				lista_->addItem(a.nombre);
			lista_->setCurrentRow(std::min<int>(elegida, lista_->count() - 1));
		}
		mostrar(0);
	}
	void agregar(Automatizacion a)
	{
		a.casilla = culto_.casillaLibre();
		culto_.automatizaciones.append(a);
		listar(int(culto_.automatizaciones.size()) - 1);
	}
	void agregarPaso(Paso p)
	{
		Automatizacion *a = actual();
		if (!a)
			return;
		if (p.tipo == TipoPaso::Lanzar)
			p.rol = Rol::General;
		a->pasos.append(p);
		mostrar(int(a->pasos.size()) - 1);
	}
	void mover(int sentido)
	{
		Automatizacion *a = actual();
		const int i = pasos_->currentRow();
		if (!a || i < 0 || i + sentido < 0 || i + sentido >= a->pasos.size())
			return;
		a->pasos.swapItemsAt(i, i + sentido);
		mostrar(i + sentido);
	}
	QString textoDe(const Paso &p, int i) const
	{
		const QString falta = noDisponible(mandos_, p);
		return u"%1. %2"_s.arg(i + 1).arg(describirPaso(p, proyecto_, culto_)) +
			   (falta.isEmpty() ? QString() : u"  (no disponible: %1)"_s.arg(falta));
	}
	void mostrar(int elegido)
	{
		const Automatizacion *a = actual();
		nombre_->setEnabled(a != nullptr);
		nombre_->setText(a ? a->nombre : QString());
		QString tecla;
		if (a && a->casilla) {
			const QString accion = u"automatizacion:%1"_s.arg(a->casilla);
			const QList<Atajo> puestos = Atajos::de(atajos_, accion);
			tecla = (puestos.isEmpty() ? u"Sin atajo. Se asigna"_s
									   : u"Atajo: %1. Se cambia"_s.arg(nombreDeTeclas(puestos.first().teclas))) +
					u" en Configuración, Atajos de teclado, «%1»."_s.arg(nombreDeAccion(accion));
		} else if (a) {
			tecla = u"Sin atajo: solo hay %1."_s.arg(Culto::casillas);
		}
		atajo_->setText(tecla);
		{
			const QSignalBlocker quieto(pasos_);
			pasos_->clear();
			for (int i = 0; a && i < a->pasos.size(); ++i)
				pasos_->addItem(textoDe(a->pasos.at(i), i));
			pasos_->setCurrentRow(elegido);
		}
		armarCampos();
	}
	// Tras cambiar un campo.
	void repasar()
	{
		if (const Paso *p = paso())
			pasos_->currentItem()->setText(textoDe(*p, pasos_->currentRow()));
	}
	void armarCampos()
	{
		// Se rehacen enteros: cada tipo de paso tiene los suyos.
		delete campos_->layout()->takeAt(0);
		auto *viejo = campos_->findChild<QWidget *>(u"forma"_s, Qt::FindDirectChildrenOnly);
		if (viejo) {
			viejo->setObjectName(QString());
			viejo->hide();
			viejo->deleteLater();
		}
		Paso *p = paso();
		if (!p)
			return;
		auto *w = new QWidget;
		w->setObjectName(u"forma"_s);
		campos_->layout()->addWidget(w);
		auto *en = new QVBoxLayout(w);
		en->setContentsMargins(0, 0, 0, 0);
		const auto elegir = [&](const QString &titulo, const QString &nombre, const QStringList &textos, int puesto,
								std::function<void(Paso &, int)> al) {
			en->addWidget(new QLabel(titulo));
			auto *c = new QComboBox;
			c->setObjectName(nombre);
			c->addItems(textos);
			c->setCurrentIndex(puesto);
			connect(c, &QComboBox::activated, this, [this, al](int i) {
				if (Paso *q = paso()) {
					al(*q, i);
					repasar();
				}
			});
			en->addWidget(c);
		};
		const auto si = [&](const QString &poner, const QString &quitar) {
			elegir(u"Qué hace"_s, u"campoActivar"_s, {poner, quitar}, p->activar ? 0 : 1,
				   [](Paso &q, int i) { q.activar = i == 0; });
		};
		const auto destino = [&] {
			QStringList textos;
			for (int i = 0; i <= int(DestinoCulto::Pantalla); ++i)
				textos.append(nombreDeDestino(DestinoCulto(i)));
			elegir(u"Destino"_s, u"campoDestino"_s, textos, int(p->destino),
				   [](Paso &q, int i) { q.destino = DestinoCulto(i); });
		};
		// La primera opción depende del paso; luego los roles y las entradas.
		const auto entrada = [&](const QString &ninguna, bool conRoles) {
			QStringList textos;
			QList<std::pair<Rol, QUuid>> valores;
			if (!ninguna.isEmpty()) {
				textos.append(ninguna);
				valores.append({Rol::Ninguno, {}});
			}
			if (conRoles) {
				textos << u"Cámara general (rol)"_s << u"Cámara PTZ (rol)"_s;
				valores << std::pair{Rol::General, QUuid()} << std::pair{Rol::Ptz, QUuid()};
			}
			for (const Entrada &e : proyecto_.entradas()) {
				textos.append(e.nombre);
				valores.append({Rol::Ninguno, e.id});
			}
			elegir(u"Entrada"_s, u"campoEntrada"_s, textos,
				   int(valores.indexOf(std::pair{p->rol, p->rol == Rol::Ninguno ? p->entrada : QUuid()})),
				   [valores](Paso &q, int i) {
					   q.rol = valores.at(i).first;
					   q.entrada = valores.at(i).second;
				   });
		};
		const auto escribir = [&](const QString &titulo, const QString &nombre) {
			en->addWidget(new QLabel(titulo));
			auto *l = new QLineEdit(p->texto);
			l->setObjectName(nombre);
			connect(l, &QLineEdit::textEdited, this, [this](const QString &t) {
				if (Paso *q = paso()) {
					q->texto = t.trimmed();
					repasar();
				}
			});
			en->addWidget(l);
		};
		const auto numero = [&](const QString &titulo, const QString &nombre, int minimo, int maximo, int valor,
								std::function<void(Paso &, int)> al) {
			en->addWidget(new QLabel(titulo));
			auto *s = new QSpinBox;
			s->setObjectName(nombre);
			s->setRange(minimo, maximo);
			s->setValue(valor);
			connect(s, &QSpinBox::valueChanged, this, [this, al](int v) {
				if (Paso *q = paso()) {
					al(*q, v);
					repasar();
				}
			});
			en->addWidget(s);
		};
		switch (p->tipo) {
		case TipoPaso::Lanzar:
			entrada({}, true);
			destino();
			elegir(u"Transición"_s, u"campoCorte"_s, {u"La de la salida"_s, u"Corte"_s}, p->corte ? 1 : 0,
				   [](Paso &q, int i) { q.corte = i == 1; });
			break;
		case TipoPaso::Himno:
			numero(u"Número (0: el del orden o el elegido)"_s, u"campoNumero"_s, 0, 99999, p->numero,
				   [](Paso &q, int v) { q.numero = v; });
			destino();
			break;
		case TipoPaso::Versiculo:
			escribir(u"Cita"_s, u"campoCita"_s);
			destino();
			break;
		case TipoPaso::Patente: si(u"Mostrar la escrita"_s, u"Quitar"_s); break;
		case TipoPaso::Video:
			si(u"Reproducir"_s, u"Pausar"_s);
			entrada(u"El que esté al aire"_s, false);
			break;
		case TipoPaso::Volumen:
			entrada(u"Toda la transmisión"_s, false);
			numero(u"Volumen (%)"_s, u"campoVolumen"_s, 0, 100, p->volumen, [](Paso &q, int v) { q.volumen = v; });
			break;
		case TipoPaso::Silencio:
			si(u"Silenciar"_s, u"Activar el sonido"_s);
			entrada(u"Toda la transmisión"_s, false);
			break;
		case TipoPaso::Negro:
		case TipoPaso::Logo:
			si(u"Poner"_s, u"Quitar"_s);
			destino();
			break;
		case TipoPaso::Grabar: si(u"Empezar"_s, u"Detener"_s); break;
		case TipoPaso::Ptz: {
			const QStringList posiciones = mandos_.posiciones ? mandos_.posiciones() : QStringList();
			if (posiciones.isEmpty())
				escribir(u"Posición guardada"_s, u"campoPosicion"_s);
			else
				elegir(u"Posición guardada"_s, u"campoPosicion"_s, posiciones, int(posiciones.indexOf(p->texto)),
					   [posiciones](Paso &q, int i) { q.texto = posiciones.at(i); });
			break;
		}
		case TipoPaso::Esperar:
			numero(u"Segundos"_s, u"campoSegundos"_s, 0, 600, p->ms / 1000, [](Paso &q, int v) { q.ms = v * 1000; });
			break;
		case TipoPaso::Seguimiento: si(u"Reanudar"_s, u"Pausar"_s); break;
		case TipoPaso::Automatizacion: {
			QStringList textos;
			QList<QUuid> ids;
			const Automatizacion *esta = actual();
			for (const Automatizacion &a : std::as_const(culto_.automatizaciones))
				if (a.id != esta->id) {
					textos.append(a.nombre);
					ids.append(a.id);
				}
			elegir(u"Cuál"_s, u"campoAutomatizacion"_s, textos, int(ids.indexOf(p->automatizacion)),
				   [ids](Paso &q, int i) { q.automatizacion = ids.at(i); });
			break;
		}
		case TipoPaso::RetornoNegro: si(u"Poner"_s, u"Quitar"_s); break;
		case TipoPaso::QuitarLetra:
		case TipoPaso::EsperarCamara:
		case TipoPaso::RetornoPrevio:
		case TipoPaso::RetornoIgual: break;
		}
		en->addStretch();
	}

	const Proyecto proyecto_;
	Culto culto_;
	const Mandos &mandos_;
	const QJsonObject atajos_;
	std::function<void(const QList<Automatizacion> &)> guardar_;
	QListWidget *lista_ = nullptr;
	QListWidget *pasos_ = nullptr;
	QLineEdit *nombre_ = nullptr;
	QLabel *atajo_ = nullptr;
	QWidget *campos_ = nullptr;
};

} // namespace

QDialog *editarAutomatizaciones(QWidget *parent, const Proyecto &proyecto, const Culto &culto, const Mandos &mandos,
								const QJsonObject &atajos, std::function<void(const QList<Automatizacion> &)> guardar)
{
	auto *d = new EditorAutomatizaciones(parent, proyecto, culto, mandos, atajos, std::move(guardar));
	d->show();
	return d;
}
