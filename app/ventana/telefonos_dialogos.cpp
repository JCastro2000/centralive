// Las dos ventanas de los teléfonos: sus ajustes y «Recibidos». Ninguna detiene el
// programa: se pueden dejar abiertas mientras sigue el culto.

#include "telefonos.h"

#include "estilo.h"
#include "qr.h"
#include "ventana.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QPainter>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace {

// Oscuro sobre blanco y con su margen, como lo espera la cámara del teléfono.
QPixmap dibujoQr(const QString &texto, int lado)
{
	const Qr qr = codigoQr(texto.toUtf8());
	if (!qr.lado)
		return {};
	const int punto = std::max(1, lado / (qr.lado + 8));
	QImage imagen((qr.lado + 8) * punto, (qr.lado + 8) * punto, QImage::Format_RGB32);
	imagen.fill(Qt::white);
	QPainter p(&imagen);
	for (int y = 0; y < qr.lado; ++y)
		for (int x = 0; x < qr.lado; ++x)
			if (qr.oscuro(x, y))
				p.fillRect((x + 4) * punto, (y + 4) * punto, punto, punto, Qt::black);
	return QPixmap::fromImage(imagen);
}

QLabel *etiqueta(const QString &texto, const char *nombre = "", bool tenue = false)
{
	auto *l = new QLabel(texto);
	l->setObjectName(QString::fromLatin1(nombre));
	l->setTextFormat(Qt::PlainText);
	l->setWordWrap(true);
	if (tenue)
		l->setProperty("tenue", true);
	return l;
}

QLabel *titulo(const QString &texto)
{
	QLabel *l = etiqueta(texto);
	l->setStyleSheet(u"font-size: 15px; font-weight: 700;"_s);
	return l;
}

QPushButton *boton(const QString &texto, const char *nombre, const char *clase = "")
{
	QPushButton *b = Estilo::boton(texto, clase);
	b->setObjectName(QString::fromLatin1(nombre));
	b->setAutoDefault(false);
	return b;
}

} // namespace

