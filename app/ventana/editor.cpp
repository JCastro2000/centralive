#include "editor.h"

#include "encajar.h"
#include "estilo.h"
#include "filtros.h"
#include "nuevos.h"

#include <graphics/graphics.h>
#include <graphics/vec4.h>

#include <QCheckBox>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QGridLayout>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QScrollArea>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace {

constexpr auto tipoEntrada = "application/x-transmision-entrada";
constexpr QRect todoElLienzo(0, 0, 1920, 1080);
// Lo que se acerca un borde para pegarse, y lo que hay que acertar a un asa, en
// píxeles de la pantalla.
constexpr double alcanceIman = 8;
constexpr double alcanceAsa = 9;
constexpr int asas[]{Izquierdo | Superior, Superior,   Derecho | Superior, Derecho,
					 Derecho | Inferior,   Inferior, Izquierdo | Inferior, Izquierdo};

QString nombreDeTipo(TipoContenido tipo)
{
	switch (tipo) {
	case TipoContenido::Camara:
		return u"Cámara"_s;
	case TipoContenido::Video:
		return u"Video"_s;
	case TipoContenido::Imagen:
		return u"Imagen"_s;
	case TipoContenido::Texto:
		return u"Texto"_s;
	case TipoContenido::Audio:
		return u"Audio"_s;
	case TipoContenido::Color:
		return u"Color"_s;
	default:
		return nombreDeTipoNuevo(tipo);
	}
}

QPointF puntoDeAsa(const QRect &caja, int giro, int lados)
{
	const double x = lados & Izquierdo ? -caja.width() / 2.0 : lados & Derecho ? caja.width() / 2.0 : 0;
	const double y = lados & Superior ? -caja.height() / 2.0 : lados & Inferior ? caja.height() / 2.0 : 0;
	return aLienzo(caja, giro, {x, y});
}

Pieza piezaNueva(const QString &nombre, TipoContenido tipo, const QString &dato,
				 const QRect &rectangulo = todoElLienzo)
{
	const Entrada e = nuevaEntrada(tipo, nombre, dato);
	return {QUuid::createUuid(), nombre, e.contenido, rectangulo, true, {}};
}

// Un texto se dibuja en un recuadro del tamaño de su pieza, para que no se encoja.
Pieza piezaDeTexto(const QString &texto, const QRect &rectangulo)
{
	Pieza p = piezaNueva(texto.section(u'\n', 0, 0).left(30), TipoContenido::Texto, texto, rectangulo);
	p.contenido.ajustes = {{u"extents_cx"_s, rectangulo.width()},
						   {u"extents_cy"_s, rectangulo.height()},
						   {u"font"_s, QJsonObject{{u"face"_s, u"Segoe UI"_s},
												   {u"size"_s, std::max(24, rectangulo.height() / 3)},
												   {u"flags"_s, 1}}}};
	return p;
}

// La pieza de una entrada de la bóveda, con filtros propios.
Pieza copiaDe(const Entrada &origen)
{
	Pieza p{QUuid::createUuid(), origen.nombre, origen.contenido, todoElLienzo, true, {}};
	for (Filtro &f : p.contenido.filtros)
		f.id = QUuid::createUuid();
	return p;
}

} // namespace

// ---- Plantillas ---------------------------------------------------------------

QStringList nombresDePlantillas()
{
	return {u"Cámara con letra abajo"_s, u"Dos cámaras"_s, u"Orador y lámina"_s};
}

QList<Pieza> piezasDePlantilla(const QString &nombre, const Proyecto &proyecto,
							   const QList<Motor::Camara> &camaras)
{
	// Primero las cámaras que ya están en la bóveda; luego las conectadas.
	QList<std::pair<QString, QString>> hay;
	for (const Entrada &e : proyecto.entradas())
		if (e.contenido.tipo == TipoContenido::Camara)
			hay.append({e.nombre, e.contenido.dato});
	for (const Motor::Camara &c : camaras)
		if (std::ranges::none_of(hay, [&](const auto &h) { return h.second == c.id; }))
			hay.append({c.nombre, c.id});
	const auto camara = [&hay](int i, const QRect &r) {
		const auto [nombreCamara, dato] = i < hay.size() ? hay.at(i)
														 : std::pair(u"Cámara %1"_s.arg(i + 1), QString());
		return piezaNueva(nombreCamara, TipoContenido::Camara, dato, r);
	};

	const int i = int(nombresDePlantillas().indexOf(nombre));
	if (i == 0)
		return {piezaDeTexto(u"Letra"_s, {0, 810, 1920, 270}), camara(0, todoElLienzo)};
	if (i == 1)
		return {camara(0, {0, 270, 960, 540}), camara(1, {960, 270, 960, 540}),
				piezaNueva(u"Fondo"_s, TipoContenido::Color, u"#10131a"_s)};
	if (i == 2)
		return {camara(0, {1296, 378, 576, 324}),
				piezaNueva(u"Lámina"_s, TipoContenido::Imagen, {}, {48, 189, 1200, 702}),
				piezaNueva(u"Fondo"_s, TipoContenido::Color, u"#17212f"_s)};
	return {};
}

// ---- Lienzo -------------------------------------------------------------------

LienzoEditor::LienzoEditor(Editor &editor, Motor &motor)
	: Pantalla([this, &motor] {
		  const float alto = margen * 1080.0f / 1920.0f;
		  gs_ortho(-margen, 1920.0f + margen, -alto, 1080.0f + alto, -100.0f, 100.0f);
		  const auto rectangulo = [](float x, float y, float w, float h, uint32_t color) {
			  gs_effect_t *solido = obs_get_base_effect(OBS_EFFECT_SOLID);
			  vec4 c;
			  vec4_from_rgba(&c, color);
			  gs_effect_set_vec4(gs_effect_get_param_by_name(solido, "color"), &c);
			  while (gs_effect_loop(solido, "Solid")) {
				  gs_matrix_push();
				  gs_matrix_translate3f(x, y, 0);
				  gs_draw_sprite(nullptr, 0, uint32_t(w), uint32_t(h));
				  gs_matrix_pop();
			  }
		  };
		  // El lienzo negro sobre un fondo gris, para ver dónde acaba.
		  rectangulo(-margen, -alto, 1920 + 2 * margen, 1080 + 2 * alto, 0xFF2A2624);
		  rectangulo(0, 0, 1920, 1080, 0xFF000000);
		  if (obs_source_t *escena = motor.fuenteEdicion()) {
			  gs_matrix_push();
			  gs_matrix_scale3f(1920.0f / motor.configuracion().baseAncho,
								1080.0f / motor.configuracion().baseAlto, 1.0f);
			  obs_source_video_render(escena);
			  gs_matrix_pop();
			  obs_source_release(escena);
		  }
		  pintarMarca();
	  }),
	  editor_(editor)
{
	setObjectName(u"lienzo"_s);
	// El fondo de la ventana (ABGR).
	ponerFondo(0xFF1C1817);
	setMinimumSize(480, 270);
	setMouseTracking(true);
	setAcceptDrops(true);
	setFocusPolicy(Qt::StrongFocus);
}

LienzoEditor::~LienzoEditor()
{
	// El dibujo usa lo de esta clase: antes de que se destruya.
	soltar();
}

