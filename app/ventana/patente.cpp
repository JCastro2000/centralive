#include "patente.h"

#include "biblia_panel.h"
#include "estilo.h"
#include "letra_panel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QVBoxLayout>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

constexpr int margen = 40; // Desde la esquina, en la imagen de 1920x1080.

} // namespace

QImage pintarAvisoPatente(const QString &texto, const QString &patente, int tamano)
{
	const int alto = tamano <= 0 ? 90 : tamano == 1 ? 130 : 180; // Las letras de la patente.
	QFont grande(u"Consolas"_s);
	grande.setPixelSize(alto);
	grande.setBold(true);
	QFont chica(u"Segoe UI"_s);
	chica.setPixelSize(alto * 2 / 5);
	chica.setBold(true);
	const int borde = alto / 5;
	const int anchoMaximo = 1920 - 2 * margen - 4 * borde;
	const QString arriba = QFontMetrics(chica).elidedText(texto.trimmed(), Qt::ElideRight, anchoMaximo);
	// Una patente larga con letras enormes no debe salirse de la pantalla.
	while (QFontMetrics(grande).horizontalAdvance(patente) > anchoMaximo - 2 * borde && grande.pixelSize() > 30)
		grande.setPixelSize(grande.pixelSize() - 4);
	const QFontMetrics mg(grande), mc(chica);
	const int chapa = mg.horizontalAdvance(patente) + 2 * borde;
	const int dentro = std::max(chapa, mc.horizontalAdvance(arriba));
	const int encima = arriba.isEmpty() ? 0 : mc.height() + borde / 2;
	QImage imagen(dentro + 2 * borde, encima + mg.height() + 2 * borde, QImage::Format_ARGB32_Premultiplied);
	imagen.fill(Qt::transparent);
	QPainter p(&imagen);
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(0xc8, 0x1e, 0x2a));
	p.drawRoundedRect(imagen.rect(), borde, borde);
	p.setPen(Qt::white);
	p.setFont(chica);
	p.drawText(QRect(borde, borde, dentro, mc.height()), Qt::AlignCenter, arriba);
	const QRect placa((imagen.width() - chapa) / 2, borde + encima, chapa, mg.height());
	p.setPen(Qt::NoPen);
	p.setBrush(Qt::white);
	p.drawRoundedRect(placa, borde / 2, borde / 2);
	p.setPen(Qt::black);
	p.setFont(grande);
	p.drawText(placa, Qt::AlignCenter, patente);
	return imagen;
}

