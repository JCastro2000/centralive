#include "canal_pagina.h"

#include "canal_dialogos.h"
#include "estilo.h"
#include "preparacion.h"
#include "ventana.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

PaginaCanal::PaginaCanal(Ventana &ventana)
	: ventana_(ventana), canal_(ventana.preparacion().canal()), copia_(canal_.ajustes())
{
	auto *en = new QVBoxLayout(this);
	en->setContentsMargins(0, 0, 0, 0);
	const auto panel = [en] {
		auto *f = new QFrame;
		f->setObjectName(u"panel"_s);
		en->addWidget(f);
		return f;
	};
	const auto boton = [](QBoxLayout *donde, const QString &texto, const QString &nombre) {
		auto *b = Estilo::boton(texto);
		b->setObjectName(nombre);
		donde->addWidget(b);
		return b;
	};

	auto *cuenta = new QHBoxLayout(panel());
	auto *textos = new QVBoxLayout;
	nombre_ = new QLabel;
	nombre_->setObjectName(u"nombreCanal"_s);
	nombre_->setTextFormat(Qt::PlainText);
	nombre_->setStyleSheet(u"font-weight: 700;"_s);
	estado_ = new QLabel;
	estado_->setObjectName(u"estadoCanal"_s);
	estado_->setWordWrap(true);
	estado_->setTextFormat(Qt::PlainText);
	textos->addWidget(nombre_);
	textos->addWidget(estado_);
	cuenta->addLayout(textos, 1);
	auto *guia = boton(cuenta, u"Guía paso a paso"_s, u"guiaCanalBoton"_s);
	importar_ = boton(cuenta, u"Importar archivo de Google…"_s, u"importarCliente"_s);
	conectar_ = boton(cuenta, u"Conectar"_s, u"conectarCanal"_s);
	desconectar_ = boton(cuenta, u"Desconectar"_s, u"desconectarCanal"_s);
	connect(guia, &QPushButton::clicked, this, [this] { mostrarGuiaCanal(window()); });
	connect(importar_, &QPushButton::clicked, this, [this] { importar(); });
	connect(conectar_, &QPushButton::clicked, this, [this] { conectar(); });
	connect(desconectar_, &QPushButton::clicked, this, [this] {
		if (!ventana_.dialogos.confirmar(window(), u"Desconectar el canal"_s,
										 u"Se anulará el permiso en Google y se borrará de este PC, junto con el "
										 u"archivo del cliente."_s,
										 u"Desconectar"_s))
			return;
		canal_.desconectar([esta = QPointer<PaginaCanal>(this)](const QString &aviso) {
			if (!esta)
				return;
			esta->copia_.preparar = false;
			esta->preparar_->setChecked(false);
			esta->pintarCanal();
			if (!aviso.isEmpty())
				esta->ventana_.dialogos.informar(esta->window(), u"Canal de YouTube"_s, aviso);
		});
	});

	auto *lista = new QVBoxLayout(panel());
	auto *arriba = new QHBoxLayout;
	auto *rotulo = new QLabel(u"Programas regulares"_s);
	rotulo->setStyleSheet(u"font-weight: 700;"_s);
	arriba->addWidget(rotulo);
	arriba->addStretch();
	auto *agregar = boton(arriba, u"Agregar programa"_s, u"agregarPrograma"_s);
	lista->addLayout(arriba);
	programas_ = new QVBoxLayout;
	lista->addLayout(programas_);
	connect(agregar, &QPushButton::clicked, this, [this] { editar(-1); });

	auto *formato = new QHBoxLayout(panel());
	formato->addWidget(new QLabel(u"Formato del título"_s));
	formato_ = new QLineEdit(copia_.formato);
	formato_->setObjectName(u"formatoTitulo"_s);
	formato->addWidget(formato_, 1);
	formato->addWidget(new QLabel(u"Fecha"_s));
	fecha_ = new QComboBox;
	fecha_->setObjectName(u"formatoFecha"_s);
	const QDate hoy = canal_.entorno().ahora().date();
	for (const Canal::FormatoFecha &f : Canal::formatosDeFecha())
		fecha_->addItem(Canal::escribirFecha(hoy, f.id), f.id);
	fecha_->setCurrentIndex(std::max(0, fecha_->findData(copia_.fecha)));
	formato->addWidget(fecha_);
	connect(formato_, &QLineEdit::textChanged, this, [this](const QString &t) {
		copia_.formato = t;
		pintarProgramas();
	});
	connect(fecha_, &QComboBox::currentIndexChanged, this, [this] {
		copia_.fecha = fecha_->currentData().toString();
		pintarProgramas();
	});

	auto *f = new QFormLayout(panel());
	preparar_ = new QCheckBox(u"Preparar YouTube al abrir"_s);
	preparar_->setObjectName(u"prepararYoutube"_s);
	preparar_->setChecked(copia_.preparar);
	f->addRow(preparar_);
	auto *que = new QLabel(u"En el horario de un programa, pone solo el título y la miniatura: en la transmisión que espera "
						   u"con tu clave o en la que se crea al transmitir. Otra que esté en vivo no se toca sin preguntarte."_s);
	que->setProperty("tenue", true);
	que->setWordWrap(true);
	f->addRow(que);
	sinTransmision_ = new QComboBox;
	sinTransmision_->setObjectName(u"sinTransmision"_s);
	sinTransmision_->addItem(u"Crearla al transmitir"_s, true);
	sinTransmision_->addItem(u"No crear"_s, false);
	sinTransmision_->setCurrentIndex(copia_.alTransmitir ? 0 : 1);
	f->addRow(u"Si no hay transmisión en espera"_s, sinTransmision_);
	mostrar_ = new QComboBox;
	mostrar_->setObjectName(u"mostrarLista"_s);
	mostrar_->addItem(u"Si hoy toca o algo falla"_s, u"auto"_s);
	mostrar_->addItem(u"Siempre"_s, u"siempre"_s);
	mostrar_->addItem(u"Solo si hoy toca"_s, u"toca"_s);
	mostrar_->addItem(u"Nunca"_s, u"nunca"_s);
	mostrar_->setCurrentIndex(std::max(0, mostrar_->findData(copia_.mostrar)));
	f->addRow(u"Mostrar la lista al abrir"_s, mostrar_);
	ninos_ = new QCheckBox(u"Las transmisiones que se creen son contenido hecho para niños"_s);
	ninos_->setObjectName(u"paraNinos"_s);
	ninos_->setChecked(copia_.paraNinos);
	f->addRow(ninos_);

	pintarCanal();
	pintarProgramas();
	auto *mirar = new QTimer(this);
	connect(mirar, &QTimer::timeout, this, [this] { pintarCanal(); });
	mirar->start(300);
}