void LienzoEditor::pintarMarca()
{
	const Marca m = marca();
	const float pixel = m.pixel;
	gs_effect_t *solido = obs_get_base_effect(OBS_EFFECT_SOLID);
	const auto pintar = [solido](QPointF centro, float w, float h, int giro, uint32_t color) {
		vec4 c;
		vec4_from_rgba(&c, color);
		gs_effect_set_vec4(gs_effect_get_param_by_name(solido, "color"), &c);
		while (gs_effect_loop(solido, "Solid")) {
			gs_matrix_push();
			gs_matrix_translate3f(float(centro.x()), float(centro.y()), 0);
			gs_matrix_rotaa4f(0, 0, 1, float(giro) * 3.14159265f / 180);
			gs_matrix_translate3f(-w / 2, -h / 2, 0);
			gs_draw_sprite(nullptr, 0, uint32_t(std::max(1.0f, w)), uint32_t(std::max(1.0f, h)));
			gs_matrix_pop();
		}
	};
	// Colores en ABGR.
	constexpr uint32_t ambar = 0xFF4FB1F0, verde = 0xFF6BD96B, gris = 0xFFB3ACA9, guia = 0xFFE040E0;
	const float grueso = 2 * pixel;
	for (const int x : m.guias.verticales)
		pintar({double(x), 540}, grueso, 1080, 0, guia);
	for (const int y : m.guias.horizontales)
		pintar({960, double(y)}, 1920, grueso, 0, guia);
	if (!m.hay)
		return;
	const uint32_t color = m.bloqueada ? gris : m.recortando ? verde : ambar;
	for (const int lado : {Izquierdo, Superior, Derecho, Inferior}) {
		const bool vertical = lado == Izquierdo || lado == Derecho;
		pintar(puntoDeAsa(m.caja, m.giro, lado), vertical ? grueso : float(m.caja.width()) + grueso,
			   vertical ? float(m.caja.height()) + grueso : grueso, m.giro, color);
	}
	if (m.bloqueada)
		return;
	for (const int asa : asas)
		pintar(puntoDeAsa(m.caja, m.giro, asa), 10 * pixel, 10 * pixel, m.giro, color);
}

QPointF LienzoEditor::aControl(const QPointF &punto) const
{
	const double escala = std::min(width() / 1920.0, height() / 1080.0);
	const double dentro = 1920.0 / (1920 + 2 * margen);
	const double alto = margen * 1080.0 / 1920;
	return {(width() - 1920 * escala) / 2 + (punto.x() + margen) * dentro * escala,
			(height() - 1080 * escala) / 2 + (punto.y() + alto) * dentro * escala};
}

QPointF LienzoEditor::aLienzo(const QPointF &posicion) const
{
	const QPointF cero = aControl({0, 0});
	const double porPixel = 1920.0 / (aControl({1920, 0}).x() - cero.x());
	return (posicion - cero) * porPixel;
}

void LienzoEditor::marcar(const Marca &marca)
{
	QMutexLocker bloqueo(&mutex_);
	marca_ = marca;
	// Aquí y no al dibujar, que va en otro hilo.
	marca_.pixel = float((1920.0 + 2 * margen) / std::max(1, width()));
}

LienzoEditor::Marca LienzoEditor::marca() const
{
	QMutexLocker bloqueo(&mutex_);
	return marca_;
}

void LienzoEditor::mousePressEvent(QMouseEvent *evento)
{
	if (evento->button() != Qt::LeftButton)
		return;
	setFocus();
	editor_.pulsar(aLienzo(evento->position()), evento->modifiers(), aLienzo({1, 0}).x() - aLienzo({0, 0}).x());
}

void LienzoEditor::mouseMoveEvent(QMouseEvent *evento)
{
	const QPointF punto = aLienzo(evento->position());
	const double pixel = aLienzo({1, 0}).x() - aLienzo({0, 0}).x();
	if (evento->buttons() & Qt::LeftButton)
		editor_.arrastrar(punto, evento->modifiers(), pixel);
	else
		setCursor(editor_.cursorEn(punto, evento->modifiers(), pixel));
}

void LienzoEditor::mouseReleaseEvent(QMouseEvent *evento)
{
	if (evento->button() == Qt::LeftButton)
		editor_.soltarRaton();
}

void LienzoEditor::mouseDoubleClickEvent(QMouseEvent *evento)
{
	if (evento->button() == Qt::LeftButton)
		editor_.dobleClic(aLienzo(evento->position()));
}

void LienzoEditor::dragEnterEvent(QDragEnterEvent *evento)
{
	if (evento->mimeData()->hasUrls() || evento->mimeData()->hasFormat(QLatin1StringView(tipoEntrada))) {
		evento->setDropAction(Qt::CopyAction);
		evento->accept();
	}
}

void LienzoEditor::dragMoveEvent(QDragMoveEvent *evento)
{
	evento->setDropAction(Qt::CopyAction);
	evento->accept();
}

void LienzoEditor::dropEvent(QDropEvent *evento)
{
	const QByteArray entrada = evento->mimeData()->data(QLatin1StringView(tipoEntrada));
	QStringList rutas;
	for (const QUrl &url : evento->mimeData()->urls())
		if (url.isLocalFile())
			rutas.append(url.toLocalFile());
	evento->setDropAction(Qt::CopyAction);
	evento->accept();
	if (!entrada.isEmpty())
		editor_.agregarDeBoveda(QUuid::fromString(QString::fromLatin1(entrada)));
	else
		editor_.agregarArchivos(rutas);
}

namespace {

// Las entradas de la bóveda, para arrastrarlas al lienzo.
class ListaDeBoveda : public QListWidget {
protected:
	QMimeData *mimeData(const QList<QListWidgetItem *> &elegidas) const override
	{
		auto *datos = new QMimeData;
		if (!elegidas.isEmpty())
			datos->setData(QLatin1StringView(tipoEntrada),
						   elegidas.first()->data(Qt::UserRole).toUuid().toString().toLatin1());
		return datos;
	}
	QStringList mimeTypes() const override { return {QLatin1StringView(tipoEntrada)}; }
};

QFrame *panel(int ancho)
{
	auto *f = new QFrame;
	f->setObjectName(u"panel"_s);
	f->setFixedWidth(ancho);
	return f;
}

QSpinBox *numero(int minimo, int maximo, const QString &nombre)
{
	auto *s = new QSpinBox;
	s->setRange(minimo, maximo);
	s->setObjectName(nombre);
	s->setKeyboardTracking(false);
	return s;
}

} // namespace

// ---- Editor -------------------------------------------------------------------

Editor::Editor(Motor &motor, Dialogos &dialogos, EntornoEditor entorno, const Entrada &composicion)
	: motor_(motor), dialogos_(dialogos), entorno_(std::move(entorno)), copia_(composicion), aplicada_(composicion)
{
	setObjectName(u"editor"_s);
	auto *todo = new QVBoxLayout(this);
	todo->setContentsMargins(12, 12, 12, 12);
	todo->setSpacing(12);
	todo->addWidget(armarCabecera());
	auto *fila = new QHBoxLayout;
	fila->setSpacing(12);
	fila->addWidget(armarLista());
	fila->addWidget(armarCentro(), 1);
	fila->addWidget(armarPropiedades());
	todo->addLayout(fila, 1);

	connect(&reloj_, &QTimer::timeout, this, [this] { vigilar(); });
	montaje_.setSingleShot(true);
	montaje_.setTimerType(Qt::PreciseTimer);
	connect(&montaje_, &QTimer::timeout, this, [this] {
		montar();
		refrescarPropiedades();
	});
	reloj_.start(100);
	montar();
	refrescar();
}