PanelLateral::PanelLateral(Motor &motor, QSettings &ajustes, const QString &carpeta, const Dialogos &dialogos)
	: motor_(motor), ajustes_(ajustes)
{
	setObjectName(u"lateral"_s);
	// El alto lo ponen la bóveda y los monitores: lo que no quepa aquí se desplaza.
	setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Ignored);
	auto *todo = new QVBoxLayout(this);
	todo->setContentsMargins(6, 6, 6, 6);

	cerrado_ = Estilo::boton(u"‹"_s, "", u"Abrir el panel de avisos"_s);
	cerrado_->setObjectName(u"abrirLateral"_s);
	cerrado_->setFixedSize(28, 26);
	cerrado_->setStyleSheet(u"padding: 0; font-size: 16px;"_s);
	todo->addWidget(cerrado_, 0, Qt::AlignTop);
	connect(cerrado_, &QPushButton::clicked, this, [this] {
		plegar(false);
		if (alPlegar)
			alPlegar(false);
	});

	abierto_ = new QWidget;
	auto *en = new QVBoxLayout(abierto_);
	en->setContentsMargins(0, 0, 0, 0);
	en->setSpacing(6);
	todo->addWidget(abierto_, 1);

	auto *pestanas = new QHBoxLayout;
	pestanas->setSpacing(4);
	for (const auto &[texto, nombre] :
		 {std::pair{u"Himnos"_s, u"pestanaHimnos"_s}, std::pair{u"Biblia"_s, u"pestanaBiblia"_s},
		  std::pair{u"Patente"_s, u"pestanaPatente"_s}}) {
		auto *b = Estilo::boton(texto);
		b->setObjectName(nombre);
		const int cual = int(pestanas_.size());
		connect(b, &QPushButton::clicked, this, [this, cual] { mostrarPestana(cual); });
		pestanas->addWidget(b);
		pestanas_.append(b);
	}
	pestanas->addStretch();
	auto *plegarlo = Estilo::boton(u"›"_s, "", u"Plegar el panel"_s);
	plegarlo->setObjectName(u"plegarLateral"_s);
	plegarlo->setFixedSize(28, 26);
	plegarlo->setStyleSheet(u"padding: 0; font-size: 16px;"_s);
	connect(plegarlo, &QPushButton::clicked, this, [this] {
		plegar(true);
		if (alPlegar)
			alPlegar(true);
	});
	pestanas->addWidget(plegarlo);
	en->addLayout(pestanas);
	filaPestanas_ = pestanas;

	// Los destinos de la letra: comunes a las pestañas que la ponen.
	casillas_ = new QWidget;
	auto *enCasillas = new QGridLayout(casillas_);
	enCasillas->setContentsMargins(0, 0, 0, 0);
	enCasillas->setSpacing(2);
	en->addWidget(casillas_);

	paginas_ = new QStackedWidget;
	en->addWidget(paginas_, 1);
	himnos_ = new PanelHimnos(motor, carpeta, dialogos);
	biblia_ = new PanelBiblia(motor, carpeta, dialogos, ajustes);
	for (PanelLetra *p : {static_cast<PanelLetra *>(himnos_), static_cast<PanelLetra *>(biblia_)}) {
		p->destinos = [this] { return destinos(); };
		p->alPoner = [this, p] { dueno_ = p; };
		paginas_->addWidget(p);
	}

	auto *zona = new QScrollArea;
	zona->setWidgetResizable(true);
	zona->setFrameShape(QFrame::NoFrame);
	zona->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	auto *cuerpo = new QWidget;
	auto *filas = new QVBoxLayout(cuerpo);
	filas->setContentsMargins(0, 0, 4, 0);
	filas->setSpacing(6);
	zona->setWidget(cuerpo);
	paginas_->addWidget(zona);
	paginaPatente_ = paginas_->count() - 1;

	patente_ = new QLineEdit;
	patente_->setObjectName(u"patente"_s);
	patente_->setPlaceholderText(u"Patente y Enter"_s);
	patente_->setFocusPolicy(Qt::ClickFocus);
	patente_->setStyleSheet(u"font-size: 18px; font-weight: 700;"_s);
	filas->addWidget(patente_);
	connect(patente_, &QLineEdit::textChanged, this, [this](const QString &t) {
		if (const QString mayusculas = t.toUpper(); mayusculas != t) {
			const int cursor = patente_->cursorPosition();
			patente_->setText(mayusculas);
			patente_->setCursorPosition(cursor);
			return;
		}
		error_->hide();
		componer(false);
	});
	connect(patente_, &QLineEdit::returnPressed, this, [this] {
		if (mostrar()) {
			// El teclado vuelve a los atajos.
			patente_->clearFocus();
			window()->setFocus();
		}
	});

	error_ = new QLabel;
	error_->setObjectName(u"errorPatente"_s);
	error_->setWordWrap(true);
	error_->setStyleSheet(u"color: #ffb454;"_s);
	error_->hide();
	filas->addWidget(error_);

	auto *botones = new QHBoxLayout;
	botones->setSpacing(4);
	mostrar_ = Estilo::boton(u"Mostrar"_s, "claro", u"Mostrar en la sala"_s);
	mostrar_->setObjectName(u"mostrarPatente"_s);
	quitar_ = Estilo::boton(u"Quitar"_s, "", u"Quitar el aviso de la sala"_s);
	quitar_->setObjectName(u"quitarPatente"_s);
	auto *engranaje = Estilo::botonIcono(Estilo::Icono::ajustes, u"Ajustes del aviso"_s);
	engranaje->setObjectName(u"ajustesAviso"_s);
	engranaje->setCheckable(true);
	connect(mostrar_, &QPushButton::clicked, this, [this] {
		mostrar();
		soltarTeclado();
	});
	connect(quitar_, &QPushButton::clicked, this, [this] {
		quitar();
		soltarTeclado();
	});
	botones->addWidget(mostrar_, 1);
	botones->addWidget(quitar_, 1);
	botones->addWidget(engranaje);
	filas->addLayout(botones);

	restante_ = new QLabel;
	restante_->setObjectName(u"restanteAviso"_s);
	restante_->setProperty("tenue", true);
	filas->addWidget(restante_);
	sinSala_ = new QLabel(u"La sala no está en ninguna pantalla: nadie lo verá."_s);
	sinSala_->setObjectName(u"sinSala"_s);
	sinSala_->setWordWrap(true);
	sinSala_->setStyleSheet(u"color: #ffb454; font-weight: 600;"_s);
	filas->addWidget(sinSala_);

	// Las últimas, en una sola fila que se desplaza.
	auto *carril = new QScrollArea;
	carril->setObjectName(u"recientes"_s);
	carril->setWidgetResizable(true);
	carril->setFrameShape(QFrame::NoFrame);
	carril->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	carril->setFixedHeight(40);
	auto *enCarril = new QWidget;
	auto *usadas = new QHBoxLayout(enCarril);
	usadas->setContentsMargins(0, 0, 0, 0);
	usadas->setSpacing(4);
	for (int i = 0; i < recientesMaximo; ++i) {
		auto *b = Estilo::boton({}, "", u"Volver a mostrarla"_s);
		b->setObjectName(u"reciente"_s);
		b->setStyleSheet(u"padding: 3px 6px;"_s);
		b->hide();
		connect(b, &QPushButton::clicked, this, [this, b] {
			patente_->setText(b->text());
			mostrar();
			soltarTeclado();
		});
		usadas->addWidget(b);
		usadas_.append(b);
	}
	usadas->addStretch();
	carril->setWidget(enCarril);
	filas->addWidget(carril);

	vista_ = new QLabel;
	vista_->setObjectName(u"vistaAviso"_s);
	vista_->setAlignment(Qt::AlignCenter);
	vista_->setFixedHeight(52);
	vista_->setStyleSheet(u"background: black;"_s);
	filas->addWidget(vista_);

	auto *ocultos = new QWidget;
	ocultos->setObjectName(u"cuerpoAjustesAviso"_s);
	auto *enAjustes = new QVBoxLayout(ocultos);
	enAjustes->setContentsMargins(0, 0, 0, 0);
	enAjustes->setSpacing(6);
	ocultos->hide();
	connect(engranaje, &QPushButton::toggled, ocultos, &QWidget::setVisible);
	filas->addWidget(ocultos);

	texto_ = new QLineEdit(ajustes_.value(u"patente/texto"_s, u"Vehículo mal estacionado:"_s).toString());
	texto_->setObjectName(u"textoAviso"_s);
	texto_->setMaxLength(60);
	texto_->setFocusPolicy(Qt::ClickFocus);
	enAjustes->addWidget(texto_);
	connect(texto_, &QLineEdit::textChanged, this, [this](const QString &t) {
		ajustes_.setValue(u"patente/texto"_s, t);
		componer(!puesta_.isEmpty());
	});

	const auto lista = [this, enAjustes](const QString &rotulo, const QString &nombre, const char *clave, int si,
									 const QList<std::pair<QString, int>> &opciones) {
		auto *fila = new QHBoxLayout;
		auto *l = new QLabel(rotulo);
		l->setProperty("tenue", true);
		auto *c = new QComboBox;
		c->setObjectName(nombre);
		c->setFocusPolicy(Qt::NoFocus);
		for (const auto &[texto, valor] : opciones)
			c->addItem(texto, valor);
		const QString ruta = u"patente/"_s + QLatin1StringView(clave);
		c->setCurrentIndex(std::max(0, c->findData(ajustes_.value(ruta, si).toInt())));
		connect(c, &QComboBox::currentIndexChanged, this, [this, c, ruta] {
			ajustes_.setValue(ruta, c->currentData().toInt());
			componer(!puesta_.isEmpty());
			// Cambiar la duración con el aviso puesto cuenta desde ahora.
			if (c == duracion_ && !puesta_.isEmpty()) {
				const int s = duracion_->currentData().toInt();
				s ? fin_.start(s * 1000) : fin_.stop();
			}
		});
		fila->addWidget(l);
		fila->addWidget(c, 1);
		enAjustes->addLayout(fila);
		return c;
	};
	esquina_ = lista(u"Esquina"_s, u"esquina"_s, "esquina", 3,
					 {{u"Arriba izquierda"_s, 0}, {u"Arriba derecha"_s, 1}, {u"Abajo izquierda"_s, 2},
					  {u"Abajo derecha"_s, 3}});
	tamano_ = lista(u"Tamaño"_s, u"tamanoAviso"_s, "tamano", 1,
					{{u"Pequeño"_s, 0}, {u"Mediano"_s, 1}, {u"Grande"_s, 2}});
	duracion_ = lista(u"Dura"_s, u"duracion"_s, "duracion", 20,
					  {{u"10 segundos"_s, 10}, {u"20 segundos"_s, 20}, {u"30 segundos"_s, 30},
					   {u"1 minuto"_s, 60}, {u"2 minutos"_s, 120}, {u"Hasta quitarlo"_s, 0}});
	filas->addStretch();

	fin_.setSingleShot(true);
	connect(&fin_, &QTimer::timeout, this, [this] { quitar(); });
	auto *cada = new QTimer(this);
	connect(cada, &QTimer::timeout, this, [this] { actualizar(); });
	cada->start(250);
	plegar(false);
	componer(false);
	actualizar();
	mostrarPestana(0);
}

