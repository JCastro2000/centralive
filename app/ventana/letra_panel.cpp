#include "letra_panel.h"

#include "dialogos.h"
#include "estilo.h"

#include <QDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSpinBox>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

QListWidget *lista(const QString &nombre)
{
	auto *l = new QListWidget;
	l->setObjectName(nombre);
	l->setFocusPolicy(Qt::NoFocus);
	l->setWordWrap(true);
	l->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	l->setSpacing(2);
	l->setStyleSheet(u"QListWidget { background: transparent; border: 0; }"
					 "QListWidget::item { background: #2c2e34; border: 1px solid #3b3e46; border-radius: 5px;"
					 " padding: 5px 8px; }"
					 "QListWidget::item:selected { background: %1; color: #10151c; }"_s.arg(Estilo::sala.name()));
	return l;
}

// Dónde va en cada parte del himno el comienzo de su letra.
constexpr int primeraLinea = Qt::UserRole + 1;

// El nombre de la parte y, atenuado en la misma fila, cómo empieza: ayuda a encontrar la
// que se está cantando.
class ParteConComienzo : public QStyledItemDelegate {
public:
	using QStyledItemDelegate::QStyledItemDelegate;
	void paint(QPainter *p, const QStyleOptionViewItem &opcion, const QModelIndex &indice) const override
	{
		QStyleOptionViewItem o = opcion;
		initStyleOption(&o, indice);
		const QString nombre = o.text;
		o.text.clear();
		o.widget->style()->drawControl(QStyle::CE_ItemViewItem, &o, p, o.widget);

		const bool elegida = o.state & QStyle::State_Selected;
		// Lo que dejan el borde y el relleno de la hoja de estilo.
		const QRect sitio = o.rect.adjusted(9, 0, -9, 0);
		p->save();
		p->setFont(o.font);
		p->setPen(elegida ? QColor(0x10, 0x15, 0x1c) : QColor(0xe9, 0xea, 0xec));
		p->drawText(sitio, Qt::AlignVCenter | Qt::TextSingleLine, nombre);
		const int usado = o.fontMetrics.horizontalAdvance(nombre);
		const QString comienzo = u" · "_s + indice.data(primeraLinea).toString();
		if (sitio.width() - usado > 40) {
			p->setPen(elegida ? QColor(0x10, 0x15, 0x1c, 170) : QColor(0x9a, 0x9d, 0xa5));
			p->drawText(sitio.adjusted(usado, 0, 0, 0), Qt::AlignVCenter | Qt::TextSingleLine,
						o.fontMetrics.elidedText(comienzo, Qt::ElideRight, sitio.width() - usado));
		}
		p->restore();
	}
};

} // namespace

PanelLetra::PanelLetra(Motor &motor, const QString &nombre) : motor_(motor)
{
	setObjectName(nombre);
}