void PaginaCanal::pintarCanal()
{
	const bool conectando = canal_.conectando();
	QString nombre, estado;
	if (canal_.conectado()) {
		nombre = canal_.nombreCanal().isEmpty() ? u"Canal conectado"_s : canal_.nombreCanal();
		estado = canal_.usuarioCanal().isEmpty() ? u"● Conectado"_s : u"● Conectado · "_s + canal_.usuarioCanal();
	} else if (canal_.caducado()) {
		nombre = canal_.nombreCanal();
		estado = u"El permiso caducó o se quitó."_s;
	} else if (conectando) {
		nombre = u"Esperando…"_s;
		estado = u"Termina de entrar en el navegador que se abrió."_s;
	} else {
		nombre = u"Sin conectar"_s;
		estado = canal_.hayCliente() ? u"Archivo de Google importado: falta conectar."_s
									 : u"Primero importa el archivo de Google (mira la guía)."_s;
	}
	const QString todo = nombre + estado + QString::number(canal_.hayCliente()) + QString::number(conectando);
	if (todo == pintado_)
		return;
	pintado_ = todo;
	nombre_->setText(nombre);
	estado_->setText(estado);
	importar_->setVisible(!canal_.conectado() && !conectando);
	conectar_->setVisible(!canal_.conectado());
	conectar_->setEnabled(canal_.hayCliente());
	conectar_->setText(conectando ? u"Cancelar"_s : canal_.caducado() ? u"Volver a conectar"_s : u"Conectar"_s);
	desconectar_->setVisible(canal_.conectado() || canal_.caducado());
}

void PaginaCanal::importar()
{
	const QString ruta = ventana_.dialogos.abrirArchivo(window(), u"Archivo del cliente de Google"_s,
														u"Archivo JSON (*.json)"_s);
	if (ruta.isEmpty())
		return;
	QFile f(ruta);
	const QString motivo = f.open(QIODevice::ReadOnly) && f.size() < 100000
							   ? canal_.importarCliente(f.readAll())
							   : u"No se pudo leer el archivo."_s;
	if (!motivo.isEmpty())
		ventana_.dialogos.informar(window(), u"Canal de YouTube"_s, motivo);
	pintarCanal();
}

void PaginaCanal::conectar()
{
	if (canal_.conectando()) {
		canal_.cancelarConexion();
		return;
	}
	canal_.conectar([esta = QPointer<PaginaCanal>(this)](const QString &motivo) {
		if (!esta)
			return;
		esta->pintarCanal();
		if (!motivo.isEmpty()) {
			esta->ventana_.dialogos.informar(esta->window(), u"Canal de YouTube"_s, motivo);
			return;
		}
		esta->copia_.preparar = true;
		esta->preparar_->setChecked(true);
		esta->ventana_.dialogos.informar(
			esta->window(), u"Canal conectado"_s,
			u"Conectado con «%1».\n\nQueda encendido «Preparar YouTube al abrir»: en el horario de cada programa "
			u"se cambiarán el título y la miniatura de la transmisión pública programada. Puedes apagarlo aquí."_s
				.arg(esta->canal_.nombreCanal()));
	});
	pintarCanal();
}