void PanelLateral::mostrarPestana(int cual)
{
	paginas_->setCurrentIndex(cual);
	for (int i = 0; i < pestanas_.size(); ++i)
		Estilo::marcar(pestanas_[i], "clase", i == cual ? u"claro"_s : QString());
	casillas_->setVisible(cual < paginaPatente_);
}

void PanelLateral::agregarPestana(const QString &texto, const QString &nombre, QWidget *pagina)
{
	auto *b = Estilo::boton(texto);
	b->setObjectName(nombre);
	const int cual = paginas_->addWidget(pagina);
	connect(b, &QPushButton::clicked, this, [this, cual] { mostrarPestana(cual); });
	// Antes del hueco y del botón de plegar.
	filaPestanas_->insertWidget(int(pestanas_.size()), b);
	pestanas_.append(b);
	// Con más pestañas hay que apretarlas para que quepan.
	for (QPushButton *p : std::as_const(pestanas_))
		p->setStyleSheet(QStringLiteral("padding-left: 5px; padding-right: 5px;"));
	filaPestanas_->setSpacing(2);
}

bool PanelLateral::hayEscrita() const
{
	const QString escrita = patente_->text().trimmed();
	return !escrita.isEmpty() && escrita.size() <= largoMaximo;
}

void PanelLateral::ponerSalidas(const QList<std::pair<QUuid, QString>> &salidas)
{
	if (salidas == salidas_)
		return;
	salidas_ = salidas;
	qDeleteAll(destinos_);
	destinos_.clear();
	const QStringList elegidas =
		ajustes_
			.value(u"letra/destinos"_s, QStringList{Salidas::youtube.toString(), Salidas::sala.toString()})
			.toStringList();
	auto *en = static_cast<QGridLayout *>(casillas_->layout());
	for (const auto &[id, nombre] : salidas) {
		auto *c = new QCheckBox(nombre);
		c->setToolTip(u"La letra va también a "_s + nombre);
		c->setObjectName(u"destino:"_s + id.toString(QUuid::WithoutBraces));
		c->setFocusPolicy(Qt::NoFocus);
		c->setProperty("salida", id);
		c->setChecked(elegidas.contains(id.toString()));
		connect(c, &QCheckBox::toggled, this, [this, id](bool si) {
			QStringList lista = ajustes_
									.value(u"letra/destinos"_s,
										   QStringList{Salidas::youtube.toString(), Salidas::sala.toString()})
									.toStringList();
			lista.removeAll(id.toString());
			if (si)
				lista.append(id.toString());
			ajustes_.setValue(u"letra/destinos"_s, lista);
			// Lo que está puesto se muda ahora mismo.
			if (dueno_)
				dueno_->repetir();
		});
		// De tres en tres, para que no quiten alto a la lista de partes.
		en->addWidget(c, int(destinos_.size()) / 3, int(destinos_.size()) % 3);
		destinos_.append(c);
	}
}