Editor::~Editor()
{
	soltar();
}

void Editor::soltar()
{
	reloj_.stop();
	montaje_.stop();
	lienzo_->soltar();
	motor_.editar(nullptr);
}

QWidget *Editor::armarCabecera()
{
	auto *barra = new QWidget;
	auto *fila = new QHBoxLayout(barra);
	fila->setContentsMargins(0, 0, 0, 0);
	auto *volver = Estilo::boton(u"Volver a la bóveda"_s);
	connect(volver, &QPushButton::clicked, this, [this] {
		if (puedeCerrar())
			entorno_.cerrar();
	});
	fila->addWidget(volver);
	titulo_ = new QLabel;
	titulo_->setObjectName(u"titulo"_s);
	titulo_->setTextFormat(Qt::PlainText);
	fila->addWidget(titulo_);
	estado_ = new QLabel;
	estado_->setObjectName(u"estadoEditor"_s);
	estado_->setProperty("tenue", true);
	fila->addWidget(estado_);
	fila->addStretch();

	auto *ajustes = Estilo::boton(u"Ajustes…"_s, "", u"Nombre, destino, qué pasa al terminar"_s);
	connect(ajustes, &QPushButton::clicked, this, [this] {
		Entrada e = copia_;
		if (editarEntrada(this, entorno_.proyecto(), dialogos_, e))
			cambiar([&e](Entrada &copia) { copia = e; });
	});
	fila->addWidget(ajustes);
	deshacer2_ = Estilo::botonIcono(Estilo::Icono::deshacer, u"Deshacer en el editor (Ctrl+Z)"_s);
	deshacer2_->setObjectName(u"deshacerEditor"_s);
	connect(deshacer2_, &QPushButton::clicked, this, [this] { deshacer(); });
	rehacer2_ = Estilo::botonIcono(Estilo::Icono::rehacer, u"Rehacer en el editor (Ctrl+Y)"_s);
	rehacer2_->setObjectName(u"rehacerEditor"_s);
	connect(rehacer2_, &QPushButton::clicked, this, [this] { rehacer(); });
	fila->addWidget(deshacer2_);
	fila->addWidget(rehacer2_);
	aplicar_ = Estilo::boton(u"Aplicar"_s, "claro", u"Guardar los cambios. Si está al aire, se ven"_s);
	connect(aplicar_, &QPushButton::clicked, this, [this] { aplicar(); });
	fila->addWidget(aplicar_);
	auto *previo = Estilo::boton(u"Previsualizar"_s, "previo", u"Aplicar y poner en el previo"_s);
	connect(previo, &QPushButton::clicked, this, [this] {
		if (aplicar())
			entorno_.previsualizar();
	});
	fila->addWidget(previo);
	auto *listo = Estilo::boton(u"Listo"_s, "claro", u"Aplicar y volver"_s);
	connect(listo, &QPushButton::clicked, this, [this] {
		if (aplicar())
			entorno_.cerrar();
	});
	fila->addWidget(listo);
	return barra;
}

QWidget *Editor::armarLista()
{
	QFrame *f = panel(270);
	auto *todo = new QVBoxLayout(f);
	auto *titulo = new QLabel(u"Piezas"_s);
	titulo->setObjectName(u"titulo"_s);
	todo->addWidget(titulo);
	lista_ = new QListWidget;
	lista_->setObjectName(u"piezas"_s);
	lista_->setDragDropMode(QAbstractItemView::InternalMove);
	connect(lista_, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *actual) {
		if (!llenando_ && actual)
			elegir(actual->data(Qt::UserRole).toUuid());
	});
	connect(lista_, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
		if (llenando_)
			return;
		const QUuid id = item->data(Qt::UserRole).toUuid();
		const bool visible = item->checkState() == Qt::Checked;
		// Después: el cambio vuelve a llenar la lista.
		QTimer::singleShot(0, this, [this, id, visible] {
			cambiar([&](Entrada &e) {
				for (Pieza &p : e.piezas)
					if (p.id == id)
						p.visible = visible;
			});
		});
	});
	// Al arrastrar, según el caso, la lista avisa de una forma u otra.
	const auto reordenada = [this] {
		if (!llenando_)
			QTimer::singleShot(0, this, [this] { ordenar(); });
	};
	connect(lista_->model(), &QAbstractItemModel::rowsMoved, this, reordenada);
	connect(lista_->model(), &QAbstractItemModel::rowsInserted, this, reordenada);
	todo->addWidget(lista_, 3);
	auto *nota = new QLabel(u"La de arriba tapa a las de abajo. Arrastra para cambiar el orden."_s);
	nota->setProperty("tenue", true);
	nota->setWordWrap(true);
	todo->addWidget(nota);

	auto *desde = new QLabel(u"Bóveda: arrastra al lienzo"_s);
	desde->setProperty("tenue", true);
	todo->addWidget(desde);
	boveda_ = new ListaDeBoveda;
	boveda_->setObjectName(u"bovedaEditor"_s);
	boveda_->setDragDropMode(QAbstractItemView::DragOnly);
	for (const Entrada &e : entorno_.proyecto().entradas()) {
		if (e.contenido.tipo == TipoContenido::Composicion)
			continue;
		auto *item = new QListWidgetItem(e.nombre, boveda_);
		item->setData(Qt::UserRole, e.id);
		item->setToolTip(nombreDeTipo(e.contenido.tipo));
	}
	connect(boveda_, &QListWidget::itemDoubleClicked, this,
			[this](QListWidgetItem *item) { agregarDeBoveda(item->data(Qt::UserRole).toUuid()); });
	todo->addWidget(boveda_, 2);

	auto *agregar = Estilo::boton(u"Agregar pieza"_s);
	armarMenuAgregar(agregar);
	todo->addWidget(agregar);
	return f;
}

void Editor::armarMenuAgregar(QPushButton *boton)
{
	auto *menu = new QMenu(this);
	menu->setObjectName(u"menuPieza"_s);
	menu->addAction(u"Archivo…"_s, this, [this] {
		agregarArchivos(dialogos_.abrirArchivos(this, u"Agregar piezas"_s, {}));
	});
	menu->addAction(u"Texto…"_s, this, [this] {
		const QString texto = dialogos_.texto(this, u"Texto"_s, {}, true);
		if (!texto.trimmed().isEmpty())
			agregarPieza(piezaDeTexto(texto, {0, 780, 1920, 300}));
	});
	menu->addAction(u"Color…"_s, this, [this] {
		const QColor color = dialogos_.color(this, u"Color"_s, Qt::black);
		if (color.isValid())
			agregarPieza(piezaNueva(u"Color"_s, TipoContenido::Color, color.name()));
	});
	for (const TipoContenido tipo : tiposNuevos())
		menu->addAction(nombreDeTipoNuevo(tipo) + u"…"_s, this, [this, tipo] {
			if (const auto nueva = crearDeTipo(this, dialogos_, tipo)) {
				Pieza p = copiaDe(*nueva);
				// Ocupan su lienzo entero: no hay tamaño propio que ajustar.
				agregarPieza(p);
				porAjustar_.remove(p.id);
			}
		});
	QMenu *camaras = menu->addMenu(u"Cámara"_s);
	connect(camaras, &QMenu::aboutToShow, this, [this, camaras] {
		camaras->clear();
		for (const Motor::Camara &c : dialogos_.camaras())
			camaras->addAction(c.nombre, this,
							   [this, c] { agregarPieza(piezaNueva(c.nombre, TipoContenido::Camara, c.id)); });
		if (camaras->isEmpty())
			camaras->addAction(u"No se encontró ninguna cámara"_s)->setEnabled(false);
	});
	menu->addSeparator();
	QMenu *plantillas = menu->addMenu(u"Cambiar todo por una plantilla"_s);
	for (const QString &nombre : nombresDePlantillas())
		plantillas->addAction(nombre, this, [this, nombre] { usarPlantilla(nombre); });
	connect(boton, &QPushButton::clicked, this,
			[boton, menu] { menu->popup(boton->mapToGlobal(QPoint(0, 0))); });
}

