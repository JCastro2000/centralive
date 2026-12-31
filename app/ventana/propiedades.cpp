#include "propiedades.h"

#include "estilo.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFontDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>

#include <cmath>

using namespace Qt::StringLiterals;

namespace {

// libobs guarda los colores como ABGR.
QColor deObs(long long v)
{
	return QColor(int(v & 0xff), int((v >> 8) & 0xff), int((v >> 16) & 0xff), int((v >> 24) & 0xff));
}

long long aObs(const QColor &c)
{
	return (static_cast<long long>(c.alpha()) << 24) | (c.blue() << 16) | (c.green() << 8) | c.red();
}

QString texto(const char *s)
{
	const QString t = QString::fromUtf8(s);
	// El recorte del motor no trae traducido «Top».
	return t == u"Top"_s ? u"Arriba"_s : t;
}

} // namespace

obs_data_t *datosDe(obs_data_t *predeterminados, const QJsonObject &guardados)
{
	obs_data_t *datos = predeterminados ? predeterminados : obs_data_create();
	const QByteArray json = QJsonDocument(guardados).toJson(QJsonDocument::Compact);
	if (obs_data_t *encima = obs_data_create_from_json(json.constData())) {
		obs_data_apply(datos, encima);
		obs_data_release(encima);
	}
	return datos;
}

EditorPropiedades::EditorPropiedades(obs_properties_t *propiedades, obs_data_t *datos,
									 const QSet<QString> &ocultas, QWidget *parent)
	: QWidget(parent), propiedades_(propiedades), datos_(datos), ocultas_(ocultas)
{
	obs_data_addref(datos_);
	auto *todo = new QVBoxLayout(this);
	todo->setContentsMargins(0, 0, 0, 0);
	if (propiedades_)
		obs_properties_apply_settings(propiedades_, datos_);
	armar();
}

EditorPropiedades::~EditorPropiedades()
{
	obs_properties_destroy(propiedades_);
	obs_data_release(datos_);
}

QJsonObject EditorPropiedades::ajustes() const
{
	return QJsonDocument::fromJson(obs_data_get_json(datos_)).object();
}

void EditorPropiedades::soloActivas(const QSet<QString> &nombres)
{
	activas_ = nombres;
	soloAlgunas_ = true;
	armar();
}

void EditorPropiedades::armar()
{
	if (contenido_) {
		contenido_->hide();
		// Puede ser uno de sus controles quien pidió rehacer.
		contenido_->setObjectName({});
		contenido_->setParent(nullptr);
		contenido_->deleteLater();
	}
	contenido_ = new QWidget(this);
	auto *forma = new QFormLayout(contenido_);
	forma->setContentsMargins(0, 0, 0, 0);
	forma->setRowWrapPolicy(QFormLayout::WrapLongRows);
	for (obs_property_t *p = propiedades_ ? obs_properties_first(propiedades_) : nullptr; p; obs_property_next(&p))
		agregar(forma, p);
	if (!forma->rowCount())
		forma->addRow(new QLabel(u"No tiene opciones."_s));
	layout()->addWidget(contenido_);
}

void EditorPropiedades::cambiado(obs_property_t *propiedad)
{
	// Algunas opciones muestran, ocultan o rellenan otras.
	const bool rehacer = obs_property_modified(propiedad, datos_);
	if (alCambiar)
		alCambiar();
	if (rehacer)
		QMetaObject::invokeMethod(this, [this] { armar(); }, Qt::QueuedConnection);
}

