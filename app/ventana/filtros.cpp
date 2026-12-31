#include "filtros.h"

#include "estilo.h"
#include "propiedades.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QScrollArea>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace {

struct TipoFiltro {
	QString id;
	QString nombre;
};

// Los filtros que sirven para esa fuente.
QList<TipoFiltro> disponibles(obs_source_t *fuente)
{
	QList<TipoFiltro> lista;
	const uint32_t suyo = obs_source_get_output_flags(fuente);
	const char *id = nullptr;
	for (size_t i = 0; obs_enum_filter_types(i, &id); ++i) {
		const uint32_t f = obs_get_source_output_flags(id);
		if (f & (OBS_SOURCE_DEPRECATED | OBS_SOURCE_CAP_OBSOLETE | OBS_SOURCE_CAP_DISABLED))
			continue;
		if ((f & OBS_SOURCE_VIDEO) && !(suyo & OBS_SOURCE_VIDEO))
			continue;
		if ((f & OBS_SOURCE_AUDIO) && !(suyo & OBS_SOURCE_AUDIO))
			continue;
		if ((f & OBS_SOURCE_ASYNC) && !(suyo & OBS_SOURCE_ASYNC))
			continue;
		lista.append({QString::fromLatin1(id), QString::fromUtf8(obs_source_get_display_name(id))});
	}
	std::ranges::sort(lista, {}, &TipoFiltro::nombre);
	return lista;
}

QDialogButtonBox *aceptarCancelar(QDialog *dialogo)
{
	auto *botones = new QDialogButtonBox;
	botones->addButton(u"Aceptar"_s, QDialogButtonBox::AcceptRole);
	botones->addButton(u"Cancelar"_s, QDialogButtonBox::RejectRole);
	QObject::connect(botones, &QDialogButtonBox::accepted, dialogo, &QDialog::accept);
	QObject::connect(botones, &QDialogButtonBox::rejected, dialogo, &QDialog::reject);
	return botones;
}

} // namespace

bool editarFiltros(QWidget *parent, Motor &motor, const Dialogos &dialogos, const Entrada &entrada,
				   Contenido &contenido)
{
	obs_source_t *fuente = motor.fuenteDe(entrada.id);
	if (!fuente)
		return false;
	const QList<TipoFiltro> tipos = disponibles(fuente);
	obs_source_release(fuente);
	const Contenido antes = contenido;

	QDialog dialogo(parent);
	dialogo.setObjectName(u"filtros"_s);
	dialogo.setWindowTitle(u"Filtros de %1"_s.arg(entrada.nombre));
	dialogo.resize(720, 560);
	auto *todo = new QVBoxLayout(&dialogo);
	auto *centro = new QHBoxLayout;
	todo->addLayout(centro, 1);

	auto *izquierda = new QVBoxLayout;
	auto *lista = new QListWidget;
	lista->setObjectName(u"lista"_s);
	lista->setFixedWidth(280);
	izquierda->addWidget(lista, 1);
	auto *fila = new QHBoxLayout;
	auto *agregar = Estilo::boton(u"Agregar filtro"_s, "claro");
	agregar->setObjectName(u"agregar"_s);
	auto *subir = Estilo::boton(u"Subir"_s);
	auto *bajar = Estilo::boton(u"Bajar"_s);
	auto *quitar = Estilo::boton(u"Quitar"_s);
	izquierda->addWidget(agregar);
	for (QPushButton *b : {subir, bajar, quitar})
		fila->addWidget(b);
	izquierda->addLayout(fila);
	centro->addLayout(izquierda);

	auto *derecha = new QVBoxLayout;
	auto *zona = new QScrollArea;
	zona->setWidgetResizable(true);
	derecha->addWidget(zona, 1);
	auto *restablecer = Estilo::boton(u"Restablecer este filtro"_s);
	derecha->addWidget(restablecer);
	centro->addLayout(derecha, 1);
	auto *nota = new QLabel(u"Los cambios se ven al momento. Se aplican de arriba abajo."_s);
	nota->setProperty("tenue", true);
	todo->addWidget(nota);
	todo->addWidget(aceptarCancelar(&dialogo));

	const auto probar = [&] { motor.probarContenido(entrada.id, contenido); };

	const auto mostrar = [&](int i) {
		delete zona->takeWidget();
		for (QPushButton *b : {subir, bajar, quitar, restablecer})
			b->setEnabled(i >= 0);
		if (i < 0 || i >= contenido.filtros.size())
			return;
		const Filtro &filtro = contenido.filtros.at(i);
		const QByteArray tipo = filtro.tipo.toLatin1();
		obs_data_t *datos = datosDe(obs_get_source_defaults(tipo.constData()), filtro.ajustes);
		// Una instancia aparte solo para preguntar sus opciones.
		obs_source_t *muestra = obs_source_create_private(tipo.constData(), "muestra", datos);
		auto *editor = new EditorPropiedades(muestra ? obs_source_properties(muestra) : nullptr, datos);
		obs_source_release(muestra);
		obs_data_release(datos);
		editor->elegirColor = [&](const QColor &c) { return dialogos.color(&dialogo, u"Color"_s, c); };
		const QUuid id = filtro.id;
		editor->alCambiar = [&, editor, id] {
			for (Filtro &f : contenido.filtros)
				if (f.id == id)
					f.ajustes = editor->ajustes();
			probar();
		};
		zona->setWidget(editor);
	};

	const auto rellenar = [&](int elegido) {
		const QSignalBlocker sinAvisos(lista);
		lista->clear();
		for (const Filtro &f : contenido.filtros) {
			auto *item = new QListWidgetItem(f.nombre, lista);
			item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
			item->setCheckState(f.activo ? Qt::Checked : Qt::Unchecked);
		}
		lista->setCurrentRow(elegido);
		mostrar(elegido);
	};

	QObject::connect(lista, &QListWidget::currentRowChanged, &dialogo, mostrar);
	QObject::connect(lista, &QListWidget::itemChanged, &dialogo, [&](QListWidgetItem *item) {
		const int i = lista->row(item);
		if (i >= 0 && i < contenido.filtros.size()) {
			contenido.filtros[i].activo = item->checkState() == Qt::Checked;
			probar();
		}
	});
	auto *menu = new QMenu(&dialogo);
	menu->setObjectName(u"tiposDeFiltro"_s);
	for (const TipoFiltro &t : tipos)
		menu->addAction(t.nombre, &dialogo, [&, t] {
			QString nombre = t.nombre;
			for (int n = 2; std::ranges::any_of(contenido.filtros,
												[&](const Filtro &f) { return f.nombre == nombre; });
				 ++n)
				nombre = u"%1 %2"_s.arg(t.nombre).arg(n);
			contenido.filtros.append({QUuid::createUuid(), nombre, t.id, true, {}});
			probar();
			rellenar(int(contenido.filtros.size()) - 1);
		})->setData(t.id);
	QObject::connect(agregar, &QPushButton::clicked, &dialogo,
					 [&] { menu->popup(agregar->mapToGlobal(QPoint(0, agregar->height()))); });
	const auto mover = [&](int paso) {
		const int i = lista->currentRow();
		const int j = i + paso;
		if (i < 0 || j < 0 || j >= contenido.filtros.size())
			return;
		contenido.filtros.swapItemsAt(i, j);
		probar();
		rellenar(j);
	};
	QObject::connect(subir, &QPushButton::clicked, &dialogo, [&] { mover(-1); });
	QObject::connect(bajar, &QPushButton::clicked, &dialogo, [&] { mover(1); });
	QObject::connect(quitar, &QPushButton::clicked, &dialogo, [&] {
		const int i = lista->currentRow();
		if (i < 0)
			return;
		contenido.filtros.removeAt(i);
		probar();
		rellenar(std::min(i, int(contenido.filtros.size()) - 1));
	});
	QObject::connect(restablecer, &QPushButton::clicked, &dialogo, [&] {
		const int i = lista->currentRow();
		if (i < 0)
			return;
		contenido.filtros[i].ajustes = {};
		probar();
		mostrar(i);
	});
	rellenar(contenido.filtros.isEmpty() ? -1 : 0);

	const bool aceptado = dialogo.exec() == QDialog::Accepted;
	if (!aceptado)
		contenido = antes;
	// Vuelve a lo guardado; si se aceptó, la ventana lo guarda enseguida.
	motor.probarContenido(entrada.id, antes);
	return aceptado;
}