QWidget *Editor::armarCentro()
{
	auto *centro = new QWidget;
	auto *todo = new QVBoxLayout(centro);
	todo->setContentsMargins(0, 0, 0, 0);
	lienzo_ = new LienzoEditor(*this, motor_);
	todo->addWidget(lienzo_, 1);

	const auto boton = [this](QHBoxLayout *fila, const QString &texto, const QString &ayuda,
							  std::function<void()> hacer) {
		auto *b = Estilo::boton(texto, "", ayuda);
		connect(b, &QPushButton::clicked, this, std::move(hacer));
		fila->addWidget(b);
	};
	auto *ubicar1 = new QHBoxLayout;
	ubicar1->addWidget(new QLabel(u"Ubicar la pieza:"_s));
	boton(ubicar1, u"Pantalla completa"_s, {}, [this] { ubicar(todoElLienzo); });
	boton(ubicar1, u"Mitad izquierda"_s, {}, [this] { ubicar({0, 0, 960, 1080}); });
	boton(ubicar1, u"Mitad derecha"_s, {}, [this] { ubicar({960, 0, 960, 1080}); });
	boton(ubicar1, u"Esquina"_s, u"Cada clic pasa a la siguiente esquina"_s, [this] {
		const QRect esquinas[]{{1296, 708, 576, 324}, {48, 708, 576, 324}, {48, 48, 576, 324},
							   {1296, 48, 576, 324}};
		int siguiente = 0;
		if (const Pieza *p = pieza(elegida_))
			for (int i = 0; i < 4; ++i)
				if (p->rectangulo == esquinas[i])
					siguiente = (i + 1) % 4;
		ubicar(esquinas[siguiente]);
	});
	ubicar1->addStretch();
	todo->addLayout(ubicar1);

	auto *ubicar2 = new QHBoxLayout;
	boton(ubicar2, u"Ajustar"_s, u"Que quepa entera en el lienzo"_s, [this] {
		cambiarGeometria([this](Pieza &p) {
			const QSize tamano = contenidoDe(p);
			const bool tumbada = p.giro % 180 == 90;
			QSize visto = tumbada ? tamano.transposed() : tamano;
			QRect r = encajar(visto);
			if (r.isEmpty())
				r = todoElLienzo;
			const QSize final = tumbada ? r.size().transposed() : r.size();
			p.rectangulo = QRect(QPoint((1920 - final.width()) / 2, (1080 - final.height()) / 2), final);
			p.estirar = false;
		});
	});
	boton(ubicar2, u"Llenar"_s, u"Cubrir todo el lienzo sin deformar"_s, [this] {
		cambiarGeometria([this](Pieza &p) {
			const QSize tamano = contenidoDe(p);
			const bool tumbada = p.giro % 180 == 90;
			const QRect r = cubrir(tumbada ? tamano.transposed() : tamano);
			const QSize final = tumbada ? r.size().transposed() : r.size();
			p.rectangulo = QRect(QPoint((1920 - final.width()) / 2, (1080 - final.height()) / 2), final);
			p.estirar = false;
		});
	});
	boton(ubicar2, u"Centrar"_s, {}, [this] {
		cambiarGeometria([](Pieza &p) {
			p.rectangulo.moveTo((1920 - p.rectangulo.width()) / 2, (1080 - p.rectangulo.height()) / 2);
		});
	});
	boton(ubicar2, u"Girar 90°"_s, {}, [this] {
		cambiarGeometria([](Pieza &p) { p.giro = (p.giro + 90) % 360; });
	});
	boton(ubicar2, u"Voltear horizontal"_s, {}, [this] {
		cambiarPieza([](Pieza &p) { p.volteoHorizontal = !p.volteoHorizontal; });
	});
	boton(ubicar2, u"Voltear vertical"_s, {}, [this] {
		cambiarPieza([](Pieza &p) { p.volteoVertical = !p.volteoVertical; });
	});
	ubicar2->addStretch();
	todo->addLayout(ubicar2);
	auto *ayuda = new QLabel(u"Esquinas y lados cambian el tamaño (Mayús deforma, Alt recorta). "
							 u"Con Ctrl no se pega a las guías. Las flechas mueven de a 1, con Mayús de a 10."_s);
	ayuda->setProperty("tenue", true);
	ayuda->setWordWrap(true);
	todo->addWidget(ayuda);
	return centro;
}