void EditorPropiedades::agregar(QFormLayout *forma, obs_property_t *p)
{
	const char *clave = obs_property_name(p);
	const QString nombre = texto(clave);
	if (!obs_property_visible(p) || ocultas_.contains(nombre))
		return;
	const QString rotulo = texto(obs_property_description(p));
	const obs_property_type tipo = obs_property_get_type(p);
	QWidget *control = nullptr;
	bool conRotulo = true;

	switch (tipo) {
	case OBS_PROPERTY_BOOL: {
		auto *c = new QCheckBox(rotulo);
		c->setChecked(obs_data_get_bool(datos_, clave));
		connect(c, &QCheckBox::toggled, this, [this, p, clave](bool v) {
			obs_data_set_bool(datos_, clave, v);
			cambiado(p);
		});
		control = c;
		conRotulo = false;
		break;
	}
	case OBS_PROPERTY_INT: {
		auto *fila = new QWidget;
		auto *en = new QHBoxLayout(fila);
		en->setContentsMargins(0, 0, 0, 0);
		auto *n = new QSpinBox;
		n->setRange(obs_property_int_min(p), obs_property_int_max(p));
		n->setSingleStep(std::max(1, obs_property_int_step(p)));
		n->setSuffix(texto(obs_property_int_suffix(p)));
		n->setValue(int(obs_data_get_int(datos_, clave)));
		n->setObjectName(nombre);
		if (obs_property_int_type(p) == OBS_NUMBER_SLIDER) {
			auto *barra = new QSlider(Qt::Horizontal);
			barra->setRange(n->minimum(), n->maximum());
			barra->setValue(n->value());
			connect(barra, &QSlider::valueChanged, n, &QSpinBox::setValue);
			connect(n, &QSpinBox::valueChanged, barra, &QSlider::setValue);
			en->addWidget(barra, 1);
		}
		en->addWidget(n);
		connect(n, &QSpinBox::valueChanged, this, [this, p, clave](int v) {
			obs_data_set_int(datos_, clave, v);
			cambiado(p);
		});
		control = fila;
		break;
	}
	case OBS_PROPERTY_FLOAT: {
		auto *fila = new QWidget;
		auto *en = new QHBoxLayout(fila);
		en->setContentsMargins(0, 0, 0, 0);
		auto *n = new QDoubleSpinBox;
		const double minimo = obs_property_float_min(p);
		const double paso = obs_property_float_step(p) > 0 ? obs_property_float_step(p) : 0.01;
		n->setDecimals(std::clamp(int(std::ceil(-std::log10(paso))), 0, 4));
		n->setRange(minimo, obs_property_float_max(p));
		n->setSingleStep(paso);
		n->setSuffix(texto(obs_property_float_suffix(p)));
		n->setValue(obs_data_get_double(datos_, clave));
		n->setObjectName(nombre);
		if (obs_property_float_type(p) == OBS_NUMBER_SLIDER) {
			auto *barra = new QSlider(Qt::Horizontal);
			barra->setRange(0, int(std::lround((n->maximum() - minimo) / paso)));
			barra->setValue(int(std::lround((n->value() - minimo) / paso)));
			connect(barra, &QSlider::valueChanged, n, [n, minimo, paso](int v) { n->setValue(minimo + v * paso); });
			en->addWidget(barra, 1);
		}
		en->addWidget(n);
		connect(n, &QDoubleSpinBox::valueChanged, this, [this, p, clave](double v) {
			obs_data_set_double(datos_, clave, v);
			cambiado(p);
		});
		control = fila;
		break;
	}
	case OBS_PROPERTY_TEXT: {
		const obs_text_type clase = obs_property_text_type(p);
		const QString valor = texto(obs_data_get_string(datos_, clave));
		if (clase == OBS_TEXT_INFO) {
			auto *l = new QLabel(valor.isEmpty() ? rotulo : valor);
			l->setWordWrap(true);
			l->setProperty("tenue", true);
			control = l;
			conRotulo = !valor.isEmpty();
		} else if (clase == OBS_TEXT_MULTILINE) {
			auto *t = new QPlainTextEdit(valor);
			t->setFixedHeight(90);
			connect(t, &QPlainTextEdit::textChanged, this, [this, p, clave, t] {
				obs_data_set_string(datos_, clave, t->toPlainText().toUtf8().constData());
				cambiado(p);
			});
			control = t;
		} else {
			auto *t = new QLineEdit(valor);
			if (clase == OBS_TEXT_PASSWORD)
				t->setEchoMode(QLineEdit::Password);
			connect(t, &QLineEdit::textEdited, this, [this, p, clave](const QString &v) {
				obs_data_set_string(datos_, clave, v.toUtf8().constData());
				cambiado(p);
			});
			control = t;
		}
		break;
	}
	case OBS_PROPERTY_PATH: {
		auto *fila = new QWidget;
		auto *en = new QHBoxLayout(fila);
		en->setContentsMargins(0, 0, 0, 0);
		auto *ruta = new QLineEdit(texto(obs_data_get_string(datos_, clave)));
		ruta->setObjectName(nombre);
		auto *buscar = Estilo::boton(u"Buscar…"_s);
		en->addWidget(ruta, 1);
		en->addWidget(buscar);
		const auto poner = [this, p, clave, ruta] {
			obs_data_set_string(datos_, clave, ruta->text().toUtf8().constData());
			cambiado(p);
		};
		connect(ruta, &QLineEdit::editingFinished, this, poner);
		connect(buscar, &QPushButton::clicked, this, [this, p, ruta, poner] {
			const QString filtro = texto(obs_property_path_filter(p));
			const QString elegida =
				obs_property_path_type(p) == OBS_PATH_DIRECTORY
					? QFileDialog::getExistingDirectory(this, {}, ruta->text())
					: QFileDialog::getOpenFileName(this, {}, ruta->text(), filtro);
			if (!elegida.isEmpty()) {
				ruta->setText(elegida);
				poner();
			}
		});
		control = fila;
		break;
	}
	case OBS_PROPERTY_LIST: {
		auto *c = new QComboBox;
		const obs_combo_format formato = obs_property_list_format(p);
		for (size_t i = 0; i < obs_property_list_item_count(p); ++i) {
			QVariant valor;
			if (formato == OBS_COMBO_FORMAT_INT)
				valor = qlonglong(obs_property_list_item_int(p, i));
			else if (formato == OBS_COMBO_FORMAT_FLOAT)
				valor = obs_property_list_item_float(p, i);
			else if (formato == OBS_COMBO_FORMAT_BOOL)
				valor = obs_property_list_item_bool(p, i);
			else
				valor = texto(obs_property_list_item_string(p, i));
			c->addItem(texto(obs_property_list_item_name(p, i)), valor);
		}
		QVariant actual;
		if (formato == OBS_COMBO_FORMAT_INT)
			actual = qlonglong(obs_data_get_int(datos_, clave));
		else if (formato == OBS_COMBO_FORMAT_FLOAT)
			actual = obs_data_get_double(datos_, clave);
		else if (formato == OBS_COMBO_FORMAT_BOOL)
			actual = obs_data_get_bool(datos_, clave);
		else
			actual = texto(obs_data_get_string(datos_, clave));
		if (obs_property_list_type(p) == OBS_COMBO_TYPE_EDITABLE) {
			c->setEditable(true);
			const int i = c->findData(actual);
			c->setCurrentText(i >= 0 ? c->itemText(i) : actual.toString());
		} else {
			c->setCurrentIndex(c->findData(actual));
		}
		const auto poner = [this, p, clave, c, formato] {
			const int i = c->findText(c->currentText());
			const QVariant v = i >= 0 ? c->itemData(i) : QVariant(c->currentText());
			if (formato == OBS_COMBO_FORMAT_INT)
				obs_data_set_int(datos_, clave, v.toLongLong());
			else if (formato == OBS_COMBO_FORMAT_FLOAT)
				obs_data_set_double(datos_, clave, v.toDouble());
			else if (formato == OBS_COMBO_FORMAT_BOOL)
				obs_data_set_bool(datos_, clave, v.toBool());
			else
				obs_data_set_string(datos_, clave, v.toString().toUtf8().constData());
			cambiado(p);
		};
		connect(c, &QComboBox::currentTextChanged, this, poner);
		control = c;
		break;
	}
	case OBS_PROPERTY_COLOR:
	case OBS_PROPERTY_COLOR_ALPHA: {
		const bool alfa = tipo == OBS_PROPERTY_COLOR_ALPHA;
		auto *b = Estilo::boton(deObs(obs_data_get_int(datos_, clave)).name());
		connect(b, &QPushButton::clicked, this, [this, p, clave, b, alfa] {
			QColor antes = deObs(obs_data_get_int(datos_, clave));
			if (!alfa)
				antes.setAlpha(255);
			const QColor nuevo =
				elegirColor ? elegirColor(antes)
							: QColorDialog::getColor(antes, this, {},
													 alfa ? QColorDialog::ShowAlphaChannel
														  : QColorDialog::ColorDialogOptions{});
			if (!nuevo.isValid())
				return;
			obs_data_set_int(datos_, clave, aObs(nuevo));
			b->setText(nuevo.name());
			cambiado(p);
		});
		control = b;
		break;
	}
	case OBS_PROPERTY_BUTTON: {
		auto *b = Estilo::boton(rotulo);
		connect(b, &QPushButton::clicked, this, [this, p] {
			if (obs_property_button_clicked(p, nullptr))
				QMetaObject::invokeMethod(this, [this] { armar(); }, Qt::QueuedConnection);
		});
		control = b;
		conRotulo = false;
		break;
	}
	case OBS_PROPERTY_FONT: {
		obs_data_t *letra = obs_data_get_obj(datos_, clave);
		auto *b = Estilo::boton(u"%1 %2"_s.arg(texto(obs_data_get_string(letra, "face")))
									.arg(obs_data_get_int(letra, "size")));
		obs_data_release(letra);
		connect(b, &QPushButton::clicked, this, [this, p, clave, b] {
			obs_data_t *antes = obs_data_get_obj(datos_, clave);
			QFont fuente(texto(obs_data_get_string(antes, "face")));
			fuente.setPointSize(std::max(1, int(obs_data_get_int(antes, "size"))));
			obs_data_release(antes);
			bool bien = false;
			fuente = QFontDialog::getFont(&bien, fuente, this);
			if (!bien)
				return;
			obs_data_t *nueva = obs_data_create();
			obs_data_set_string(nueva, "face", fuente.family().toUtf8().constData());
			obs_data_set_string(nueva, "style", fuente.styleName().toUtf8().constData());
			obs_data_set_int(nueva, "size", fuente.pointSize());
			obs_data_set_int(nueva, "flags",
							 (fuente.bold() ? 1 : 0) | (fuente.italic() ? 2 : 0) |
								 (fuente.underline() ? 4 : 0) | (fuente.strikeOut() ? 8 : 0));
			obs_data_set_obj(datos_, clave, nueva);
			obs_data_release(nueva);
			b->setText(u"%1 %2"_s.arg(fuente.family()).arg(fuente.pointSize()));
			cambiado(p);
		});
		control = b;
		break;
	}
	case OBS_PROPERTY_EDITABLE_LIST: {
		auto *caja = new QWidget;
		auto *en = new QVBoxLayout(caja);
		en->setContentsMargins(0, 0, 0, 0);
		auto *lista = new QListWidget;
		lista->setFixedHeight(90);
		obs_data_array_t *valores = obs_data_get_array(datos_, clave);
		for (size_t i = 0; i < obs_data_array_count(valores); ++i) {
			obs_data_t *uno = obs_data_array_item(valores, i);
			lista->addItem(texto(obs_data_get_string(uno, "value")));
			obs_data_release(uno);
		}
		obs_data_array_release(valores);
		auto *nuevo = new QLineEdit;
		auto *fila = new QHBoxLayout;
		auto *poner = Estilo::boton(u"Agregar"_s);
		auto *quitar = Estilo::boton(u"Quitar"_s);
		fila->addWidget(nuevo, 1);
		fila->addWidget(poner);
		fila->addWidget(quitar);
		en->addWidget(lista);
		en->addLayout(fila);
		const auto guardar = [this, p, clave, lista] {
			obs_data_array_t *todos = obs_data_array_create();
			for (int i = 0; i < lista->count(); ++i) {
				obs_data_t *uno = obs_data_create();
				obs_data_set_string(uno, "value", lista->item(i)->text().toUtf8().constData());
				obs_data_array_push_back(todos, uno);
				obs_data_release(uno);
			}
			obs_data_set_array(datos_, clave, todos);
			obs_data_array_release(todos);
			cambiado(p);
		};
		connect(poner, &QPushButton::clicked, this, [lista, nuevo, guardar] {
			if (nuevo->text().isEmpty())
				return;
			lista->addItem(nuevo->text());
			nuevo->clear();
			guardar();
		});
		connect(quitar, &QPushButton::clicked, this, [lista, guardar] {
			delete lista->takeItem(lista->currentRow());
			guardar();
		});
		control = caja;
		break;
	}
	case OBS_PROPERTY_GROUP: {
		auto *caja = new QWidget;
		auto *dentro = new QFormLayout(caja);
		dentro->setContentsMargins(12, 0, 0, 0);
		dentro->setRowWrapPolicy(QFormLayout::WrapLongRows);
		obs_properties_t *grupo = obs_property_group_content(p);
		for (obs_property_t *hija = obs_properties_first(grupo); hija; obs_property_next(&hija))
			agregar(dentro, hija);
		if (obs_property_group_type(p) == OBS_GROUP_CHECKABLE) {
			auto *c = new QCheckBox(rotulo);
			c->setObjectName(nombre);
			c->setChecked(obs_data_get_bool(datos_, clave));
			caja->setEnabled(c->isChecked());
			connect(c, &QCheckBox::toggled, this, [this, p, clave, caja](bool v) {
				obs_data_set_bool(datos_, clave, v);
				caja->setEnabled(v);
				cambiado(p);
			});
			c->setEnabled(obs_property_enabled(p) && (!soloAlgunas_ || activas_.contains(nombre)));
			forma->addRow(c);
		} else {
			forma->addRow(new QLabel(rotulo));
		}
		forma->addRow(caja);
		return;
	}
	default:
		// Fracciones de cuadros: ningún módulo cargado las usa.
		control = new QLabel(u"Esta opción todavía no se puede cambiar aquí."_s);
		break;
	}

	if (control->objectName().isEmpty())
		control->setObjectName(nombre);
	control->setEnabled(obs_property_enabled(p) && (!soloAlgunas_ || activas_.contains(nombre)));
	const QString ayuda = texto(obs_property_long_description(p));
	control->setToolTip(ayuda);
	if (conRotulo)
		forma->addRow(rotulo, control);
	else
		forma->addRow(control);
}