void PaginaCanal::pintarProgramas()
{
	while (QLayoutItem *item = programas_->takeAt(0)) {
		if (QWidget *w = item->widget()) {
			w->hide();
			w->setObjectName({});
			w->deleteLater();
		}
		delete item;
	}
	const QDate hoy = canal_.entorno().ahora().date();
	for (int i = 0; i < copia_.programas.size(); ++i) {
		const Canal::Programa &p = copia_.programas.at(i);
		auto *marco = new QFrame;
		marco->setObjectName(u"programa"_s);
		marco->setStyleSheet(u"#programa { background: #2c2e34; border: 1px solid #43464e; border-radius: 5px; }"_s);
		auto *fila = new QHBoxLayout(marco);
		auto *imagen = new QLabel(u"Sin miniatura"_s);
		imagen->setFixedSize(128, 72);
		imagen->setAlignment(Qt::AlignCenter);
		imagen->setStyleSheet(u"background: #101114; border-radius: 4px;"_s);
		if (const QPixmap m(canal_.rutaMiniatura(p.miniatura)); !m.isNull())
			imagen->setPixmap(m.scaled(imagen->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
		fila->addWidget(imagen);
		auto *textos = new QVBoxLayout;
		auto *etiqueta = new QLabel(Canal::etiqueta(p));
		etiqueta->setStyleSheet(u"font-weight: 700;"_s);
		const QDate fecha = hoy.addDays((p.dia - hoy.dayOfWeek() + 7) % 7);
		const QString titulo = Canal::titulo(copia_.formato, p.nombre, fecha, copia_.fecha);
		auto *vista = new QLabel(!p.completo() ? u"Falta el nombre o la miniatura: desactivado."_s
								 : !Canal::revisarTitulo(titulo).isEmpty() ? Canal::revisarTitulo(titulo)
																		   : titulo);
		vista->setObjectName(u"vistaPrevia"_s);
		vista->setTextFormat(Qt::PlainText);
		vista->setWordWrap(true);
		vista->setProperty("tenue", true);
		textos->addStretch();
		textos->addWidget(etiqueta);
		textos->addWidget(vista);
		textos->addStretch();
		fila->addLayout(textos, 1);
		const int desde = (p.hora.hour() * 60 + p.hora.minute() - p.antesMin + 1440) % 1440;
		auto *cuando = new QLabel(u"%1 · %2\nSe prepara desde las %3"_s.arg(
			Canal::nombreDelDia(p.dia), p.hora.toString(u"H:mm"_s), QTime(desde / 60, desde % 60).toString(u"H:mm"_s)));
		cuando->setProperty("tenue", true);
		fila->addWidget(cuando);
		auto *editarlo = Estilo::boton(u"Editar"_s);
		editarlo->setObjectName(u"editar_"_s + QString::number(i));
		fila->addWidget(editarlo);
		connect(editarlo, &QPushButton::clicked, this, [this, i] { editar(i); });
		programas_->addWidget(marco);
	}
}

void PaginaCanal::editar(int cual)
{
	Canal::Programa p;
	if (cual < 0) {
		p.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	} else {
		p = copia_.programas.at(cual);
	}
	const AlEditar que = editarPrograma(window(), ventana_, canal_, copia_, p, cual < 0);
	switch (que) {
	case AlEditar::Cancelar:
		return;
	case AlEditar::Guardar:
		if (cual < 0)
			copia_.programas.append(p);
		else
			copia_.programas[cual] = p;
		break;
	case AlEditar::Duplicar:
		copia_.programas[cual] = p;
		p.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
		copia_.programas.insert(cual + 1, p);
		break;
	case AlEditar::Quitar:
		copia_.programas.removeAt(cual);
		break;
	}
	pintarProgramas();
}

QString PaginaCanal::aplicar()
{
	// Los especiales se ponen desde la preparación: se conservan los de ahora.
	Canal::Ajustes a = copia_;
	a.especiales = canal_.ajustes().especiales;
	a.formato = formato_->text().trimmed().isEmpty() ? u"{programa} - {fecha}"_s : formato_->text().trimmed();
	a.preparar = preparar_->isChecked();
	a.alTransmitir = sinTransmision_->currentData().toBool();
	a.mostrar = mostrar_->currentData().toString();
	a.paraNinos = ninos_->isChecked();
	if (a == canal_.ajustes())
		return {};
	return canal_.ponerAjustes(a);
}