QWidget *Editor::armarPropiedades()
{
	QFrame *f = panel(268);
	auto *fuera = new QVBoxLayout(f);
	auto *zona = new QScrollArea;
	zona->setWidgetResizable(true);
	zona->setFrameShape(QFrame::NoFrame);
	zona->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	propiedades_ = new QWidget;
	auto *todo = new QVBoxLayout(propiedades_);
	todo->setContentsMargins(0, 0, 4, 0);
	zona->setWidget(propiedades_);
	fuera->addWidget(zona);

	nombrePieza_ = new QLabel;
	nombrePieza_->setObjectName(u"titulo"_s);
	nombrePieza_->setTextFormat(Qt::PlainText);
	nombrePieza_->setWordWrap(true);
	todo->addWidget(nombrePieza_);
	auto *renombrar = Estilo::boton(u"Renombrar…"_s);
	connect(renombrar, &QPushButton::clicked, this, [this] {
		const Pieza *p = pieza(elegida_);
		if (!p)
			return;
		const QString nombre = dialogos_.texto(this, u"Nombre"_s, p->nombre, false).trimmed();
		if (!nombre.isEmpty())
			cambiarPieza([&nombre](Pieza &p) { p.nombre = nombre; });
	});
	todo->addWidget(renombrar);

	const auto fila = [todo](const QString &texto, QWidget *control) {
		auto *en = new QHBoxLayout;
		en->addWidget(new QLabel(texto), 1);
		control->setFixedWidth(100);
		en->addWidget(control);
		todo->addLayout(en);
	};
	const std::pair<QString, QString> medidas[]{{u"Posición horizontal"_s, u"x"_s},
												{u"Posición vertical"_s, u"y"_s},
												{u"Ancho"_s, u"ancho"_s},
												{u"Alto"_s, u"alto"_s},
												{u"Giro (grados)"_s, u"giro"_s}};
	for (int i = 0; i < 5; ++i) {
		medidas_[i] = numero(i == 2 || i == 3 ? 1 : -7680, i == 4 ? 359 : 7680, medidas[i].second);
		if (i == 4) {
			medidas_[i]->setMinimum(0);
			medidas_[i]->setWrapping(true);
		}
		fila(medidas[i].first, medidas_[i]);
		connect(medidas_[i], &QSpinBox::valueChanged, this, [this, i](int valor) {
			if (llenando_)
				return;
			cambiarGeometria([i, valor](Pieza &p) {
				QRect &r = p.rectangulo;
				if (i == 0)
					r.moveLeft(valor);
				else if (i == 1)
					r.moveTop(valor);
				else if (i == 4)
					p.giro = valor;
				else {
					// Sin deformar, la otra medida acompaña.
					const double razon = double(r.width()) / std::max(1, r.height());
					if (i == 2) {
						r.setWidth(valor);
						if (!p.estirar)
							r.setHeight(std::max(1, qRound(valor / razon)));
					} else {
						r.setHeight(valor);
						if (!p.estirar)
							r.setWidth(std::max(1, qRound(valor * razon)));
					}
				}
			});
		});
	}
	estirar_ = new QCheckBox(u"Deformar libremente"_s);
	connect(estirar_, &QCheckBox::toggled, this, [this](bool si) {
		if (!llenando_)
			cambiarGeometria([si](Pieza &p) { p.estirar = si; });
	});
	todo->addWidget(estirar_);

	recortar_ = Estilo::boton(u"Recortar con el ratón"_s, "", u"Las asas recortan en vez de cambiar el tamaño"_s);
	recortar_->setCheckable(true);
	connect(recortar_, &QPushButton::toggled, this, [this](bool si) {
		Estilo::marcar(recortar_, "activo", si ? u"sala"_s : QString());
		refrescarMarca();
	});
	todo->addWidget(recortar_);
	const std::pair<QString, QString> recortes[]{{u"Izq."_s, u"recorteIzquierda"_s},
												 {u"Arriba"_s, u"recorteArriba"_s},
												 {u"Der."_s, u"recorteDerecha"_s},
												 {u"Abajo"_s, u"recorteAbajo"_s}};
	auto *rejilla = new QGridLayout;
	todo->addLayout(rejilla);
	for (int i = 0; i < 4; ++i) {
		recortes_[i] = numero(0, 20000, recortes[i].second);
		recortes_[i]->setToolTip(u"Recorte, en píxeles del original"_s);
		rejilla->addWidget(new QLabel(recortes[i].first), i / 2, 2 * (i % 2));
		rejilla->addWidget(recortes_[i], i / 2, 2 * (i % 2) + 1);
		connect(recortes_[i], &QSpinBox::valueChanged, this, [this, i](int valor) {
			if (!llenando_)
				ponerRecorte(1 << i, valor);
		});
	}

	visible_ = new QCheckBox(u"Visible"_s);
	visible_->setObjectName(u"visible"_s);
	bloqueada_ = new QCheckBox(u"Bloqueada"_s);
	bloqueada_->setObjectName(u"bloqueada"_s);
	connect(visible_, &QCheckBox::toggled, this, [this](bool si) {
		if (!llenando_)
			cambiarPieza([si](Pieza &p) { p.visible = si; });
	});
	connect(bloqueada_, &QCheckBox::toggled, this, [this](bool si) {
		if (!llenando_)
			cambiarPieza([si](Pieza &p) { p.bloqueada = si; });
	});
	todo->addWidget(visible_);
	todo->addWidget(bloqueada_);

	filaSonido_ = new QWidget;
	auto *sonido = new QVBoxLayout(filaSonido_);
	sonido->setContentsMargins(0, 0, 0, 0);
	sonido_ = new QCheckBox(u"Con sonido"_s);
	repetir_ = new QCheckBox(u"Repetir"_s);
	volumen_ = numero(0, 100, u"volumen"_s);
	volumen_->setSuffix(u" %"_s);
	sonido->addWidget(sonido_);
	sonido->addWidget(repetir_);
	sonido->addWidget(volumen_);
	connect(sonido_, &QCheckBox::toggled, this, [this](bool si) {
		if (!llenando_)
			cambiarPieza([si](Pieza &p) { p.contenido.audio = si; });
	});
	connect(repetir_, &QCheckBox::toggled, this, [this](bool si) {
		if (!llenando_)
			cambiarPieza([si](Pieza &p) { p.contenido.repetir = si; });
	});
	connect(volumen_, &QSpinBox::valueChanged, this, [this](int valor) {
		if (!llenando_)
			cambiarPieza([valor](Pieza &p) { p.contenido.volumen = valor / 100.0; });
	});
	todo->addWidget(filaSonido_);

	contenido_ = Estilo::boton(u"Cambiar…"_s);
	contenido_->setObjectName(u"contenidoPieza"_s);
	connect(contenido_, &QPushButton::clicked, this, [this] { cambiarArchivo(); });
	todo->addWidget(contenido_);
	QHBoxLayout *pareja = nullptr;
	const auto boton = [this, todo, &pareja](const QString &texto, const QString &ayuda,
											 std::function<void()> hacer) {
		auto *b = Estilo::boton(texto, "", ayuda);
		connect(b, &QPushButton::clicked, this, std::move(hacer));
		// De dos en dos.
		if (!pareja || pareja->count() == 2)
			todo->addLayout(pareja = new QHBoxLayout);
		pareja->addWidget(b);
	};
	const auto conDialogo = [this](auto editar) {
		const Pieza *p = pieza(elegida_);
		if (!p)
			return;
		// Las ventanas de filtros y opciones trabajan con entradas.
		Entrada como;
		como.id = p->id;
		como.nombre = p->nombre;
		como.contenido = p->contenido;
		Contenido contenido = p->contenido;
		if (editar(this, motor_, dialogos_, como, contenido))
			cambiarPieza([&contenido](Pieza &p) { p.contenido = contenido; });
	};
	boton(u"Filtros…"_s, {}, [conDialogo] { conDialogo(editarFiltros); });
	boton(u"Opciones…"_s, {}, [conDialogo] { conDialogo(editarOpciones); });
	boton(u"Duplicar"_s, u"Ctrl+D"_s, [this] { duplicarElegida(); });
	boton(u"Quitar"_s, u"Quitar de la composición (Supr)"_s, [this] { quitarElegida(); });
	todo->addStretch();
	return f;
}

// ---- Piezas -------------------------------------------------------------------

int Editor::indice(const QUuid &id) const
{
	for (int i = 0; i < copia_.piezas.size(); ++i)
		if (copia_.piezas.at(i).id == id)
			return i;
	return -1;
}

const Pieza *Editor::pieza(const QUuid &id) const
{
	const int i = indice(id);
	return i < 0 ? nullptr : &copia_.piezas.at(i);
}

QSize Editor::contenidoDe(const Pieza &p) const
{
	const QSize fuente = motor_.tamanoPieza(p.id);
	return fuente.isEmpty() ? QSize() : trasRecorte(fuente, p.recorte);
}

QRect Editor::cajaDe(const Pieza &p) const
{
	return cajaVisible(p.rectangulo, contenidoDe(p), p.estirar || p.contenido.tipo == TipoContenido::Color);
}

QRect Editor::caja(const QUuid &id) const
{
	const Pieza *p = pieza(id);
	return p ? cajaDe(*p) : QRect();
}