QList<QUuid> PanelLateral::destinos() const
{
	QList<QUuid> lista;
	for (const QCheckBox *c : destinos_)
		if (c->isChecked())
			lista.append(c->property("salida").toUuid());
	return lista;
}

void PanelLateral::pasoLetra(int sentido)
{
	if (dueno_)
		dueno_->paso(sentido);
}

void PanelLateral::abrir()
{
	if (!plegado_)
		return;
	plegar(false);
	if (alPlegar)
		alPlegar(false);
}

void PanelLateral::buscarHimno()
{
	abrir();
	mostrarPestana(0);
	himnos_->escribir();
}

void PanelLateral::actualizarLetras()
{
	himnos_->actualizar();
	biblia_->actualizar();
}

void PanelLateral::buscarVersiculo()
{
	abrir();
	mostrarPestana(1);
	biblia_->escribir();
}

void PanelLateral::soltarTeclado()
{
	QWidget *w = window()->focusWidget();
	if (w == patente_ || w == texto_) {
		w->clearFocus();
		window()->setFocus();
	}
}

void PanelLateral::plegar(bool plegado)
{
	plegado_ = plegado;
	abierto_->setVisible(!plegado);
	cerrado_->setVisible(plegado);
	setFixedWidth(plegado ? 40 : 270);
}