void PanelLetra::armar(const QString &pista)
{
	abajo_ = new QVBoxLayout(this);
	abajo_->setContentsMargins(0, 0, 0, 0);
	abajo_->setSpacing(6);
	// Lo de arriba se desplaza si no cabe: así el texto de los avisos no cambia el alto de
	// la fila ni aplasta los monitores.
	auto *zona = new QScrollArea;
	zona->setWidgetResizable(true);
	zona->setFrameShape(QFrame::NoFrame);
	zona->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	auto *cuerpo = new QWidget;
	filas_ = new QVBoxLayout(cuerpo);
	zona->setWidget(cuerpo);
	abajo_->addWidget(zona, 1);
	filas_->setContentsMargins(0, 0, 0, 0);
	filas_->setSpacing(6);
	campo_ = new QLineEdit;
	campo_->setObjectName(objectName() + u"Campo"_s);
	campo_->setPlaceholderText(pista);
	campo_->setFocusPolicy(Qt::ClickFocus);
	campo_->setStyleSheet(u"font-size: 17px; font-weight: 700;"_s);
	auto *busqueda = new QHBoxLayout;
	busqueda->setSpacing(4);
	busqueda->addWidget(campo_, 1);
	auto *engranaje = Estilo::botonIcono(Estilo::Icono::ajustes, u"Más opciones"_s);
	engranaje->setObjectName(objectName() + u"Ajustes"_s);
	engranaje->setStyleSheet(u"QPushButton::menu-indicator { image: none; width: 0; }"_s);
	ajustesMenu_ = new QMenu(this);
	ajustesMenu_->setToolTipsVisible(true);
	engranaje->setMenu(ajustesMenu_);
	busqueda->addWidget(engranaje);
	filas_->addLayout(busqueda);
	aviso_ = new QLabel;
	aviso_->setObjectName(objectName() + u"Aviso"_s);
	aviso_->setWordWrap(true);
	aviso_->setStyleSheet(u"color: #ffb454;"_s);
	aviso_->hide();
	filas_->addWidget(aviso_);
	titulo_ = new QLabel;
	titulo_->setObjectName(objectName() + u"Titulo"_s);
	titulo_->setWordWrap(true);
	titulo_->setTextFormat(Qt::PlainText);
	titulo_->setStyleSheet(u"font-weight: 700; font-size: 14px;"_s);
	filas_->addWidget(titulo_);
	resultados_ = lista(objectName() + u"Resultados"_s);
	partes_ = lista(objectName() + u"Partes"_s);
	resultados_->hide();
	// El alto que pide la lista no cuenta: si no, la zona de arriba se desplaza entera y sale
	// una segunda barra que deja partes fuera.
	for (QListWidget *l : {resultados_, partes_}) {
		l->setMinimumHeight(66);
		l->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Ignored);
	}
	filas_->addWidget(resultados_, 1);
	filas_->addWidget(partes_, 1);

	auto *botones = new QHBoxLayout;
	botones->setSpacing(4);
	anterior_ = Estilo::boton(u"Anterior"_s);
	anterior_->setObjectName(objectName() + u"Anterior"_s);
	siguiente_ = Estilo::boton(u"Siguiente"_s, "claro");
	siguiente_->setObjectName(objectName() + u"Siguiente"_s);
	quitar_ = Estilo::boton(u"Quitar"_s, "", u"Quitar la letra de las pantallas"_s);
	quitar_->setObjectName(objectName() + u"Quitar"_s);
	botones->addWidget(anterior_, 1);
	botones->addWidget(siguiente_, 1);
	botones->addWidget(quitar_, 1);
	abajo_->addLayout(botones);

	connect(campo_, &QLineEdit::textChanged, this, [this](const QString &t) {
		aviso_->hide();
		buscar(t);
	});
	connect(campo_, &QLineEdit::returnPressed, this, [this] {
		if (resultados_->isHidden())
			buscar(campo_->text());
		if (resultados_->count())
			elegir(std::max(0, resultados_->currentRow()));
	});
	connect(resultados_, &QListWidget::itemClicked, this,
			[this](QListWidgetItem *item) { elegir(resultados_->row(item)); });
	connect(partes_, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) { ir(partes_->row(item)); });
	connect(anterior_, &QPushButton::clicked, this, [this] { paso(-1); });
	connect(siguiente_, &QPushButton::clicked, this, [this] { paso(1); });
	connect(quitar_, &QPushButton::clicked, this, [this] {
		motor_.quitarLetra();
		actualizar();
	});
}

QAction *PanelLetra::accion(const QString &texto, const QString &nombre)
{
	QAction *a = ajustesMenu_->addAction(texto);
	a->setObjectName(nombre);
	return a;
}

void PanelLetra::resizeEvent(QResizeEvent *evento)
{
	QWidget::resizeEvent(evento);
	// Al cambiar de alto, que lo que está puesto siga a la vista.
	if (partes_ && !partes_->selectedItems().isEmpty())
		QMetaObject::invokeMethod(
			this, [this] { partes_->scrollToItem(partes_->currentItem()); }, Qt::QueuedConnection);
}

void PanelLetra::escribir()
{
	campo_->setFocus(Qt::ShortcutFocusReason);
	campo_->selectAll();
}

void PanelLetra::repetir()
{
	if (alAire())
		poner(puesta_);
}

void PanelLetra::poner(const Letra &letra)
{
	const QList<QUuid> salidas = destinos ? destinos() : QList<QUuid>();
	puesta_ = letra;
	motor_.ponerLetra(letra, salidas);
	if (alPoner)
		alPoner();
}

bool PanelLetra::hayDestino()
{
	if (destinos && !destinos().isEmpty())
		return true;
	avisar(u"Marca al menos un destino: Sala o YouTube."_s);
	return false;
}