int Editor::asaEn(const QPointF &punto, double pixel) const
{
	const Pieza *p = pieza(elegida_);
	if (!p || p->bloqueada || !p->visible || soloAudio(p->contenido))
		return 0;
	const QRect c = cajaDe(*p);
	// Las esquinas primero: en una pieza chica tapan a los lados.
	for (const int i : {0, 2, 4, 6, 1, 3, 5, 7}) {
		const QPointF d = punto - puntoDeAsa(c, p->giro, asas[i]);
		if (std::abs(d.x()) <= alcanceAsa * pixel && std::abs(d.y()) <= alcanceAsa * pixel)
			return asas[i];
	}
	return 0;
}

QUuid Editor::piezaEn(const QPointF &punto) const
{
	QUuid bloqueada;
	for (const Pieza &p : copia_.piezas) {
		if (!p.visible || soloAudio(p.contenido) || !contiene(cajaDe(p), p.giro, punto))
			continue;
		if (!p.bloqueada)
			return p.id;
		if (bloqueada.isNull())
			bloqueada = p.id;
	}
	return bloqueada;
}

QList<QRect> Editor::otrasCajas(const QUuid &sin) const
{
	QList<QRect> otras;
	for (const Pieza &p : copia_.piezas)
		if (p.id != sin && p.visible && !soloAudio(p.contenido))
			otras.append(envolvente(cajaDe(p), p.giro));
	return otras;
}

void Editor::elegir(const QUuid &id)
{
	if (elegida_ == id)
		return;
	elegida_ = id;
	refrescar();
}

void Editor::cambiar(const std::function<void(Entrada &)> &modificar)
{
	const Entrada antes = copia_;
	modificar(copia_);
	if (copia_ == antes) {
		refrescar();
		return;
	}
	deshacer_.append(antes);
	if (deshacer_.size() > 100)
		deshacer_.removeFirst();
	rehacer_.clear();
	montar();
	refrescar();
}

void Editor::cambiarPieza(const std::function<void(Pieza &)> &modificar)
{
	const int i = indice(elegida_);
	if (i >= 0)
		cambiar([&](Entrada &e) { modificar(e.piezas[i]); });
}

void Editor::cambiarGeometria(const std::function<void(Pieza &)> &modificar)
{
	cambiarPieza([&](Pieza &p) {
		const QRect antes = p.rectangulo;
		const QRect vista = cajaDe(p);
		const int giro = p.giro;
		const bool estirar = p.estirar;
		p.rectangulo = vista;
		modificar(p);
		// Si no se movió nada, el rectángulo queda como estaba.
		if (p.rectangulo == vista && p.giro == giro && p.estirar == estirar)
			p.rectangulo = antes;
	});
}

void Editor::ubicar(const QRect &rectangulo)
{
	cambiarPieza([&](Pieza &p) {
		p.rectangulo = rectangulo;
		p.giro = 0;
		p.estirar = false;
	});
}

void Editor::ponerRecorte(int lado, int valor)
{
	cambiarPieza([&](Pieza &p) {
		const QSize fuente = motor_.tamanoPieza(p.id);
		if (fuente.isEmpty())
			return;
		// El lado que se pide es el de la fuente; con volteo se ve en el contrario.
		const bool horizontal = lado == Izquierdo || lado == Derecho;
		const bool volteado = horizontal ? p.volteoHorizontal : p.volteoVertical;
		const int visto = !volteado ? lado
						  : lado == Izquierdo ? Derecho
						  : lado == Derecho   ? Izquierdo
						  : lado == Superior  ? Inferior
											  : Superior;
		const int actual = lado == Izquierdo ? p.recorte.left()
						   : lado == Superior ? p.recorte.top()
						   : lado == Derecho  ? p.recorte.right()
											  : p.recorte.bottom();
		const QRect c = cajaDe(p);
		const QSize queda = trasRecorte(fuente, p.recorte);
		const double escala = horizontal ? double(c.width()) / queda.width() : double(c.height()) / queda.height();
		// Hacia dentro desde ese lado, en el eje de la pieza y luego en el del lienzo.
		const double movido = (valor - actual) * escala * (visto == Izquierdo || visto == Superior ? 1 : -1);
		const QPointF local(horizontal ? movido : 0, horizontal ? 0 : movido);
		const QPointF delta = aLienzo(c, p.giro, local) - aLienzo(c, p.giro, {0, 0});
		const Recortado r = recortar(c, p.recorte, fuente, p.giro, p.volteoHorizontal, p.volteoVertical, visto,
									 delta);
		p.rectangulo = r.caja;
		p.recorte = r.recorte;
	});
}

void Editor::agregarPieza(Pieza nueva)
{
	const QUuid id = nueva.id;
	// Lo que trae su propio tamaño se ajusta solo; el resto ya viene colocado.
	if (nueva.rectangulo == todoElLienzo && nueva.contenido.tipo != TipoContenido::Color)
		porAjustar_.insert(id);
	// Arriba del todo, para que se vea.
	cambiar([&nueva](Entrada &e) { e.piezas.prepend(nueva); });
	elegir(id);
}

void Editor::agregarArchivos(const QStringList &rutas)
{
	// Las reglas de qué es cada archivo son las del núcleo.
	Proyecto prueba;
	const ResultadoVarios r = prueba.agregarArchivos(rutas);
	for (const QUuid &id : r.creadas) {
		const Entrada *e = prueba.buscar(id);
		if (e->contenido.tipo == TipoContenido::Presentacion)
			continue;
		agregarPieza(copiaDe(*e));
	}
	if (!r.rechazados.isEmpty()) {
		QStringList motivos;
		for (const Rechazo &no : r.rechazados)
			motivos.append(u"%1: %2"_s.arg(QFileInfo(no.ruta).fileName(), no.motivo));
		dialogos_.informar(this, u"No se pudieron agregar"_s, motivos.join(u'\n'));
	}
}

void Editor::agregarDeBoveda(const QUuid &id)
{
	const Entrada *e = entorno_.proyecto().buscar(id);
	if (e && e->contenido.tipo != TipoContenido::Composicion)
		agregarPieza(copiaDe(*e));
}

void Editor::quitarElegida()
{
	const int i = indice(elegida_);
	if (i < 0)
		return;
	cambiar([i](Entrada &e) { e.piezas.removeAt(i); });
	elegir(copia_.piezas.isEmpty() ? QUuid() : copia_.piezas.at(std::min<qsizetype>(i, copia_.piezas.size() - 1)).id);
}

void Editor::duplicarElegida()
{
	const int i = indice(elegida_);
	if (i < 0)
		return;
	Pieza copia = copia_.piezas.at(i);
	copia.id = QUuid::createUuid();
	for (Filtro &f : copia.contenido.filtros)
		f.id = QUuid::createUuid();
	copia.nombre += u" (copia)"_s;
	copia.rectangulo.translate(32, 32);
	copia.bloqueada = false;
	cambiar([&](Entrada &e) { e.piezas.insert(i, copia); });
	elegir(copia.id);
}

void Editor::ordenar()
{
	QList<Pieza> ordenadas;
	for (int i = 0; i < lista_->count(); ++i)
		if (const Pieza *p = pieza(lista_->item(i)->data(Qt::UserRole).toUuid()))
			ordenadas.append(*p);
	if (ordenadas.size() == copia_.piezas.size())
		cambiar([&](Entrada &e) { e.piezas = ordenadas; });
}