void PanelLateral::escribir()
{
	abrir();
	mostrarPestana(paginaPatente_);
	patente_->setFocus(Qt::ShortcutFocusReason);
	patente_->selectAll();
}

// La vista previa y, si «enSala», lo que está puesto.
void PanelLateral::componer(bool enSala)
{
	// Se llama mientras se arma el panel.
	if (!duracion_)
		return;
	const int tamano = tamano_->currentData().toInt();
	const QString escrita = patente_->text().trimmed();
	const QString vista = !escrita.isEmpty() ? escrita.left(largoMaximo) : u"ABC-123"_s;
	const QImage muestra = pintarAvisoPatente(texto_->text(), vista, tamano);
	vista_->setPixmap(QPixmap::fromImage(
		muestra.scaled(QSize(210, 48), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
	if (!enSala || puesta_.isEmpty())
		return;
	const QImage imagen = pintarAvisoPatente(texto_->text(), puesta_, tamano);
	const int esquina = esquina_->currentData().toInt();
	const QPoint donde(esquina % 2 ? 1920 - margen - imagen.width() : margen,
					   esquina / 2 ? 1080 - margen - imagen.height() : margen);
	motor_.avisoEnSala().poner(imagen, donde);
}

bool PanelLateral::mostrar()
{
	const QString motivo = ponerPatente(patente_->text().trimmed());
	error_->setText(motivo);
	error_->setVisible(!motivo.isEmpty());
	return motivo.isEmpty();
}

QString PanelLateral::mostrarRemota(const QString &patente)
{
	return ponerPatente(patente.simplified().toUpper());
}

QString PanelLateral::ponerPatente(const QString &patente)
{
	if (patente.isEmpty())
		return u"Escribe la patente."_s;
	if (patente.size() > largoMaximo)
		return u"Demasiado larga: como mucho %1 caracteres."_s.arg(largoMaximo);
	puesta_ = patente;
	recientes_.removeAll(patente);
	recientes_.prepend(patente);
	while (recientes_.size() > recientesMaximo)
		recientes_.removeLast();
	componer(true);
	const int segundos = duracion_->currentData().toInt();
	segundos ? fin_.start(segundos * 1000) : fin_.stop();
	actualizar();
	return {};
}

void PanelLateral::quitar()
{
	fin_.stop();
	puesta_.clear();
	motor_.avisoEnSala().quitar();
	actualizar();
}

qint64 PanelLateral::restanteMs() const
{
	if (puesta_.isEmpty())
		return 0;
	return fin_.isActive() ? fin_.remainingTime() : -1;
}

void PanelLateral::actualizar()
{
	const qint64 queda = restanteMs();
	restante_->setText(queda == 0  ? u"No hay aviso en la sala."_s
					   : queda < 0 ? u"En la sala hasta que lo quites."_s
								   : u"En la sala: quedan %1 s."_s.arg((queda + 999) / 1000));
	quitar_->setEnabled(queda != 0);
	sinSala_->setVisible(salaAbierta && !salaAbierta());
	for (int i = 0; i < usadas_.size(); ++i) {
		usadas_[i]->setVisible(i < recientes_.size());
		if (i < recientes_.size())
			usadas_[i]->setText(recientes_.at(i));
	}
}