void Telefonos::mostrarAjustes()
{
	if (dialogoAjustes_) {
		pintarAjustes_();
		dialogoAjustes_->show();
		dialogoAjustes_->raise();
		return;
	}
	dialogoAjustes_ = std::make_unique<QDialog>(&ventana_);
	QDialog *d = dialogoAjustes_.get();
	d->setObjectName(u"ajustesTelefonos"_s);
	d->setWindowTitle(u"Teléfonos"_s);
	d->resize(860, 640);
	auto *columnas = new QHBoxLayout(d);
	columnas->setSpacing(24);

	// A la izquierda, lo que mira quien va a conectarse.
	auto *izquierda = new QVBoxLayout;
	auto *conmutar = boton(u"Encender"_s, "encenderTelefonos", "claro");
	auto *estadoTexto = etiqueta({}, "estadoTelefonos");
	auto *qr = new QLabel;
	qr->setObjectName(u"qrTelefonos"_s);
	qr->setAlignment(Qt::AlignCenter);
	qr->setMinimumSize(250, 250);
	auto *direccion = etiqueta({}, "direccionTelefonos");
	direccion->setAlignment(Qt::AlignCenter);
	direccion->setTextInteractionFlags(Qt::TextSelectableByMouse);
	direccion->setStyleSheet(u"font-size: 20px; font-weight: 700;"_s);
	auto *ayuda = etiqueta({}, "ayudaTelefonos", true);
	auto *redCombo = new QComboBox;
	redCombo->setObjectName(u"redTelefonos"_s);
	auto *puertoCaja = new QSpinBox;
	puertoCaja->setObjectName(u"puertoTelefonos"_s);
	puertoCaja->setRange(1024, 65535);
	puertoCaja->setValue(puerto());
	auto *enRed = new QHBoxLayout;
	enRed->addWidget(etiqueta(u"Red"_s));
	enRed->addWidget(redCombo, 1);
	enRed->addWidget(etiqueta(u"Puerto"_s));
	enRed->addWidget(puertoCaja);
	izquierda->addWidget(conmutar);
	izquierda->addWidget(estadoTexto);
	izquierda->addWidget(qr);
	izquierda->addWidget(direccion);
	izquierda->addWidget(ayuda);
	izquierda->addStretch();
	izquierda->addLayout(enRed);
	izquierda->addWidget(etiqueta(u"La conexión no va cifrada (no hay HTTPS): quien esté en la misma red podría ver "
								  u"lo que se envía y las claves. Úsalo solo en el Wi-Fi de confianza y apágalo al "
								  u"terminar. Desde los teléfonos no se llega a la configuración ni a la clave de "
								  u"transmisión."_s,
								  "sinHttps", true));
	columnas->addLayout(izquierda, 1);

	auto *derecha = new QVBoxLayout;
	derecha->addWidget(titulo(u"Claves"_s));
	auto *ayudante = new QLineEdit(clave(Acceso::Ayudante));
	ayudante->setObjectName(u"claveAyudante"_s);
	auto *operador = new QLineEdit(clave(Acceso::Operador));
	operador->setObjectName(u"claveOperador"_s);
	for (const auto &[texto, campo] : {std::pair{u"Ayudante: himnos, versículos, patente y envíos"_s, ayudante},
									   std::pair{u"Operador: además, la bóveda y las salidas"_s, operador}}) {
		campo->setMaxLength(64);
		derecha->addWidget(etiqueta(texto, "", true));
		derecha->addWidget(campo);
	}
	auto *enClaves = new QHBoxLayout;
	auto *generar = boton(u"Inventar otras"_s, "inventarClaves");
	auto *guardar = boton(u"Guardar claves"_s, "guardarClaves");
	enClaves->addWidget(generar);
	enClaves->addWidget(guardar);
	enClaves->addStretch();
	derecha->addLayout(enClaves);
	auto *errorClaves = etiqueta(u""_s, "errorClaves", true);
	derecha->addWidget(errorClaves);

	derecha->addWidget(titulo(u"Conectados"_s));
	auto *conectados = new QListWidget;
	conectados->setObjectName(u"conectados"_s);
	conectados->setMinimumHeight(90);
	derecha->addWidget(conectados, 1);
	auto *enConectados = new QHBoxLayout;
	auto *expulsar = boton(u"Expulsar"_s, "expulsar");
	auto *bloquear = boton(u"Bloquear"_s, "bloquear");
	auto *desbloquear = boton(u"Desbloquear todos"_s, "desbloquear");
	enConectados->addWidget(expulsar);
	enConectados->addWidget(bloquear);
	enConectados->addWidget(desbloquear);
	enConectados->addStretch();
	derecha->addLayout(enConectados);

	derecha->addWidget(titulo(u"Descarga de videos"_s));
	auto *herramientasTexto = etiqueta({}, "herramientas", true);
	derecha->addWidget(herramientasTexto);
	auto *enHerramientas = new QHBoxLayout;
	auto *instalar = boton(u"Instalar o actualizar"_s, "instalarHerramientas");
	auto *calidad = new QComboBox;
	calidad->setObjectName(u"calidad"_s);
	for (const int alto : {720, 1080, 1440})
		calidad->addItem(u"Hasta %1p"_s.arg(alto), alto);
	calidad->setCurrentIndex(std::max(0, calidad->findData(descargador_.calidad)));
	enHerramientas->addWidget(instalar);
	enHerramientas->addWidget(calidad);
	enHerramientas->addStretch();
	derecha->addLayout(enHerramientas);
	auto *revisar = new QCheckBox(u"Avisar si hay una versión nueva"_s);
	revisar->setChecked(ajustes_.value(u"telefonos/revisar"_s, true).toBool());
	derecha->addWidget(revisar);
	columnas->addLayout(derecha, 1);

	pintarAjustes_ = [=, this] {
		const bool encendido = servidor_->encendido();
		conmutar->setText(encendido ? u"Apagar"_s : u"Encender"_s);
		// Las claves que haya (la primera vez se inventan al encender), sin pisar lo que se escribe.
		for (const auto &[campo, rol] : {std::pair{ayudante, Acceso::Ayudante}, std::pair{operador, Acceso::Operador}})
			if (!campo->isModified() && campo->text() != clave(rol))
				campo->setText(clave(rol));
		estadoTexto->setText(encendido ? u"Encendido. Los teléfonos del mismo Wi-Fi pueden abrir esta dirección:"_s
									   : u"Apagado. Nadie puede conectarse."_s);
		const QString url = servidor_->direccion();
		qr->setPixmap(encendido ? dibujoQr(url, 250) : QPixmap());
		direccion->setText(url);
		// Si pasa el rato y no llega nadie, qué revisar.
		const bool nadie = encendido && !servidor_->visitas() && encendidoHace_.hasExpired(ayudaMs);
		ayuda->setText(
			!encendido ? u"Al encenderlo por primera vez, Windows pregunta por el cortafuegos: hay que marcar "
						 u"«Redes privadas» y pulsar «Permitir»."_s
			: nadie    ? u"Todavía no ha llegado ningún teléfono. Revisa: que esté en el mismo Wi-Fi que este PC y "
						 u"no en el de invitados (ahí los equipos no se ven); y el cortafuegos de Windows, que "
						 u"tiene que permitir «Transmisión» en redes privadas (si el Wi-Fi figura como red "
						 u"pública, cámbialo a privada)."_s
					   : u"Con la cámara del teléfono se lee el código; después se entra con una de las claves."_s);
		if (!redCombo->view()->isVisible()) {
			const QSignalBlocker quieto(redCombo);
			redCombo->clear();
			for (const Red &r : redes())
				redCombo->addItem(u"%1 (%2)"_s.arg(r.nombre, r.ip.toString()), r.ip.toString());
			redCombo->setCurrentIndex(std::max(0, redCombo->findData(red().toString())));
		}
		const QList<Conectado> lista = servidor_->conectados();
		const quint64 elegido = conectados->currentItem() ? conectados->currentItem()->data(Qt::UserRole).toULongLong() : 0;
		conectados->clear();
		for (const Conectado &c : lista) {
			auto *item = new QListWidgetItem(
				u"%1 · %2 · %3%4"_s.arg(c.nombre, nombreDeNivel(c.nivel), c.ip,
										c.vistoMs > 30'000 ? u" · sin conexión"_s : QString()),
				conectados);
			item->setData(Qt::UserRole, qulonglong(c.id));
			item->setData(Qt::UserRole + 1, c.ip);
			if (c.id == elegido)
				conectados->setCurrentItem(item);
		}
		desbloquear->setEnabled(!servidor_->bloqueados().isEmpty());
		const QString yt = herramientas_.versionInstalada(u"yt-dlp"_s);
		const QString deno = herramientas_.versionInstalada(u"deno"_s);
		QString texto = herramientas_.ytdlp().isEmpty() || herramientas_.deno().isEmpty()
							? u"Faltan yt-dlp o Deno (unos 70 MB de sus publicaciones oficiales en GitHub)."_s
							: u"Instalados: yt-dlp %1, Deno %2."_s.arg(yt, deno);
		if (!avisoHerramientas_.isEmpty())
			texto += u"\n"_s + avisoHerramientas_;
		texto += u"\nDescarga solo videos propios o que tengas permiso para usar."_s;
		herramientasTexto->setText(texto);
		instalar->setEnabled(!herramientas_.enMarcha() && !ventana_.motor().ocupado());
	};

	connect(conmutar, &QPushButton::clicked, d, [this, puertoCaja, estadoTexto] {
		if (servidor_->encendido()) {
			apagar();
			return;
		}
		// La primera vez se avisa antes de que aparezca la pregunta de Windows.
		if (!ajustes_.value(u"telefonos/avisado"_s, false).toBool()) {
			if (!ventana_.dialogos.confirmar(
					dialogoAjustes_.get(), u"Antes de encender"_s,
					u"Windows va a preguntar si permite las conexiones (cortafuegos). Marca «Redes privadas» y "
					u"pulsa «Permitir»; si no, los teléfonos no podrán abrir la página."_s,
					u"Entendido, encender"_s))
				return;
			ajustes_.setValue(u"telefonos/avisado"_s, true);
		}
		ponerPuerto(puertoCaja->value());
		const QString motivo = this->encender();
		pintarAjustes_();
		if (!motivo.isEmpty())
			estadoTexto->setText(motivo);
	});
	connect(redCombo, &QComboBox::activated, d, [this, redCombo] {
		ponerRed(redCombo->currentData().toString());
		pintarAjustes_();
	});
	connect(puertoCaja, &QSpinBox::editingFinished, d, [this, puertoCaja, estadoTexto] {
		if (puertoCaja->value() == puerto())
			return;
		ponerPuerto(puertoCaja->value());
		if (servidor_->encendido()) {
			const QString motivo = this->encender();
			pintarAjustes_();
			if (!motivo.isEmpty())
				estadoTexto->setText(motivo);
		}
	});
	connect(generar, &QPushButton::clicked, d, [=] {
		ayudante->setText(claveNueva());
		operador->setText(claveNueva());
		guardar->click();
	});
	connect(guardar, &QPushButton::clicked, d, [=, this] {
		const QString motivo = ponerClaves(ayudante->text(), operador->text());
		if (motivo.isEmpty()) {
			ayudante->setModified(false);
			operador->setModified(false);
		}
		errorClaves->setText(motivo.isEmpty() ? u"Guardadas. Quien estaba conectado tiene que volver a entrar."_s
											  : motivo);
		conectadosCambiaron();
	});
	connect(expulsar, &QPushButton::clicked, d, [this, conectados] {
		if (const QListWidgetItem *i = conectados->currentItem())
			servidor_->expulsar(i->data(Qt::UserRole).toULongLong());
		conectadosCambiaron();
	});
	connect(bloquear, &QPushButton::clicked, d, [this, conectados] {
		if (const QListWidgetItem *i = conectados->currentItem())
			servidor_->bloquear(i->data(Qt::UserRole + 1).toString());
		conectadosCambiaron();
	});
	connect(desbloquear, &QPushButton::clicked, d, [this] {
		for (const QString &ip : servidor_->bloqueados())
			servidor_->desbloquear(ip);
		pintarAjustes_();
	});
	connect(instalar, &QPushButton::clicked, d, [this] { instalarHerramientas(); });
	connect(calidad, &QComboBox::activated, d, [this, calidad] { ponerCalidad(calidad->currentData().toInt()); });
	connect(revisar, &QCheckBox::toggled, d, [this](bool si) { ajustes_.setValue(u"telefonos/revisar"_s, si); });

	auto *cada = new QTimer(d);
	connect(cada, &QTimer::timeout, d, [this, d] {
		if (d->isVisible())
			pintarAjustes_();
	});
	cada->start(2000);
	pintarAjustes_();
	d->show();
}

void Telefonos::mostrarRecibidos()
{
	if (dialogoRecibidos_) {
		pintarRecibidos_();
		dialogoRecibidos_->show();
		dialogoRecibidos_->raise();
		return;
	}
	dialogoRecibidos_ = std::make_unique<QDialog>(&ventana_);
	QDialog *d = dialogoRecibidos_.get();
	d->setObjectName(u"recibidosPanel"_s);
	d->setWindowTitle(u"Recibidos"_s);
	d->resize(620, 520);
	auto *todo = new QVBoxLayout(d);
	todo->addWidget(etiqueta(u"Nada de esto está al aire. «Aceptar» lo pasa a la bóveda; en un enlace, primero "
							 u"descarga el video (usa solo videos propios o autorizados). Ctrl+V pega aquí una foto o "
							 u"un enlace."_s,
							 "", true));
	auto *area = new QScrollArea;
	area->setWidgetResizable(true);
	auto *contenido = new QWidget;
	auto *filas = new QVBoxLayout(contenido);
	filas->setAlignment(Qt::AlignTop);
	area->setWidget(contenido);
	todo->addWidget(area, 1);

	// Las filas se rehacen solo si cambia qué hay o en qué estado está; el porcentaje se
	// pone al día en su sitio para no quitar los botones de debajo del ratón.
	auto huella = std::make_shared<QString>(u"-"_s);
	pintarRecibidos_ = [this, filas, contenido, huella] {
		QString ahora;
		for (const Recibido &r : recibidos_.lista()) {
			const Descarga *x = descargador_.buscar(r.id);
			ahora += r.id.toString() + (x ? QString::number(int(x->estado)) : QString()) + u';';
		}
		if (ahora != *huella) {
			*huella = ahora;
			for (QWidget *vieja : contenido->findChildren<QWidget *>(u"recibido"_s, Qt::FindDirectChildrenOnly)) {
				vieja->setObjectName({});
				vieja->hide();
				vieja->deleteLater();
			}
			for (QWidget *vieja : contenido->findChildren<QWidget *>(u"nada"_s, Qt::FindDirectChildrenOnly)) {
				vieja->setObjectName({});
				vieja->hide();
				vieja->deleteLater();
			}
			if (recibidos_.lista().isEmpty())
				filas->addWidget(etiqueta(u"No hay nada por revisar."_s, "nada", true));
			for (const Recibido &r : recibidos_.lista()) {
				auto *fila = new QFrame;
				fila->setObjectName(u"recibido"_s);
				fila->setProperty("id", r.id);
				fila->setStyleSheet(u"QFrame#recibido { background: #222328; border-radius: 6px; }"_s);
				auto *en = new QHBoxLayout(fila);
				auto *imagen = new QLabel;
				imagen->setFixedSize(112, 63);
				imagen->setAlignment(Qt::AlignCenter);
				imagen->setStyleSheet(u"background: black;"_s);
				if (r.tipo == Recibido::Tipo::Foto) {
					QImage i(r.archivo);
					if (!i.isNull())
						imagen->setPixmap(QPixmap::fromImage(
							i.scaled(imagen->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
				} else {
					imagen->setText(r.tipo == Recibido::Tipo::Video ? u"Video"_s : u"Enlace"_s);
				}
				en->addWidget(imagen);
				auto *textos = new QVBoxLayout;
				const Descarga *x = descargador_.buscar(r.id);
				const QString nombre = x && !x->titulo.isEmpty() ? x->titulo
									   : r.tipo == Recibido::Tipo::Enlace ? r.enlace.left(120)
									   : r.titulo.isEmpty()               ? u"Sin nombre"_s
																		  : r.titulo;
				textos->addWidget(etiqueta(nombre, "nombreRecibido"));
				textos->addWidget(etiqueta(u"De %1 · %2"_s.arg(r.quien, r.cuando.toString(u"HH:mm"_s)), "", true));
				QString aceptarTexto = r.tipo == Recibido::Tipo::Enlace ? u"Descargar"_s : u"Aceptar"_s;
				bool enCurso = false;
				if (x) {
					auto *progreso = new QProgressBar;
					progreso->setObjectName(u"progreso"_s);
					progreso->setTextVisible(false);
					progreso->setFixedHeight(8);
					auto *detalle = etiqueta({}, "detalle", true);
					textos->addWidget(progreso);
					textos->addWidget(detalle);
					enCurso = x->estado == Descarga::Estado::EnCola || x->estado == Descarga::Estado::Bajando ||
							  x->estado == Descarga::Estado::Uniendo;
					progreso->setVisible(enCurso);
					if (x->estado == Descarga::Estado::Fallo) {
						detalle->setText(x->error);
						aceptarTexto = u"Reintentar"_s;
					} else if (x->estado == Descarga::Estado::Cancelada) {
						detalle->setText(u"Cancelada."_s);
						aceptarTexto = u"Reintentar"_s;
					}
				}
				if (r.tipo == Recibido::Tipo::Foto) {
					// La foto del programa impreso: se lee y se revisa antes de agregar nada.
					auto *leer = boton(u"Leer como orden del culto"_s, "leerComoOrden");
					connect(leer, &QPushButton::clicked, fila, [this, id = r.id] { leerComoOrden(id); },
							Qt::QueuedConnection);
					textos->addWidget(leer, 0, Qt::AlignLeft);
				}
				en->addLayout(textos, 1);
				if (enCurso) {
					auto *cancelar = boton(u"Cancelar"_s, "cancelarDescarga");
					connect(cancelar, &QPushButton::clicked, fila,
							[this, id = r.id] { descargador_.cancelar(id); }, Qt::QueuedConnection);
					en->addWidget(cancelar);
				} else {
					auto *aceptarlo = boton(aceptarTexto, "aceptarRecibido", "claro");
					connect(aceptarlo, &QPushButton::clicked, fila, [this, id = r.id] { aceptar(id); },
							Qt::QueuedConnection);
					en->addWidget(aceptarlo);
				}
				auto *descartarlo = boton(u"Descartar"_s, "descartarRecibido");
				connect(descartarlo, &QPushButton::clicked, fila, [this, id = r.id] { descartar(id); },
						Qt::QueuedConnection);
				en->addWidget(descartarlo);
				filas->addWidget(fila);
			}
		}
		for (QFrame *fila : contenido->findChildren<QFrame *>(u"recibido"_s, Qt::FindDirectChildrenOnly)) {
			const Descarga *x = descargador_.buscar(fila->property("id").toUuid());
			auto *progreso = fila->findChild<QProgressBar *>(u"progreso"_s);
			auto *detalle = fila->findChild<QLabel *>(u"detalle"_s);
			if (!x || !progreso || !detalle)
				continue;
			if (x->estado == Descarga::Estado::EnCola) {
				progreso->setRange(0, 100);
				progreso->setValue(0);
				detalle->setText(u"En cola."_s);
			} else if (x->estado == Descarga::Estado::Uniendo) {
				progreso->setRange(0, 0);
				detalle->setText(u"Uniendo imagen y sonido…"_s);
			} else if (x->estado == Descarga::Estado::Bajando) {
				const int p = x->avance.porcentaje();
				progreso->setRange(0, p < 0 ? 0 : 100);
				progreso->setValue(std::max(0, p));
				QStringList partes{p < 0 ? u"Descargando…"_s : u"%1 %"_s.arg(p)};
				if (x->avance.total)
					partes.append(u"de %1 MB"_s.arg(x->avance.total / 1'000'000));
				if (x->avance.porSegundo > 0)
					partes.append(u"· "_s + textoDeVelocidad(x->avance.porSegundo));
				detalle->setText(partes.join(u' '));
			}
		}
		if (const qint64 libre = descargador_.discoLibre(recibidos_.carpeta()); libre >= 0)
			dialogoRecibidos_->setWindowTitle(u"Recibidos · %1 GB libres en el disco"_s.arg(libre / 1'000'000'000));
	};
	pintarRecibidos_();
	d->show();
}