void Editor::usarPlantilla(const QString &nombre)
{
	const QList<Pieza> piezas = piezasDePlantilla(nombre, entorno_.proyecto(), dialogos_.camaras());
	if (!copia_.piezas.isEmpty() &&
		!dialogos_.confirmar(this, u"Plantilla"_s, u"Se quitan las piezas que hay. ¿Seguir?"_s, u"Usar plantilla"_s))
		return;
	cambiar([&piezas](Entrada &e) { e.piezas = piezas; });
	elegir(copia_.piezas.isEmpty() ? QUuid() : copia_.piezas.first().id);
}

void Editor::cambiarArchivo()
{
	const Pieza *p = pieza(elegida_);
	if (!p)
		return;
	const TipoContenido tipo = p->contenido.tipo;
	if (tieneVentanaPropia(tipo)) {
		Contenido contenido = p->contenido;
		if (editarContenidoDeTipo(this, dialogos_, contenido))
			cambiarPieza([&contenido](Pieza &p) { p.contenido = contenido; });
	} else if (tipo == TipoContenido::Texto) {
		editarTexto();
	} else if (tipo == TipoContenido::Color) {
		const QColor color = dialogos_.color(this, u"Color"_s, QColor(p->contenido.dato));
		if (color.isValid())
			cambiarPieza([&color](Pieza &p) { p.contenido.dato = color.name(); });
	} else if (tipo == TipoContenido::Camara) {
		auto *menu = new QMenu(this);
		menu->setObjectName(u"menuCamaras"_s);
		connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
		for (const Motor::Camara &c : dialogos_.camaras())
			menu->addAction(c.nombre, this,
							[this, c] { cambiarPieza([&c](Pieza &p) { p.contenido.dato = c.id; }); });
		if (menu->isEmpty())
			menu->addAction(u"No se encontró ninguna cámara"_s)->setEnabled(false);
		menu->popup(contenido_->mapToGlobal(QPoint(0, contenido_->height())));
	} else if (esArchivo(tipo)) {
		const QString ruta = dialogos_.abrirArchivo(this, u"Cambiar archivo"_s, filtroDeArchivos(tipo));
		if (ruta.isEmpty())
			return;
		if (!extensiones(tipo).contains(QFileInfo(ruta).suffix().toLower())) {
			dialogos_.informar(this, u"Cambiar archivo"_s, u"Ese archivo no es del tipo de la pieza."_s);
			return;
		}
		cambiarPieza([&ruta](Pieza &p) { p.contenido.dato = QFileInfo(ruta).absoluteFilePath(); });
	}
}

void Editor::editarTexto()
{
	const Pieza *p = pieza(elegida_);
	if (!p || p->contenido.tipo != TipoContenido::Texto)
		return;
	const QString texto = dialogos_.texto(this, u"Texto"_s, p->contenido.dato, true);
	if (!texto.trimmed().isEmpty())
		cambiarPieza([&texto](Pieza &p) { p.contenido.dato = texto; });
}

// ---- Ratón y teclado ----------------------------------------------------------

void Editor::pulsar(const QPointF &punto, Qt::KeyboardModifiers teclas, double pixel)
{
	asa_ = asaEn(punto, pixel);
	if (asa_) {
		modo_ = teclas & Qt::AltModifier || recortar_->isChecked() ? Modo::Recortar : Modo::Escalar;
	} else {
		elegir(piezaEn(punto));
		const Pieza *p = pieza(elegida_);
		modo_ = p && !p->bloqueada ? Modo::Mover : Modo::Nada;
	}
	origen_ = punto;
	antesDeArrastrar_ = copia_;
}

void Editor::arrastrar(const QPointF &punto, Qt::KeyboardModifiers teclas, double pixel)
{
	const int i = indice(elegida_);
	if (modo_ == Modo::Nada || i < 0)
		return;
	const QPointF delta = punto - origen_;
	// Un clic con el pulso flojo no mueve nada.
	if (copia_ == antesDeArrastrar_ && delta.manhattanLength() < 3 * pixel)
		return;
	copia_ = antesDeArrastrar_;
	Pieza &p = copia_.piezas[i];
	const QRect antes = cajaDe(p);
	const Guias guias = teclas & Qt::ControlModifier ? Guias() : guiasDe(otrasCajas(p.id));
	const int tolerancia = qRound(alcanceIman * pixel);
	Guias pegadas;
	p.rectangulo = antes;
	if (modo_ == Modo::Mover) {
		QRect movida = antes.translated(delta.toPoint());
		const Iman iman = imanar(envolvente(movida, p.giro), guias, tolerancia);
		p.rectangulo = movida.translated(iman.correccion);
		pegadas = iman.pegadas;
	} else {
		QPointF d = delta;
		if (p.giro == 0)
			d = imanarAsa(antes, asa_, d, guias, tolerancia, &pegadas);
		if (modo_ == Modo::Escalar) {
			const bool libre = teclas & Qt::ShiftModifier;
			if (libre)
				p.estirar = true;
			p.rectangulo = escalar(antes, p.giro, asa_, d, libre);
		} else {
			const QSize fuente = motor_.tamanoPieza(p.id);
			if (!fuente.isEmpty()) {
				const Recortado r = recortar(antes, p.recorte, fuente, p.giro, p.volteoHorizontal,
											 p.volteoVertical, asa_, d);
				p.rectangulo = r.caja;
				p.recorte = r.recorte;
			}
		}
	}
	refrescarMarca(pegadas);
	montarPronto();
}

void Editor::soltarRaton()
{
	if (modo_ == Modo::Nada)
		return;
	modo_ = Modo::Nada;
	if (montaje_.isActive())
		montar();
	if (copia_ != antesDeArrastrar_) {
		deshacer_.append(antesDeArrastrar_);
		rehacer_.clear();
	}
	refrescar();
}

void Editor::dobleClic(const QPointF &punto)
{
	elegir(piezaEn(punto));
	editarTexto();
}

Qt::CursorShape Editor::cursorEn(const QPointF &punto, Qt::KeyboardModifiers teclas, double pixel) const
{
	const int asa = asaEn(punto, pixel);
	if (asa) {
		if (teclas & Qt::AltModifier || recortar_->isChecked())
			return Qt::CrossCursor;
		if (asa == (Izquierdo | Superior) || asa == (Derecho | Inferior))
			return Qt::SizeFDiagCursor;
		if (asa == (Derecho | Superior) || asa == (Izquierdo | Inferior))
			return Qt::SizeBDiagCursor;
		return asa == Izquierdo || asa == Derecho ? Qt::SizeHorCursor : Qt::SizeVerCursor;
	}
	const Pieza *p = pieza(piezaEn(punto));
	return p && !p->bloqueada ? Qt::SizeAllCursor : Qt::ArrowCursor;
}

void Editor::keyPressEvent(QKeyEvent *evento)
{
	const int paso = evento->modifiers() & Qt::ShiftModifier ? 10 : 1;
	QPoint mover;
	switch (evento->key()) {
	case Qt::Key_Left:
		mover = {-paso, 0};
		break;
	case Qt::Key_Right:
		mover = {paso, 0};
		break;
	case Qt::Key_Up:
		mover = {0, -paso};
		break;
	case Qt::Key_Down:
		mover = {0, paso};
		break;
	case Qt::Key_Delete:
		quitarElegida();
		return;
	case Qt::Key_D:
		if (evento->modifiers() & Qt::ControlModifier) {
			duplicarElegida();
			return;
		}
		[[fallthrough]];
	default:
		QWidget::keyPressEvent(evento);
		return;
	}
	if (const Pieza *p = pieza(elegida_); p && !p->bloqueada)
		cambiarGeometria([mover](Pieza &p) { p.rectangulo.translate(mover); });
}