void PanelLetra::avisar(const QString &texto)
{
	aviso_->setText(texto);
	aviso_->show();
}

void PanelLetra::actualizar()
{
	const bool puesto = alAire();
	const bool hay = partes_->count() > 0;
	// Solo se marca lo que se está viendo.
	if (puesto && actual_ >= 0 && actual_ < partes_->count()) {
		partes_->setCurrentRow(actual_);
		partes_->item(actual_)->setSelected(true);
		partes_->scrollToItem(partes_->item(actual_));
	} else {
		partes_->clearSelection();
	}
	anterior_->setEnabled(hay && actual_ > 0);
	siguiente_->setEnabled(hay && actual_ + 1 < partes_->count());
	quitar_->setEnabled(motor_.hayLetra());
}

PanelHimnos::PanelHimnos(Motor &motor, const QString &carpeta, const Dialogos &dialogos)
	: PanelLetra(motor, u"himnos"_s), dialogos_(dialogos), himnario_(carpeta)
{
	armar(u"Número, título o letra"_s);
	partes_->setItemDelegate(new ParteConComienzo(partes_));

	original_ = Estilo::boton(u"Volver al original"_s);
	original_->setObjectName(u"recuperarHimno"_s);
	original_->hide();
	filas_->insertWidget(2, original_);
	connect(original_, &QPushButton::clicked, this, [this] {
		if (const QString motivo = himnario_.volverAlOriginal(quitado_); !motivo.isEmpty())
			avisar(motivo);
		else
			revisar(quitado_);
	});

	vacio_ = new QWidget;
	auto *en = new QVBoxLayout(vacio_);
	en->setContentsMargins(0, 0, 0, 0);
	auto *explicacion = new QLabel(u"Todavía no hay himnario. Elige el archivo de himnos (.json): se copia en la "
								   "carpeta del programa."_s);
	explicacion->setWordWrap(true);
	en->addWidget(explicacion);
	auto *elegirlo = Estilo::boton(u"Elegir himnario…"_s, "claro");
	elegirlo->setObjectName(u"elegirHimnario"_s);
	connect(elegirlo, &QPushButton::clicked, this, [this] { importar(); });
	en->addWidget(elegirlo);
	filas_->insertWidget(3, vacio_);

	editar_ = accion(u"Editar este himno…"_s, u"editarHimno"_s);
	connect(editar_, &QAction::triggered, this, [this] { editar(numero_); });
	connect(accion(u"Nuevo himno…"_s, u"nuevoHimno"_s), &QAction::triggered, this, [this] { editar(0); });
	importar_ = accion(u"Importar otro himnario…"_s, u"importarHimnario"_s);
	connect(importar_, &QAction::triggered, this, [this] { importar(); });
	if (!himnario_.aviso().isEmpty())
		avisar(himnario_.aviso());
	actualizar();
}

void PanelHimnos::actualizar()
{
	PanelLetra::actualizar();
	const bool hay = himnario_.cuantos() > 0;
	vacio_->setVisible(!hay);
	// Sin himnario no hay nada que listar: ese sitio es para elegirlo, que si no sale cortado.
	if (!hay) {
		resultados_->hide();
		partes_->hide();
		titulo_->hide();
	} else if (resultados_->isHidden()) {
		partes_->show();
		titulo_->show();
	}
	editar_->setEnabled(himnario_.buscar(numero_) != nullptr);
	importar_->setVisible(hay);
}

void PanelHimnos::buscar(const QString &texto)
{
	original_->hide();
	resultados_->clear();
	const bool hay = himnario_.cuantos() > 0;
	const bool buscando = hay && !texto.trimmed().isEmpty();
	resultados_->setVisible(buscando);
	partes_->setVisible(hay && !buscando);
	titulo_->setVisible(hay && !buscando);
	if (!buscando)
		return;
	const QList<int> numeros = himnario_.buscar(texto);
	for (const int n : numeros) {
		const Himno *h = himnario_.buscar(n);
		auto *item = new QListWidgetItem(u"%1. %2"_s.arg(n).arg(h->titulo), resultados_);
		item->setData(Qt::UserRole, n);
	}
	bool esNumero = false;
	const int numero = texto.trimmed().toInt(&esNumero);
	// Un número que no está se dice, aunque haya otros parecidos en las letras.
	if (esNumero && himnario_.cuantos() && !himnario_.buscar(numero)) {
		resultados_->clear();
		if (himnario_.quitado(numero)) {
			quitado_ = numero;
			avisar(u"El himno %1 está quitado."_s.arg(numero));
			original_->show();
		} else {
			avisar(u"El himno %1 no está en el himnario."_s.arg(numero));
		}
	} else if (numeros.isEmpty() && himnario_.cuantos()) {
		avisar(u"Ningún himno dice eso."_s);
	}
}