bool editarOpciones(QWidget *parent, Motor &motor, const Dialogos &dialogos, const Entrada &entrada,
					Contenido &contenido)
{
	obs_source_t *fuente = motor.fuenteDe(entrada.id);
	if (!fuente)
		return false;
	const Contenido antes = contenido;
	obs_data_t *datos = datosDe(obs_get_source_defaults(obs_source_get_id(fuente)), contenido.ajustes);

	// Lo que el programa maneja en otro sitio.
	static const QSet<QString> ocultas{
		u"is_local_file"_s,       u"local_file"_s,          u"input"_s,       u"input_format"_s,
		u"looping"_s,             u"restart_on_activate"_s, u"close_when_inactive"_s,
		u"clear_on_media_end"_s,  u"file"_s,                u"video_device_id"_s,
		u"text"_s,                u"read_from_file"_s,      u"color"_s,       u"width"_s,
		u"height"_s};
	QSet<QString> fuera = ocultas;
	// El color y el texto sí son opciones propias de un texto.
	if (entrada.contenido.tipo == TipoContenido::Texto) {
		fuera.remove(u"color"_s);
		fuera.remove(u"width"_s);
		fuera.remove(u"height"_s);
	}

	QDialog dialogo(parent);
	dialogo.setObjectName(u"opciones"_s);
	dialogo.setWindowTitle(u"Opciones avanzadas de %1"_s.arg(entrada.nombre));
	dialogo.resize(560, 600);
	auto *todo = new QVBoxLayout(&dialogo);
	auto *zona = new QScrollArea;
	zona->setWidgetResizable(true);
	auto *editor = new EditorPropiedades(obs_source_properties(fuente), datos, fuera);
	obs_data_release(datos);
	obs_source_release(fuente);
	editor->elegirColor = [&](const QColor &c) { return dialogos.color(&dialogo, u"Color"_s, c); };
	editor->alCambiar = [&, editor] {
		// Lo oculto no se guarda como ajuste.
		QJsonObject puestos = editor->ajustes();
		for (const QString &nombre : fuera)
			puestos.remove(nombre);
		contenido.ajustes = puestos;
		motor.probarContenido(entrada.id, contenido);
	};
	zona->setWidget(editor);
	todo->addWidget(zona, 1);
	todo->addWidget(aceptarCancelar(&dialogo));

	const bool aceptado = dialogo.exec() == QDialog::Accepted;
	if (!aceptado)
		contenido = antes;
	motor.probarContenido(entrada.id, antes);
	return aceptado;
}