// ---- Deshacer y aplicar -------------------------------------------------------

void Editor::deshacer()
{
	if (deshacer_.isEmpty())
		return;
	rehacer_.append(copia_);
	copia_ = deshacer_.takeLast();
	montar();
	refrescar();
}

void Editor::rehacer()
{
	if (rehacer_.isEmpty())
		return;
	deshacer_.append(copia_);
	copia_ = rehacer_.takeLast();
	montar();
	refrescar();
}

bool Editor::aplicar()
{
	if (!hayCambios())
		return true;
	if (!entorno_.aplicar(copia_)) {
		dialogos_.informar(this, u"Aplicar"_s, u"No se pudieron guardar los cambios de la composición."_s);
		return false;
	}
	// El núcleo puede haber completado algún dato.
	if (const Entrada *e = entorno_.proyecto().buscar(copia_.id))
		copia_ = *e;
	aplicada_ = copia_;
	refrescar();
	return true;
}

bool Editor::puedeCerrar()
{
	if (!hayCambios())
		return true;
	const int r = dialogos_.elegir(this, u"Cambios sin aplicar"_s,
								   u"«%1» tiene cambios que no se aplicaron."_s.arg(copia_.nombre),
								   {u"Aplicar"_s, u"Descartar"_s, u"Seguir editando"_s});
	if (r == 0)
		return aplicar();
	return r == 1;
}

// ---- Pantalla -----------------------------------------------------------------

void Editor::montar()
{
	montaje_.stop();
	montado_.start();
	motor_.editar(&copia_);
}

void Editor::montarPronto()
{
	constexpr int cadaMs = 16;
	const qint64 pasado = montado_.isValid() ? montado_.elapsed() : cadaMs;
	if (pasado >= cadaMs) {
		montar();
		refrescarPropiedades();
	} else if (!montaje_.isActive()) {
		montaje_.start(int(cadaMs - pasado));
	}
}

void Editor::vigilar()
{
	// Cambiar la configuración de vídeo reabre las fuentes, también las de aquí.
	if (obs_source_t *escena = motor_.fuenteEdicion())
		obs_source_release(escena);
	else
		montar();
	// Al saberse el tamaño de lo recién agregado, se ajusta sin contar como un paso.
	bool cambio = false;
	for (Pieza &p : copia_.piezas) {
		if (!porAjustar_.contains(p.id) || p.rectangulo != todoElLienzo)
			continue;
		const QRect ajustado = encajar(motor_.tamanoPieza(p.id));
		if (ajustado.isEmpty())
			continue;
		porAjustar_.remove(p.id);
		cambio = cambio || ajustado != p.rectangulo;
		p.rectangulo = ajustado;
	}
	if (cambio && modo_ == Modo::Nada) {
		montar();
		refrescarPropiedades();
	}
	if (modo_ == Modo::Nada)
		refrescarMarca();
	const QString donde = entorno_.alAire();
	estado_->setText(u"Composición de %1 %2. %3"_s.arg(copia_.piezas.size())
						 .arg(copia_.piezas.size() == 1 ? u"pieza"_s : u"piezas"_s,
							  donde.isEmpty() ? u"No está al aire."_s
											  : u"Al aire en %1: los cambios se ven al aplicar."_s.arg(donde)));
}

void Editor::refrescar()
{
	if (!pieza(elegida_))
		elegida_ = QUuid();
	titulo_->setText(copia_.nombre);
	deshacer2_->setEnabled(!deshacer_.isEmpty());
	rehacer2_->setEnabled(!rehacer_.isEmpty());
	aplicar_->setEnabled(hayCambios());
	refrescarLista();
	refrescarPropiedades();
	refrescarMarca();
	vigilar();
}

void Editor::refrescarLista()
{
	llenando_ = true;
	lista_->clear();
	for (const Pieza &p : copia_.piezas) {
		QString texto = u"%1  ·  %2"_s.arg(p.nombre, nombreDeTipo(p.contenido.tipo));
		if (p.bloqueada)
			texto += u"  ·  bloqueada"_s;
		auto *item = new QListWidgetItem(texto, lista_);
		item->setData(Qt::UserRole, p.id);
		item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
		item->setCheckState(p.visible ? Qt::Checked : Qt::Unchecked);
		if (p.id == elegida_)
			lista_->setCurrentItem(item);
	}
	llenando_ = false;
}

void Editor::refrescarPropiedades()
{
	const Pieza *p = pieza(elegida_);
	propiedades_->setEnabled(p != nullptr);
	nombrePieza_->setText(p ? p->nombre : u"Ninguna pieza elegida"_s);
	if (!p)
		return;
	llenando_ = true;
	const QRect c = cajaDe(*p);
	const int medidas[]{c.x(), c.y(), c.width(), c.height(), p->giro};
	for (int i = 0; i < 5; ++i)
		medidas_[i]->setValue(medidas[i]);
	const int recortes[]{p->recorte.left(), p->recorte.top(), p->recorte.right(), p->recorte.bottom()};
	const bool conTamano = !motor_.tamanoPieza(p->id).isEmpty();
	for (int i = 0; i < 4; ++i) {
		recortes_[i]->setValue(recortes[i]);
		recortes_[i]->setEnabled(conTamano);
	}
	visible_->setChecked(p->visible);
	bloqueada_->setChecked(p->bloqueada);
	estirar_->setChecked(p->estirar);
	const TipoContenido tipo = p->contenido.tipo;
	const bool medio = tipo == TipoContenido::Video || tipo == TipoContenido::Audio ||
					   tipo == TipoContenido::Lista;
	repetir_->setVisible(esReproducible(tipo));
	const bool conSonido = medio || tipo == TipoContenido::Camara || tipo == TipoContenido::EntradaAudio ||
						   tipo == TipoContenido::CamaraRed;
	sonido_->setVisible(conSonido);
	filaSonido_->setVisible(esReproducible(tipo) || conSonido);
	volumen_->setVisible(conSonido);
	sonido_->setChecked(p->contenido.audio);
	repetir_->setChecked(p->contenido.repetir);
	volumen_->setValue(qRound(p->contenido.volumen * 100));
	contenido_->setVisible(esArchivo(tipo) || tipo == TipoContenido::Texto || tipo == TipoContenido::Color ||
						   tipo == TipoContenido::Camara || tieneVentanaPropia(tipo));
	contenido_->setText(tieneVentanaPropia(tipo)        ? u"Cambiar…"_s
						: tipo == TipoContenido::Texto    ? u"Cambiar texto…"_s
						: tipo == TipoContenido::Color  ? u"Cambiar color…"_s
						: tipo == TipoContenido::Camara ? u"Cambiar cámara"_s
														: u"Cambiar archivo…"_s);
	llenando_ = false;
}

void Editor::refrescarMarca(const Guias &guias)
{
	LienzoEditor::Marca m;
	m.guias = guias;
	if (const Pieza *p = pieza(elegida_); p && p->visible && !soloAudio(p->contenido)) {
		m.hay = true;
		m.caja = cajaDe(*p);
		m.giro = p->giro;
		m.bloqueada = p->bloqueada;
		m.recortando = recortar_->isChecked() || modo_ == Modo::Recortar;
	}
	lienzo_->marcar(m);
}