void PanelHimnos::cargar(int numero)
{
	const Himno *h = himnario_.buscar(numero);
	numero_ = h ? numero : 0;
	lista_ = h ? partesDe(*h) : QList<Parte>();
	titulo_->setText(h ? u"%1. %2"_s.arg(numero).arg(h->titulo) : QString());
	partes_->clear();
	for (const Parte &p : std::as_const(lista_)) {
		auto *item = new QListWidgetItem(p.nombre, partes_);
		item->setData(primeraLinea, p.texto.section(u'\n', 0, 0));
		item->setToolTip(p.texto);
	}
	resultados_->hide();
	partes_->show();
	titulo_->show();
}

void PanelHimnos::elegir(int resultado)
{
	const QListWidgetItem *item = resultados_->item(resultado);
	if (!item)
		return;
	cargar(item->data(Qt::UserRole).toInt());
	actual_ = -1;
	ir(0);
	// El teclado vuelve a las teclas de la letra.
	campo_->clearFocus();
	window()->setFocus();
}

bool PanelHimnos::ponerNumero(int numero)
{
	if (!himnario_.buscar(numero))
		return false;
	campo_->clear();
	cargar(numero);
	actual_ = -1;
	ir(0);
	return alAire();
}

void PanelHimnos::ir(int parte)
{
	if (parte < 0 || parte >= lista_.size())
		return;
	actual_ = parte;
	if (hayDestino())
		poner({lista_.at(parte).texto, u"Himno %1 · %2 de %3"_s.arg(numero_).arg(parte + 1).arg(lista_.size()),
			   numero_});
	actualizar();
}

QString PanelHimnos::ponerRemoto(int numero, int parte)
{
	const Himno *h = himnario_.buscar(numero);
	if (!h)
		return u"Ese himno no está."_s;
	if (parte < 0 || parte >= partesDe(*h).size())
		return u"Esa parte del himno no está."_s;
	if (!destinos || destinos().isEmpty())
		return u"En el PC no hay ningún destino marcado para la letra."_s;
	if (numero != numero_ || lista_.isEmpty())
		cargar(numero);
	ir(parte);
	return {};
}

void PanelHimnos::paso(int sentido)
{
	if (lista_.isEmpty())
		return;
	// En los extremos se queda donde está.
	ir(std::clamp<int>(actual_ + sentido, 0, int(lista_.size()) - 1));
}

void PanelHimnos::importar()
{
	const QString ruta = dialogos_.abrirArchivo(this, u"Himnario"_s, u"Himnario (*.json)"_s);
	if (ruta.isEmpty())
		return;
	const QString motivo = himnario_.importar(ruta);
	if (!motivo.isEmpty()) {
		avisar(motivo);
		return;
	}
	aviso_->hide();
	campo_->clear();
	cargar(0);
	actualizar();
	avisar(u"Himnario importado: %1 himnos."_s.arg(himnario_.cuantos()));
}

void PanelHimnos::revisar(int numero)
{
	const bool puesto = alAire() && numero == numero_;
	aviso_->hide();
	campo_->clear();
	cargar(numero);
	actual_ = lista_.isEmpty() ? -1 : std::clamp<int>(actual_, 0, int(lista_.size()) - 1);
	// Lo que está al aire cambia ahora que se ha aplicado.
	if (puesto && actual_ >= 0)
		ir(actual_);
	else if (puesto)
		motor_.quitarLetra();
	actualizar();
}

void PanelHimnos::editar(int numero)
{
	const Himno *h = numero ? himnario_.buscar(numero) : nullptr;
	if (numero && !h)
		return;
	auto *d = new QDialog(window());
	d->setObjectName(u"editorHimno"_s);
	d->setAttribute(Qt::WA_DeleteOnClose);
	d->setWindowModality(Qt::WindowModal);
	d->setWindowTitle(h ? u"Editar himno %1"_s.arg(numero) : u"Nuevo himno"_s);
	d->resize(520, 560);
	auto *en = new QVBoxLayout(d);
	auto *cabecera = new QHBoxLayout;
	auto *cual = new QSpinBox;
	cual->setObjectName(u"numeroDeHimno"_s);
	cual->setRange(1, 99999);
	cual->setValue(h ? numero : himnario_.siguienteNumero());
	cual->setEnabled(!h);
	auto *titulo = new QLineEdit(h ? h->titulo : QString());
	titulo->setObjectName(u"tituloDeHimno"_s);
	titulo->setPlaceholderText(u"Título"_s);
	cabecera->addWidget(cual);
	cabecera->addWidget(titulo, 1);
	en->addLayout(cabecera);
	auto *ayuda = new QLabel(u"Una línea en blanco separa lo que se ve de una vez. «1.», «2.»… delante marcan dónde "
							 "empieza cada estrofa; lo que se repite es el coro."_s);
	ayuda->setWordWrap(true);
	ayuda->setProperty("tenue", true);
	en->addWidget(ayuda);
	auto *letra = new QPlainTextEdit(h ? h->diapositivas.join(u"\n\n"_s) : QString());
	letra->setObjectName(u"letraDeHimno"_s);
	en->addWidget(letra, 1);
	auto *error = new QLabel;
	error->setObjectName(u"errorHimno"_s);
	error->setWordWrap(true);
	error->setStyleSheet(u"color: #ffb454;"_s);
	en->addWidget(error);
	auto *botones = new QHBoxLayout;
	auto *volver = Estilo::boton(u"Volver al original"_s);
	volver->setObjectName(u"volverOriginal"_s);
	volver->setVisible(h && himnario_.cambiado(numero));
	auto *quitar = Estilo::boton(u"Quitar himno"_s);
	quitar->setObjectName(u"quitarHimno"_s);
	quitar->setVisible(h != nullptr);
	auto *cancelar = Estilo::boton(u"Cancelar"_s);
	cancelar->setObjectName(u"cancelarHimno"_s);
	auto *guardar = Estilo::boton(u"Guardar"_s, "claro");
	guardar->setObjectName(u"guardarHimno"_s);
	botones->addWidget(volver);
	botones->addWidget(quitar);
	botones->addStretch();
	botones->addWidget(cancelar);
	botones->addWidget(guardar);
	en->addLayout(botones);

	const QString autor = h ? h->autor : QString();
	const auto terminar = [this, d, error](const QString &motivo, int cualquiera) {
		if (!motivo.isEmpty()) {
			error->setText(motivo);
			return;
		}
		d->close();
		revisar(cualquiera);
	};
	connect(cancelar, &QPushButton::clicked, d, &QDialog::close);
	connect(guardar, &QPushButton::clicked, d, [this, terminar, cual, titulo, letra, autor, nuevo = !h] {
		static const QRegularExpression separa(u"\\n\\s*\\n"_s);
		Himno otro{cual->value(), titulo->text().trimmed(), autor, {}};
		for (const QString &parte : letra->toPlainText().split(separa, Qt::SkipEmptyParts))
			if (!parte.trimmed().isEmpty())
				otro.diapositivas.append(parte.trimmed());
		if (nuevo && himnario_.buscar(otro.numero))
			terminar(u"Ya hay un himno %1: ábrelo y corrígelo."_s.arg(otro.numero), 0);
		else
			terminar(himnario_.guardar(otro), otro.numero);
	});
	connect(volver, &QPushButton::clicked, d,
			[this, terminar, numero] { terminar(himnario_.volverAlOriginal(numero), numero); });
	connect(quitar, &QPushButton::clicked, d, [this, terminar, d, numero] {
		const QPointer<QDialog> sigue(d);
		if (!dialogos_.confirmar(d, u"Quitar himno"_s, u"¿Quitar el himno %1 del himnario?"_s.arg(numero),
								 u"Quitar"_s) ||
			!sigue)
			return;
		terminar(himnario_.quitar(numero), numero);
	});
	d->open();
}
