#include "ventana.h"

#include "canal_youtube.h"
#include "cierres.h"
#include "preparacion.h"

#include "asistente.h"
#include "atajos.h"
#include "camara_control.h"
#include "camara_pagina.h"
#include "vista.h"
#include "clave.h"
#include "informe.h"
#include "culto_panel.h"
#include "patente.h"
#include "letra_panel.h"
#include "mando_control.h"
#include "biblia_panel.h"
#include "teclado.h"
#include "telefonos.h"
#include "tipos.h"

#include "clave.h"
#include "configurar.h"
#include "dialogos.h"
#include "editor.h"
#include "estilo.h"
#include "filtros.h"
#include "mezclador.h"
#include "nuevos.h"
#include "tipos.h"

#include <util/platform.h>

#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QCloseEvent>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QMenu>
#include <QResizeEvent>
#include <QSaveFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QSysInfo>
#include <QProgressDialog>
#include <QStorageInfo>
#include <QThread>
#include <QShortcut>
#include <QStackedWidget>
#include <QUrl>
#include <QSlider>
#include <QWidgetAction>
#include <QStandardPaths>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace {

const QString filtroProyecto = u"Proyecto de Centralive (*.json)"_s;

} // namespace

Ventana::Ventana(Motor &motor, const QString &configuracion)
	: motor_(motor), configuracion_(configuracion), ajustes_(configuracion + u"/ajustes.ini"_s, QSettings::IniFormat),
	  perfiles_(configuracion)
{
	setWindowTitle(u"Centralive"_s);
	estadoTransmision = [this] { return motor_.estadoTransmision(); };
	salidaSala_ = std::make_unique<SalidaSala>(motor_, this, ajustes_);
	conectarSalida(*salidaSala_);
	suspension_ = os_inhibit_sleep_create("Transmisión en curso");
	salidaSala_->alAviso = [this](const QString &texto) { avisar(texto); };
	salidaSala_->alCambiar = [this] { actualizar(); };
	procesador_ = os_cpu_usage_info_start();
	control_ = std::make_unique<ControlPtz>(
		motor_, EntornoPtz{[this] { return sesion_.get(); },
						   [this]() -> const Proyecto * { return proyecto_.get(); },
						   [this]() -> const Configuracion & { return config_; },
						   [this](const QString &texto) { avisar(texto); },
						   [this](const QJsonObject &seguimiento) {
							   Configuracion c = config_;
							   c.seguimiento = seguimiento;
							   if (c == config_)
								   return;
							   config_ = c;
							   if (const QString error = perfiles_.guardar(config_); !error.isEmpty())
								   avisar(error);
						   }});
	actualizador_ = std::make_unique<Actualizador>(configuracion, QStringLiteral(VERSION_PROGRAMA));
	actualizador_->ocupado = [this] { return motor_.ocupado(); };
	actualizador_->alCambiar = [this] {
		if (actualizador_->estado() == Actualizador::Estado::Disponible)
			fijarAviso({u"version"_s, u"Hay una versión nueva"_s,
						u"%1 Se descarga desde Configuración, Actualizaciones."_s.arg(actualizador_->texto()), false});
		else
			quitarAviso(u"version"_s);
	};
	asentarMidi_.setSingleShot(true);
	asentarMidi_.setInterval(600);
	connect(&asentarMidi_, &QTimer::timeout, this, [this] { asentarVolumenesMidi(); });
	preparacion_ = std::make_unique<Preparacion>(*this);
	armar();
	// Antes de que Qt mueva la vista a otra pantalla.
	connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this](QScreen *quitada) {
		if (vista_ && monitorVista_ == SalidaSala::identificador(quitada))
			cerrarVista();
	});
	usarPerfil();
	telefonos_ = std::make_unique<Telefonos>(*this, configuracion_, ajustes_);

	guardado_.setSingleShot(true);
	guardado_.setInterval(1500);
	connect(&guardado_, &QTimer::timeout, this, [this] { guardarAhora(); });
	avisoFin_.setSingleShot(true);
	connect(&avisoFin_, &QTimer::timeout, this, [this] { aviso_->clear(); });
	motor_.alCambiar = [this] { actualizar(); };
	motor_.alAviso = [this](const QString &texto) { avisar(texto); };
	motor_.alPaginaCaida = [this](const QString &nombre, const QUuid &id, bool recargada) {
		paginaCaida(nombre, id, recargada);
	};
	motor_.alDetenerse = [this](bool grabacion, const QString &motivo) {
		const QString hora = QDateTime::currentDateTime().toString(u"HH:mm"_s);
		if (grabacion) {
			fijarAviso({u"grabacion"_s, u"La grabación se detuvo a las %1"_s.arg(hora),
						motivo.isEmpty() ? u"Se detuvo sin que se pidiera."_s : motivo, true});
		} else {
			// Ya no hay nada que ofrecer al reabrir.
			ajustes_.setValue(u"transmitiendo"_s, false);
			fijarAviso({u"transmision"_s, u"La transmisión se detuvo a las %1"_s.arg(hora),
						u"No se pudo conectar o se perdió la conexión. %1"_s.arg(motivo), true});
		}
	};
}

Ventana::~Ventana()
{
	if (copia_) {
		cancelarCopia_ = true;
		copia_->wait();
		delete copia_;
	}
	// Los dibujos usan el motor, que vive más que la ventana.
	motor_.alCambiar = nullptr;
	motor_.alAviso = nullptr;
	motor_.alDetenerse = nullptr;
	midi_.reset();
	// Para la cámara que estuviera moviendo, antes de soltar nada de lo que usa.
	mando_.reset();
	motor_.alGuardarRepeticion = nullptr;
	motor_.alConvertir = nullptr;
	motor_.alPaginaCaida = nullptr;
	motor_.detenerTransmision();
	motor_.detenerGrabacion();
	// Usa el motor y la ventana: lo primero.
	preparacion_.reset();
	// Antes que nada: el servidor y las descargas piden cosas a la ventana.
	telefonos_.reset();
	// El orden usa la cámara: se suelta antes.
	culto_->reiniciar();
	// Lo primero de la cámara: al destruir el control se para.
	delete paginaCamara_;
	paginaCamara_ = nullptr;
	control_.reset();
	motor_.detenerRepeticion();
	motor_.detenerCamaraVirtual();
	delete asistente_;
	asistente_ = nullptr;
	delete vista_;
	vista_ = nullptr;
	delete ampliado_;
	quitarRetorno();
	// Al cerrarse, una salida ya no avisa: la ventana está a medio deshacer.
	salidaSala_->alCambiar = nullptr;
	for (SalidaSala *salida : std::as_const(otrasSalidas_))
		salida->alCambiar = nullptr;
	delete configurando_;
	configurando_ = nullptr;
	delete editor_;
	editor_ = nullptr;
	qDeleteAll(otrasSalidas_);
	otrasSalidas_.clear();
	salidaSala_.reset();
	for (Monitor *m : {previo_, youtube_, salaMonitor_})
		m->pantalla()->soltar();
	// Los temporizadores de los hijos usan la sesión.
	teclado_.reset();
	delete takeCentralWidget();
	motor_.avisoEnSala().quitar();
	motor_.quitarLetra();
	motor_.usar(nullptr);
	os_cpu_usage_info_destroy(procesador_);
	os_inhibit_sleep_destroy(suspension_);
}

void Ventana::armar()
{
	auto *fondo = new QWidget;
	fondo->setObjectName(u"fondo"_s);
	auto *todo = new QVBoxLayout(fondo);
	todo->setContentsMargins(0, 0, 0, 0);
	todo->setSpacing(0);
	armarMenuAgregar();
	todo->addWidget(armarBarra());

	bandaAlerta_ = new QFrame;
	bandaAlerta_->setObjectName(u"avisos"_s);
	auto *bandas = new QVBoxLayout(bandaAlerta_);
	bandas->setContentsMargins(0, 0, 0, 0);
	bandas->setSpacing(2);
	bandaAlerta_->hide();
	todo->addWidget(bandaAlerta_);

	auto *principal = new QWidget;
	auto *centro = new QVBoxLayout(principal);
	// Poco margen arriba y abajo: en una pantalla baja cada punto es de la bóveda.
	centro->setContentsMargins(12, 8, 12, 8);
	centro->setSpacing(8);
	QWidget *monitores = armarMonitores();
	// Lo que sobra o falta de alto es de la fila de abajo: la imagen no se aplasta.
	monitores->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
	centro->addWidget(monitores);

	AccionesBoveda acciones;
	acciones.previo = [this](const QUuid &id) { sesion_->ponerEnPrevio(id); };
	acciones.lanzarHabitual = [this](const QUuid &id) { sesion_->lanzar(id); };
	acciones.lanzar = [this](const QUuid &id, const Destinos &d) { sesion_->lanzar(id, d); };
	acciones.detenerAudio = [this](const QUuid &id) { sesion_->detenerAudio(id); };
	acciones.sonido = [this](const QUuid &id) {
		cambiar(u"Sonido"_s, [&id](Proyecto &p) {
			if (const Entrada *e = p.buscar(id)) {
				Entrada otra = *e;
				otra.contenido.audio = !otra.contenido.audio;
				p.actualizar(otra);
			}
		});
	};
	acciones.repetir = [this](const QUuid &id) {
		cambiar(u"Repetir"_s, [&id](Proyecto &p) {
			if (const Entrada *e = p.buscar(id)) {
				Entrada otra = *e;
				otra.contenido.repetir = !otra.contenido.repetir;
				p.actualizar(otra);
			}
		});
	};
	acciones.ajustes = [this](const QUuid &id) { abrirEntrada(id); };
	acciones.nuevaComposicion = [this] { nuevaComposicion(); };
	acciones.quitar = [this](const QUuid &id) { quitar(id); };
	acciones.menu = [this](const QUuid &id, const QPoint &punto) { menuEntrada(id, punto); };
	acciones.volumen = [this](const QUuid &id, const QPoint &punto) { menuVolumen(id, punto); };
	acciones.mover = [this](const QUuid &id, int posicion) {
		cambiar(u"Mover"_s, [&](Proyecto &p) { p.mover(id, posicion); });
	};
	acciones.archivos = [this](const QStringList &rutas) { agregarArchivos(rutas); };
	acciones.verTodo = [this] { abrirVista(); };
	acciones.tamano = [this](int tamano) { ajustes_.setValue(u"recuadros"_s, tamano); };
	acciones.alto = [this] { ajustarAlto(); };
	boveda_ = new Boveda(motor_, std::move(acciones), menuAgregar_);
	boveda_->ponerTamano(ajustes_.value(u"recuadros"_s, 1).toInt());
	AccionesMezclador deAudio;
	deAudio.cambiar = [this](const QString &accion, const std::function<void(Proyecto &)> &f) { cambiar(accion, f); };
	deAudio.ajustes = [this](const QUuid &id) { abrirEntrada(id); };
	deAudio.filtros = [this](const QUuid &id) { abrirFiltros(id); };
	deAudio.plegado = [this](bool plegado) { ajustes_.setValue(u"mezcladorPlegado"_s, plegado); };
	mezclador_ = new Mezclador(motor_, std::move(deAudio));
	mezclador_->plegar(ajustes_.value(u"mezcladorPlegado"_s, false).toBool());
	auto *abajo = new QHBoxLayout;
	abajo->setSpacing(12);
	// Los teléfonos van aquí, junto a lo que mandan: la barra de arriba no tiene sitio.
	botonTelefonos_ = Estilo::botonIcono(Estilo::Icono::telefono, u"Teléfonos: apagado"_s);
	botonTelefonos_->setObjectName(u"telefonos"_s);
	connect(botonTelefonos_, &QPushButton::clicked, this, [this] { telefonos_->mostrarAjustes(); });
	boveda_->ponerBoton(botonTelefonos_);
	botonRecibidos_ = Estilo::boton(u"Recibidos"_s, "", u"Lo enviado desde los teléfonos o pegado con Ctrl+V"_s);
	botonRecibidos_->setObjectName(u"recibidos"_s);
	connect(botonRecibidos_, &QPushButton::clicked, this, [this] { telefonos_->mostrarRecibidos(); });
	boveda_->ponerBoton(botonRecibidos_);
	// En un campo de texto, Ctrl+V sigue pegando ahí.
	auto *pegar = new QShortcut(QKeySequence::Paste, this);
	pegar->setContext(Qt::WindowShortcut);
	connect(pegar, &QShortcut::activated, this, [this] {
		if (!editor_ && pantallas_->currentIndex() == 0 && !preparacion_->abierta())
			telefonos_->pegar();
	});
	abajo->addWidget(boveda_, 1);
	lateral_ = new PanelLateral(motor_, ajustes_, configuracion_, dialogos);
	lateral_->salaAbierta = [this] { return salidaSala_ && salidaSala_->visible(); };
	lateral_->alPlegar = [this](bool plegado) { ajustes_.setValue(u"lateralPlegado"_s, plegado); };
	lateral_->plegar(ajustes_.value(u"lateralPlegado"_s, false).toBool());
	abajo->addWidget(lateral_);
	culto_ = new PanelCulto({motor_, *lateral_, dialogos,
							 [this]() -> const Proyecto & { return *proyecto_; },
							 [this]() -> Sesion & { return *sesion_; },
							 [this](const QString &accion, const std::function<void(Proyecto &)> &f) { cambiar(accion, f); },
							 [this](bool grabar) {
								 QString motivo;
								 if (!grabar)
									 motor_.detenerGrabacion();
								 else if (!motor_.grabando())
									 motivo = motor_.grabar(carpetaGrabaciones());
								 actualizar();
								 return motivo;
							 },
							 [this](const QString &texto) { avisar(texto); }, [this] { return config_.atajos; }, *control_,
							 [this]() -> const Configuracion & { return config_; },
							 [this](const QString &accion) {
								 if (!retornoActivo())
									 return false;
								 ejecutarAtajo(accion);
								 return true;
							 }});
	lateral_->agregarPestana(u"Orden"_s, u"pestanaOrden"_s, culto_);
	abajo->addWidget(mezclador_);
	centro->addLayout(abajo, 1);
	centro_ = new QStackedWidget;
	centro_->addWidget(principal);
	todo->addWidget(centro_, 1);
	todo->addWidget(armarEstado());
	pantallas_ = new QStackedWidget;
	pantallas_->addWidget(fondo);
	setCentralWidget(pantallas_);

	teclado_ = std::make_unique<Teclado>(*this);
	teclado_->admite = [this](const QString &accion) { return admiteAtajo(accion); };
	teclado_->ejecutar = [this](const QString &accion) { ejecutarAtajo(accion); };
}

QWidget *Ventana::armarBarra()
{
	auto *barra = new QFrame;
	barra->setObjectName(u"barra"_s);
	barra->setFixedHeight(54);
	auto *fila = new QHBoxLayout(barra);
	fila->setContentsMargins(16, 0, 16, 0);
	fila->setSpacing(10);

	auto *menu = new QMenu(this);
	menu->addAction(u"Nuevo"_s, this, [this] { nuevo(); });
	menu->addAction(u"Abrir…"_s, this, [this] { abrir(); });
	QMenu *plantillas = menu->addMenu(u"Nuevo desde plantilla"_s);
	plantillas->setObjectName(u"plantillas"_s);
	connect(plantillas, &QMenu::aboutToShow, this, [this, plantillas] {
		plantillas->clear();
		const QDir carpeta(carpetaPlantillas());
		for (const QString &archivo : carpeta.entryList({u"*.json"_s}, QDir::Files, QDir::Name | QDir::IgnoreCase))
			plantillas->addAction(QFileInfo(archivo).completeBaseName(), this,
								  [this, ruta = carpeta.filePath(archivo)] { nuevoDesde(ruta); });
		if (plantillas->isEmpty())
			plantillas->addAction(u"Todavía no hay"_s)->setEnabled(false);
	});
	QMenu *recientes_ = menu->addMenu(u"Recientes"_s);
	connect(recientes_, &QMenu::aboutToShow, this, [this, recientes_] {
		recientes_->clear();
		for (const QString &ruta : recientes()) {
			QAction *a = recientes_->addAction(QDir::toNativeSeparators(ruta));
			connect(a, &QAction::triggered, this, [this, ruta] { abrirRuta(ruta); });
		}
		if (recientes_->isEmpty())
			recientes_->addAction(u"Todavía no hay"_s)->setEnabled(false);
	});
	menu->addAction(u"Guardar"_s, this, [this] { ruta_.isEmpty() ? void(guardarComo()) : void(guardarAhora()); });
	menu->addAction(u"Guardar como…"_s, this, [this] { guardarComo(); });
	menu->addAction(u"Guardar como plantilla…"_s, this, [this] { guardarPlantilla(); });
	menu->addAction(u"Llevar a otro PC…"_s, this, [this] { llevar(); });
	menu->addAction(u"Preparar este PC…"_s, this, [this] { abrirAsistente(); })->setObjectName(u"prepararPc"_s);
	menu->addSeparator();
	menu->addAction(u"Buscar archivos que faltan…"_s, this, [this] { buscarFaltantes(); });
	menu->addAction(u"Carpeta de grabaciones…"_s, this, [this] {
		const QString carpeta = dialogos.carpeta(this, u"Carpeta de grabaciones"_s, carpetaGrabaciones());
		if (carpeta.isEmpty())
			return;
		Configuracion c = config_;
		c.carpeta = carpeta;
		aplicarConfiguracion(c, std::nullopt);
	});
	menu->addSeparator();
	menu->addAction(u"Salir"_s, this, [this] { close(); });
	menu->addSeparator();
	menu->addAction(u"Lista de atajos…"_s, this, [this] { mostrarAtajos(); })->setObjectName(u"verAtajos"_s);
	menu->addAction(u"Guardar informe para soporte…"_s, this, [this] { guardarInforme(); })
		->setObjectName(u"informe"_s);
	auto *proyecto = Estilo::boton(u"Proyecto"_s);
	connect(proyecto, &QPushButton::clicked, this,
			[proyecto, menu] { menu->popup(proyecto->mapToGlobal(QPoint(0, proyecto->height()))); });
	fila->addWidget(proyecto);

	nombre_ = new QLabel;
	nombre_->setObjectName(u"titulo"_s);
	fila->addWidget(nombre_);
	guardadoTexto_ = new QLabel;
	guardadoTexto_->setProperty("tenue", true);
	fila->addWidget(guardadoTexto_);
	fila->addSpacing(8);
	deshacer_ = Estilo::botonIcono(Estilo::Icono::deshacer, {});
	rehacer_ = Estilo::botonIcono(Estilo::Icono::rehacer, {});
	connect(deshacer_, &QPushButton::clicked, this, [this] { deshacer(false); });
	connect(rehacer_, &QPushButton::clicked, this, [this] { deshacer(true); });
	fila->addWidget(deshacer_);
	fila->addWidget(rehacer_);
	fila->addStretch();

	estadoMesa_ = new QLabel;
	estadoMesa_->setObjectName(u"estadoMesa"_s);
	estadoMesa_->setText(u"Mesa: sin configurar"_s);
	fila->addWidget(estadoMesa_);
	// Con un nombre de proyecto largo y todo encendido, se recortan estos dos antes
	// que ensanchar la ventana.
	nombre_->setMinimumWidth(40);
	guardadoTexto_->setMinimumWidth(40);
	tiempoGrabando_ = new QLabel;
	tiempoGrabando_->setObjectName(u"tiempo"_s);
	tiempoGrabando_->setStyleSheet(u"font-family: 'IBM Plex Mono', 'Consolas'; font-size: 18px; font-weight: 700;"_s);
	fila->addWidget(tiempoGrabando_);
	// Solo mientras sigue: discreto, y con un clic se pausa.
	auto *siguiendo = Estilo::boton(u"● Siguiendo"_s, "", u"La cámara PTZ sigue a una persona. Pulsa para pausar"_s);
	siguiendo->setObjectName(u"siguiendo"_s);
	siguiendo->setStyleSheet(u"color: #5fc08a;"_s);
	siguiendo->hide();
	connect(siguiendo, &QPushButton::clicked, this, [this] { control_->seguimiento(false); });
	control_->alCambiarSeguimiento = [this, siguiendo] { siguiendo->setVisible(control_->seguimiento()); };
	fila->addWidget(siguiendo);
	fila->addWidget(preparacion_->indicador());
	auto *camara = Estilo::boton(u"Cámara"_s, "", u"Mover la cámara PTZ y sus posiciones"_s);
	camara->setObjectName(u"abrirCamara"_s);
	connect(camara, &QPushButton::clicked, this, [this] { abrirCamara(); });
	fila->addWidget(camara);
	auto *configuracion = Estilo::boton(u"Configuración"_s);
	connect(configuracion, &QPushButton::clicked, this, [this] { abrirConfiguracion(); });
	fila->addWidget(configuracion);
	grabar_ = Estilo::boton(u"Grabar"_s, "", u"Grabar YouTube en un archivo"_s);
	// Grabando, el botón abre lo que se puede hacer con la grabación.
	connect(grabar_, &QPushButton::clicked, this, [this] {
		if (motor_.grabando())
			menuGrabar();
		else
			alternarGrabacion();
	});
	armarExtras(fila);
	fila->addWidget(grabar_);
	transmitir_ = Estilo::boton(u"Transmitir a YouTube"_s, "rojo");
	transmitir_->setObjectName(u"transmitir"_s);
	connect(transmitir_, &QPushButton::clicked, this, [this] { alternarTransmision(); });
	fila->addWidget(transmitir_);
	return barra;
}

// Que quepa una fila entera de recuadros: primero se quita la línea de ayuda y, si no
// basta, se achican las imágenes de los monitores.
void Ventana::ajustarAlto()
{
	if (!youtube_ || !boveda_ || !boveda_->isVisible())
		return;
	const int natural = previo_->width() * 9 / 16;
	const int libre = boveda_->sobra() - (natural - previo_->pantalla()->height());
	boveda_->verPista(libre >= boveda_->altoPista());
	const int alto = libre >= 0 ? natural : std::max(120, natural + libre);
	for (Monitor *m : {previo_, youtube_, salaMonitor_})
		m->limitarAlto(alto);
}

QWidget *Ventana::armarMonitores()
{
	const auto salida = [this](const QUuid &id) {
		return [this, id] { motor_.dibujarSalida(id); };
	};
	previo_ = new Monitor(u"Previo"_s, "previo", motor_, [this] {
		if (obs_source_t *fuente = motor_.fuentePrevio()) {
			obs_source_video_render(fuente);
			obs_source_release(fuente);
		}
	});
	youtube_ = new Monitor(u"YouTube"_s, "youtube", motor_, salida(Salidas::youtube));
	salaMonitor_ = new Monitor(u"Sala"_s, "sala", motor_, salida(Salidas::sala));

	const auto extras = [this](Monitor *monitor, const QUuid &id) {
		QPushButton *logo = monitor->botonCabecera(u"Logo"_s, u"Tapar esta salida con el logo"_s);
		connect(logo, &QPushButton::clicked, this, [this, id] { alternarLogo(id); });
		QPushButton *captura = monitor->botonCabecera(u"Captura"_s, u"Guardar lo que se ve como imagen PNG"_s);
		connect(captura, &QPushButton::clicked, this, [this, id] { capturarSalida(id); });
		return logo;
	};
	logoYouTube_ = extras(youtube_, Salidas::youtube);
	logoSala_ = extras(salaMonitor_, Salidas::sala);

	auto *zona = new QWidget;
	auto *fila = new QHBoxLayout(zona);
	fila->setContentsMargins(0, 0, 0, 0);
	fila->setSpacing(12);
	fila->addWidget(previo_, 1);

	auto *medio = new QVBoxLayout;
	medio->setSpacing(8);
	medio->addSpacing(90);
	for (const QString &texto : {u"Previo a YouTube"_s, u"0,5 s"_s}) {
		auto *l = new QLabel(texto);
		l->setProperty("tenue", true);
		l->setAlignment(Qt::AlignCenter);
		medio->addWidget(l);
	}
	fundido_ = Estilo::boton(u"Fundido"_s, "claro", u"Pasa el previo a YouTube con un fundido"_s);
	corte_ = Estilo::boton(u"Corte"_s, "", u"Pasa el previo a YouTube al instante"_s);
	negroYouTube_ = Estilo::boton(u"A negro"_s, "", u"YouTube en negro, sin detener la grabación"_s);
	for (QPushButton *b : {fundido_, corte_, negroYouTube_}) {
		b->setFixedSize(104, 44);
		medio->addWidget(b);
	}
	medio->addStretch();
	connect(fundido_, &QPushButton::clicked, this,
			[this] { motor_.conTransicion(Transicion::Fundido, [this] { sesion_->lanzarPrevio(); }); });
	connect(corte_, &QPushButton::clicked, this,
			[this] { motor_.conTransicion(Transicion::Corte, [this] { sesion_->lanzarPrevio(); }); });
	connect(negroYouTube_, &QPushButton::clicked, this,
			[this] { sesion_->ponerNegro(Salidas::youtube, !sesion_->enNegro(Salidas::youtube)); });
	fila->addLayout(medio);
	fila->addWidget(youtube_, 1);
	fila->addWidget(salaMonitor_, 1);

	auto *piePrevio = new QHBoxLayout;
	notaPrevio_ = new QLabel;
	notaPrevio_->setProperty("tenue", true);
	ajustesPrevio_ = Estilo::boton(u"Ajustes"_s);
	connect(ajustesPrevio_, &QPushButton::clicked, this, [this] { abrirEntrada(sesion_->previo()); });
	piePrevio->addWidget(notaPrevio_, 1);
	piePrevio->addWidget(ajustesPrevio_);
	previo_->pie()->addLayout(piePrevio);
	previo_->pie()->addStretch();

	notaYouTube_ = new QLabel;
	notaYouTube_->setProperty("tenue", true);
	youtube_->pie()->addWidget(notaYouTube_);
	youtube_->pie()->addStretch();

	auto *pieSala = new QHBoxLayout;
	pieSala->setSpacing(0);
	independiente_ = Estilo::boton(u"Independiente"_s, "segmento", u"La sala muestra lo suyo"_s);
	sigue_ = Estilo::boton(u"Sigue a YouTube"_s, "segmento", u"La sala muestra lo mismo que YouTube"_s);
	connect(independiente_, &QPushButton::clicked, this,
			[this] { sesion_->seguirYouTube(Salidas::sala, false); });
	connect(sigue_, &QPushButton::clicked, this, [this] { sesion_->seguirYouTube(Salidas::sala, true); });
	pieSala->addWidget(independiente_);
	pieSala->addWidget(sigue_);
	pieSala->addStretch();
	negroSala_ = Estilo::boton(u"Negro"_s, "", u"Sala en negro"_s);
	connect(negroSala_, &QPushButton::clicked, this,
			[this] { sesion_->ponerNegro(Salidas::sala, !sesion_->enNegro(Salidas::sala)); });
	pieSala->addWidget(negroSala_);
	pieSala->addSpacing(8);
	monitorSala_ = Estilo::botonIcono(Estilo::Icono::monitor, {});
	connect(monitorSala_, &QPushButton::clicked, this, [this] {
		QMenu menu(this);
		salidaSala_->llenarMenu(menu);
		menu.exec(monitorSala_->mapToGlobal(QPoint(0, monitorSala_->height())));
	});
	pieSala->addWidget(monitorSala_);
	salaMonitor_->pie()->addLayout(pieSala);
	salaMonitor_->pie()->addStretch();
	armarRetorno();
	return zona;
}

QWidget *Ventana::armarEstado()
{
	auto *estado = new QFrame;
	estado->setObjectName(u"estado"_s);
	estado->setFixedHeight(34);
	auto *fila = new QHBoxLayout(estado);
	fila->setContentsMargins(16, 0, 16, 0);
	fila->setSpacing(24);
	datos_ = new QLabel;
	datos_->setProperty("tenue", true);
	aviso_ = new QLabel;
	aviso_->setStyleSheet(u"color: #ffb454; font-weight: 600;"_s);
	aviso_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	hora_ = new QLabel;
	hora_->setProperty("tenue", true);
	fila->addWidget(datos_);
	fila->addWidget(aviso_, 1);
	fila->addWidget(hora_);

	auto *cada = new QTimer(estado);
	connect(cada, &QTimer::timeout, this, [this] {
		hora_->setText(QDateTime::currentDateTime().toString(u"HH:mm"_s));
		QString texto = u"Cuadros perdidos: %1      Procesador: %2 %      Disco libre: %3 GB"_s
							.arg(motor_.cuadrosPerdidos())
							.arg(qRound(os_cpu_usage_info_query(procesador_)))
							.arg(dialogos.discoLibre(carpetaGrabaciones()) / 1000000000);
		if (motor_.grabando()) {
			// Ya se volvió a grabar: el aviso de que se detuvo sobra.
			quitarAviso(u"grabacion"_s);
			const qint64 s = motor_.tiempoGrabacionMs() / 1000;
			const QString tiempo = u"%1:%2:%3"_s.arg(s / 3600, 2, 10, QChar(u'0'))
									   .arg(s / 60 % 60, 2, 10, QChar(u'0'))
									   .arg(s % 60, 2, 10, QChar(u'0'));
			texto += u"      Grabando "_s + tiempo;
			tiempoGrabando_->setText(tiempo);
		} else {
			tiempoGrabando_->clear();
		}
		if (const EstadoTransmision e = estadoTransmision(); e.activa) {
			const qint64 s = e.tiempoMs / 1000;
			const QString tiempo = u"%1:%2:%3"_s.arg(s / 3600, 2, 10, QChar(u'0'))
									   .arg(s / 60 % 60, 2, 10, QChar(u'0'))
									   .arg(s % 60, 2, 10, QChar(u'0'));
			texto += u"      %1 %2      %3 kbps      Perdidos: red %4, codificación %5, dibujo %6"_s
						 .arg(e.reconectando ? u"Reconectando"_s : e.conectada ? u"Transmitiendo"_s : u"Conectando"_s)
						 .arg(tiempo)
						 .arg(e.kbps)
						 .arg(e.perdidosRed)
						 .arg(e.perdidosCodificacion)
						 .arg(e.perdidosDibujo);
			tiempoGrabando_->setText(tiempo);
		}
		datos_->setText(texto);
		vigilar();
		if (configurando_)
			configurando_->revisarBloqueo();
	});
	cada->start(1000);
	return estado;
}

void Ventana::armarMenuAgregar()
{
	menuAgregar_ = new QMenu(this);
	const auto archivos = [this](const char *accion, TipoContenido tipo, const QString &titulo) {
		menuAgregar_->addAction(QString::fromUtf8(accion), this, [this, tipo, titulo] {
			agregarArchivos(dialogos.abrirArchivos(
				this, titulo, filtroDeArchivos(tipo) + u";;Todos los archivos (*.*)"_s));
		});
	};
	archivos("Video…", TipoContenido::Video, u"Agregar videos"_s);
	archivos("Imagen…", TipoContenido::Imagen, u"Agregar imágenes"_s);
	archivos("Audio…", TipoContenido::Audio, u"Agregar audios"_s);
	QMenu *camaras = menuAgregar_->addMenu(u"Cámara"_s);
	connect(camaras, &QMenu::aboutToShow, this, [this, camaras] {
		camaras->clear();
		for (const Motor::Camara &c : dialogos.camaras())
			camaras->addAction(c.nombre, this, [this, c] {
				agregarUna(nuevaEntrada(TipoContenido::Camara, c.nombre, c.id));
			});
		if (camaras->isEmpty())
			camaras->addAction(u"No se encontró ninguna cámara"_s)->setEnabled(false);
	});
	menuAgregar_->addAction(u"Texto…"_s, this, [this] {
		const QString texto = dialogos.texto(this, u"Texto"_s, {}, true);
		if (!texto.trimmed().isEmpty())
			agregarUna(nuevaEntrada(TipoContenido::Texto, texto.trimmed().section(u'\n', 0, 0).left(30), texto));
	});
	menuAgregar_->addAction(u"Color…"_s, this, [this] {
		const QColor color = dialogos.color(this, u"Agregar color"_s, Qt::black);
		if (color.isValid())
			agregarUna(nuevaEntrada(TipoContenido::Color, u"Color"_s, color.name()));
	});
	menuAgregar_->addSeparator();
	for (const TipoContenido tipo : tiposNuevos())
		menuAgregar_->addAction(nombreDeTipoNuevo(tipo) + u"…"_s, this, [this, tipo] {
			if (const auto nueva = crearDeTipo(this, dialogos, tipo))
				agregarUna(*nueva);
		});
}

void Ventana::cargar(const Proyecto &proyecto, const QString &ruta)
{
	cerrarEditor();
	guardado_.stop();
	motor_.quitarLetra();
	culto_->reiniciar();
	cerrarCamara();
	control_->olvidar();
	motor_.usar(nullptr);
	proyecto_ = std::make_unique<Proyecto>(proyecto);
	sesion_ = std::make_unique<Sesion>(*proyecto_);
	historial_ = std::make_unique<Historial>(*sesion_);
	ruta_ = ruta;
	motor_.usar(sesion_.get());
	boveda_->rehacer(*sesion_);
	pendiente_ = false;
	guardadoTexto_->setText(!guardar_   ? u"Sin guardar (ejemplo)"_s
							: retenido_ ? u"Sin guardar: usa «Guardar como»"_s
										: u"Guardado"_s);
	control_->configurar();
	actualizar();
}

QString Ventana::rutaSinTitulo() const
{
	return configuracion_ + u"/sin titulo.json"_s;
}

void Ventana::abrirInicial()
{
	const QString ultimo = ajustes_.value(u"ultimo"_s).toString();
	const QString archivo = ultimo.isEmpty() ? rutaSinTitulo() : ultimo;
	if (ultimo.isEmpty() && !QFileInfo::exists(archivo)) {
		cargar({}, {});
		ofrecerSeguir();
		return;
	}
	for (;;) {
		const ResultadoCarga carga = Almacen::cargar(archivo);
		if (carga.correcto) {
			cargar(carga.proyecto, ultimo);
			if (!ultimo.isEmpty())
				anotarReciente(ultimo);
			if (!carga.motivo.isEmpty())
				avisar(carga.motivo);
			revisarFaltantes();
			ofrecerSeguir();
			return;
		}
		const int r = dialogos.elegir(
			this, u"No se pudo abrir el proyecto"_s,
			u"%1\n\n%2\n\nSi está en una unidad que todavía se está conectando (como Google Drive), "
			u"espera un momento y vuelve a intentarlo. No se ha cambiado nada."_s.arg(
				QDir::toNativeSeparators(archivo), carga.motivo),
			{u"Reintentar"_s, u"Seguir sin abrirlo"_s});
		if (r != 0)
			break;
	}
	// Se conserva la referencia al último y no se escribe encima de nada.
	retenido_ = true;
	cargar({}, {});
}

void Ventana::usarSinGuardar(const Proyecto &proyecto, const QString &nombre)
{
	guardar_ = false;
	retenido_ = false;
	nombreFijo_ = nombre;
	cargar(proyecto, {});
}

void Ventana::cambiar(const QString &accion, const std::function<void(Proyecto &)> &modificar)
{
	const Proyecto antes = *proyecto_;
	modificar(*proyecto_);
	if (antes == *proyecto_)
		return;
	historial_->anotar(accion, antes);
	bovedaCambiada();
}

void Ventana::bovedaCambiada()
{
	motor_.sincronizar();
	boveda_->rehacer(*sesion_);
	control_->configurar();
	if (guardar_) {
		pendiente_ = true;
		if (!retenido_) {
			guardadoTexto_->setText(u"Guardando…"_s);
			guardado_.start();
		}
	}
	actualizar();
}

bool Ventana::guardarAhora()
{
	guardado_.stop();
	if (!guardar_ || retenido_ || !proyecto_)
		return true;
	const ResultadoGuardado r = Almacen::guardar(*proyecto_, ruta_.isEmpty() ? rutaSinTitulo() : ruta_);
	guardadoTexto_->setText(r.correcto ? u"Guardado"_s : u"No se pudo guardar"_s);
	pendiente_ = !r.correcto;
	if (!r.correcto)
		avisar(r.motivo);
	return r.correcto;
}

bool Ventana::asegurarGuardado(const QString &salir)
{
	while (pendiente_ && !guardarAhora()) {
		const int r = dialogos.elegir(this, u"No se pudo guardar"_s,
									  u"Los últimos cambios del proyecto no se han guardado. %1"_s.arg(
										  aviso_->toolTip()),
									  {u"Reintentar"_s, u"Guardar en otro sitio…"_s, salir, u"Cancelar"_s});
		if (r == 1 && guardarComo())
			return true;
		if (r == 2)
			return true;
		if (r != 0 && r != 1)
			return false;
	}
	return true;
}

void Ventana::deshacer(bool rehacer)
{
	// Con el editor abierto se deshace lo suyo, que todavía no está en la bóveda.
	if (editor_) {
		rehacer ? editor_->rehacer() : editor_->deshacer();
		return;
	}
	const QString motivo = rehacer ? historial_->rehacer() : historial_->deshacer();
	if (!motivo.isEmpty()) {
		avisar(motivo);
		return;
	}
	bovedaCambiada();
}

void Ventana::actualizar()
{
	if (!sesion_ || !salaMonitor_)
		return;
	mezclador_->mostrar(*sesion_, *proyecto_);
	QList<std::pair<QUuid, QString>> salidas;
	for (const Salida &s : proyecto_->salidas())
		salidas.append({s.id, s.nombre});
	lateral_->ponerSalidas(salidas);
	lateral_->actualizarLetras();
	culto_->refrescar();
	const auto nombre = [this](const QUuid &id) {
		const Entrada *e = proyecto_->buscar(id);
		return e ? e->nombre : u"Nada"_s;
	};
	const auto salida = [&](Monitor *monitor, const QUuid &id) {
		const QUuid alAire = sesion_->alAire(id);
		monitor->mostrar(sesion_->enNegro(id) ? u"En negro"_s : nombre(alAire), alAire);
	};
	const QUuid previo = sesion_->previo();
	previo_->mostrar(nombre(previo), previo);
	salida(youtube_, Salidas::youtube);
	salida(salaMonitor_, Salidas::sala);

	const Entrada *preparada = proyecto_->buscar(previo);
	QString nota = u"Haz clic en una entrada de la bóveda"_s;
	if (preparada) {
		nota = motor_.medio(previo).hay && preparada->reproduccion.empezarAlLanzar ? u"Al lanzarlo empieza solo"_s
																				   : u"Lista para lanzar"_s;
	}
	notaPrevio_->setText(nota);
	ajustesPrevio_->setEnabled(preparada != nullptr);
	fundido_->setEnabled(preparada != nullptr);
	corte_->setEnabled(preparada != nullptr);
	const EstadoTransmision estado = estadoTransmision();
	const bool emite = estado.activa;
	const QString fase = estado.reconectando ? u"Reconectando"_s
						 : estado.conectada  ? u"Transmitiendo"_s
											 : u"Conectando"_s;
	const bool graba = motor_.grabando();
	notaYouTube_->setText(emite && graba ? fase + u" y grabando"_s
						  : emite        ? fase + u". Sin grabar."_s
						  : graba        ? u"Grabando en un archivo. Sin transmisión."_s
										 : u"Sin grabar y sin transmitir"_s);
	// Al aire basta el estado: la barra tiene que caber con todo encendido.
	const QString destino = config_.servicio == u"youtube"_s ? u" a YouTube"_s : QString();
	transmitir_->setText(preparandoEmision_ ? u"Preparando YouTube…"_s
						 : !emite            ? u"Transmitir"_s + destino
											 : fase);
	transmitir_->setEnabled(!preparandoEmision_);
	Estilo::marcar(logoYouTube_, "activo", motor_.tapa(Salidas::youtube) == Tapa::Logo ? u"negro"_s : QString());
	Estilo::marcar(logoSala_, "activo", motor_.tapa(Salidas::sala) == Tapa::Logo ? u"negro"_s : QString());

	Estilo::marcar(negroYouTube_, "activo", sesion_->enNegro(Salidas::youtube) ? u"negro"_s : QString());
	Estilo::marcar(negroSala_, "activo", sesion_->enNegro(Salidas::sala) ? u"negro"_s : QString());
	const bool sigue = sesion_->sigueYouTube(Salidas::sala);
	Estilo::marcar(sigue_, "activo", sigue ? u"sala"_s : QString());
	Estilo::marcar(independiente_, "activo", sigue ? QString() : u"sala"_s);
	Estilo::marcar(monitorSala_, "activo", salidaSala_->visible() ? u"sala"_s : QString());
	monitorSala_->setToolTip(salidaSala_->visible() ? u"La sala está a pantalla completa. Cambiar o cerrar"_s
													: u"Elegir el monitor de la proyección"_s);

	pintarRetorno();
	actualizarExtras();
	vigilarWeb();
	grabar_->setText(!motor_.grabando()          ? u"Grabar"_s
					 : motor_.grabacionPausada() ? u"En pausa"_s
												 : u"Grabando"_s);
	Estilo::marcar(grabar_, "activo", motor_.grabando() ? u"negro"_s : QString());

	nombre_->setText(!nombreFijo_.isEmpty() ? nombreFijo_
					 : ruta_.isEmpty()      ? u"Proyecto sin título"_s
											: QFileInfo(ruta_).completeBaseName());
	deshacer_->setEnabled(historial_->puedeDeshacer());
	rehacer_->setEnabled(historial_->puedeRehacer());
	const std::pair<QPushButton *, std::pair<QString, QString>> ayudas[] = {
		{fundido_, {u"Pasa el previo a YouTube con un fundido"_s, u"lanzar"_s}},
		{corte_, {u"Pasa el previo a YouTube al instante"_s, u"corte"_s}},
		{negroYouTube_, {u"YouTube en negro, sin detener la grabación"_s, u"negro:youtube"_s}},
		{negroSala_, {u"Sala en negro"_s, u"negro:sala"_s}},
		{logoYouTube_, {u"Tapar esta salida con el logo"_s, u"logo:youtube"_s}},
		{logoSala_, {u"Tapar esta salida con el logo"_s, u"logo:sala"_s}},
		{grabar_,
		 {motor_.grabando() ? u"Pausar o detener la grabación"_s : u"Grabar YouTube en un archivo"_s, u"grabar"_s}},
		{transmitir_, {emite ? u"Detener la transmisión"_s : u"Empezar a transmitir"_s, u"transmitir"_s}},
		{deshacer_, {u"Deshacer %1"_s.arg(historial_->nombreDeshacer()), u"deshacer"_s}},
		{rehacer_, {u"Rehacer %1"_s.arg(historial_->nombreRehacer()), u"rehacer"_s}},
	};
	for (const auto &[boton, ayuda] : ayudas)
		boton->setToolTip(conAtajo(ayuda.first, ayuda.second));
	boveda_->estado(*sesion_);

	if (vista_)
		vista_->actualizar();

	// Mientras se proyecta, se graba o se transmite, ni el PC ni las pantallas se suspenden.
	sinSuspension_ = motor_.ocupado() || salidaSala_->visible() ||
					 std::ranges::any_of(otrasSalidas_, [](const SalidaSala *s) { return s->visible(); });
	os_inhibit_sleep_set_active(suspension_, sinSuspension_);
}

void Ventana::avisar(const QString &texto)
{
	aviso_->setText(texto);
	aviso_->setToolTip(texto);
	avisoFin_.start(12000);
	if (paginaCamara_)
		paginaCamara_->avisar(texto);
}

bool Ventana::enUso(const QUuid &id) const
{
	return sesion_->suena(id) || sesion_->enSalida(id);
}

bool Ventana::hayAlgoEnUso() const
{
	return motor_.ocupado() ||
		   std::ranges::any_of(proyecto_->entradas(), [this](const Entrada &e) { return enUso(e.id); });
}

bool Ventana::dejarProyecto()
{
	if (copia_) {
		avisar(u"Espera a que termine la copia, o cancélala, antes de cambiar de proyecto."_s);
		return false;
	}
	if (editor_ && !editor_->puedeCerrar())
		return false;
	if (!guardar_ && !motor_.transmitiendo())
		return true;
	if (hayAlgoEnUso()) {
		const QString texto = motor_.transmitiendo()
								  ? u"Se está transmitiendo: la transmisión seguirá, pero se quitará lo que está al "
									u"aire o sonando. ¿Continuar?"_s
							  : motor_.grabando()
								  ? u"Se está grabando: la grabación seguirá, pero se quitará lo que está al aire "
									u"o sonando. ¿Continuar?"_s
								  : u"Se quitará lo que está al aire o sonando. ¿Continuar?"_s;
		if (!dialogos.confirmar(this, u"Cambiar de proyecto"_s, texto, u"Cambiar de proyecto"_s))
			return false;
	}
	if ((ruta_.isEmpty() || retenido_) && !proyecto_->entradas().isEmpty()) {
		const int r = dialogos.elegir(this, u"Proyecto sin título"_s, u"¿Guardar este proyecto?"_s,
									  {u"Guardar…"_s, u"No guardar"_s, u"Cancelar"_s});
		return r == 1 || (r == 0 && guardarComo());
	}
	return !guardar_ || asegurarGuardado(u"Cambiar sin guardar"_s);
}

QString Ventana::carpetaPlantillas() const
{
	return configuracion_ + u"/plantillas"_s;
}

void Ventana::guardarPlantilla()
{
	QString nombre = dialogos.texto(this, u"Guardar como plantilla"_s, u"Nombre de la plantilla"_s, false).trimmed();
	for (const QChar c : u"<>:\"/\\|?*"_s)
		nombre.remove(c);
	if (nombre.isEmpty())
		return;
	QDir().mkpath(carpetaPlantillas());
	const QString ruta = carpetaPlantillas() + u'/' + nombre + u".json"_s;
	if (QFileInfo::exists(ruta) &&
		dialogos.elegir(this, u"Ya existe"_s, u"Ya hay una plantilla «%1»."_s.arg(nombre),
						{u"Reemplazar"_s, u"Cancelar"_s}) != 0)
		return;
	const ResultadoGuardado r = Almacen::guardar(*proyecto_, ruta);
	avisar(r.correcto ? u"Plantilla «%1» guardada."_s.arg(nombre) : r.motivo);
}

void Ventana::nuevoDesde(const QString &plantilla)
{
	const ResultadoCarga carga = Almacen::cargar(plantilla);
	if (!carga.correcto) {
		avisar(carga.motivo);
		return;
	}
	nuevo(carga.proyecto);
	revisarFaltantes();
}

void Ventana::llevar()
{
	if (copia_) {
		avisar(u"Ya hay una copia en marcha."_s);
		return;
	}
	const QString destino = dialogos.carpeta(this, u"Llevar a otro PC: elige dónde"_s, QDir::homePath());
	if (destino.isEmpty())
		return;
	const QString nombre = ruta_.isEmpty() ? u"Proyecto"_s : QFileInfo(ruta_).completeBaseName();
	const qint64 libre = QStorageInfo(destino).bytesAvailable();

	// Una ventana aparte que no bloquea: el culto sigue mientras copia.
	auto *espera = new QProgressDialog(u"Copiando el proyecto y sus archivos…"_s, u"Cancelar"_s, 0, 0, this);
	espera->setObjectName(u"copiando"_s);
	espera->setWindowTitle(u"Llevar a otro PC"_s);
	espera->setMinimumDuration(0);
	espera->setAttribute(Qt::WA_ShowWithoutActivating);
	cancelarCopia_ = false;
	connect(espera, &QProgressDialog::canceled, this, [this] { cancelarCopia_ = true; });
	const auto resultado = std::make_shared<Almacen::ResultadoLlevar>();
	const auto parte = dialogos.alCopiarParte;
	// El proyecto se copia como está ahora: lo que se cambie después no va.
	copia_ = QThread::create([this, resultado, parte, proyecto = *proyecto_, destino, nombre, libre] {
		*resultado = Almacen::llevar(proyecto, destino, nombre, libre, [this, &parte] {
			if (parte)
				parte();
			return !cancelarCopia_;
		});
	});
	connect(copia_, &QThread::finished, this, [this, resultado, espera] {
		copia_->deleteLater();
		copia_ = nullptr;
		espera->hide();
		espera->deleteLater();
		copiaTerminada(*resultado);
	});
	copia_->start();
	espera->show();
}

void Ventana::copiaTerminada(const Almacen::ResultadoLlevar &r)
{
	if (r.cancelado) {
		avisar(u"Copia cancelada. No quedó nada en la carpeta elegida."_s);
		return;
	}
	if (!r.correcto) {
		dialogos.elegir(this, u"No se pudo copiar"_s, r.motivo, {u"Entendido"_s});
		return;
	}
	QString texto = u"Copiado en %1\n\n%2 archivos. Lleva esa carpeta entera y abre ahí «%3».\n\nLos himnos y las Biblias no van en la copia: impórtalos allí."_s.arg(
		QDir::toNativeSeparators(QFileInfo(r.archivo).path()), QString::number(r.copiados),
		QFileInfo(r.archivo).fileName());
	if (!r.faltan.isEmpty()) {
		QStringList nombres;
		for (const QString &ruta : r.faltan)
			nombres.append(QFileInfo(ruta).fileName());
		texto += u"\n\nNo se encontraron y no van en la copia: %1."_s.arg(nombres.join(u", "_s));
	}
	if (dialogos.elegir(this, u"Listo para llevar"_s, texto, {u"Abrir carpeta"_s, u"Cerrar aviso"_s}) == 0)
		dialogos.mostrarEnCarpeta(r.archivo);
}

void Ventana::nuevo(const Proyecto &inicial)
{
	if (!dejarProyecto())
		return;
	guardado_.stop();
	nombreFijo_.clear();
	guardar_ = true;
	ajustes_.remove(u"ultimo"_s);
	// El anterior sin título queda en sus copias. Si no se puede leer, no se toca.
	retenido_ = QFileInfo::exists(rutaSinTitulo()) && !Almacen::cargar(rutaSinTitulo()).correcto;
	cargar(inicial, {});
	pendiente_ = true;
	guardarAhora();
}

void Ventana::abrir()
{
	const QString ruta = dialogos.abrirArchivo(this, u"Abrir proyecto"_s, filtroProyecto);
	if (!ruta.isEmpty())
		abrirRuta(ruta);
}

void Ventana::abrirRuta(const QString &ruta)
{
	// Se comprueba antes de dejar el actual, y se lee otra vez después: al dejarlo
	// se puede haber guardado ese mismo archivo.
	const ResultadoCarga prueba = Almacen::cargar(ruta);
	if (!prueba.correcto) {
		dialogos.informar(this, u"Abrir proyecto"_s, prueba.motivo);
		return;
	}
	if (!dejarProyecto())
		return;
	const ResultadoCarga carga = Almacen::cargar(ruta);
	if (!carga.correcto) {
		dialogos.informar(this, u"Abrir proyecto"_s, carga.motivo);
		return;
	}
	nombreFijo_.clear();
	guardar_ = true;
	retenido_ = false;
	ajustes_.setValue(u"ultimo"_s, ruta);
	anotarReciente(ruta);
	cargar(carga.proyecto, ruta);
	if (!carga.motivo.isEmpty())
		avisar(carga.motivo);
	revisarFaltantes();
}

bool Ventana::guardarComo()
{
	const QString ruta = dialogos.guardarArchivo(this, u"Guardar proyecto"_s, ruta_, filtroProyecto);
	if (ruta.isEmpty())
		return false;
	const ResultadoGuardado r = Almacen::guardar(*proyecto_, ruta);
	if (!r.correcto) {
		dialogos.informar(this, u"Guardar proyecto"_s, r.motivo);
		return false;
	}
	ruta_ = ruta;
	guardar_ = true;
	retenido_ = false;
	pendiente_ = false;
	nombreFijo_.clear();
	guardado_.stop();
	guardadoTexto_->setText(u"Guardado"_s);
	ajustes_.setValue(u"ultimo"_s, ruta);
	anotarReciente(ruta);
	actualizar();
	return true;
}

QStringList Ventana::recientes() const
{
	return ajustes_.value(u"recientes"_s).toStringList();
}

void Ventana::anotarReciente(const QString &ruta)
{
	QStringList lista = recientes();
	lista.removeAll(ruta);
	lista.prepend(ruta);
	ajustes_.setValue(u"recientes"_s, lista.mid(0, 10));
}

void Ventana::revisarFaltantes()
{
	const QStringList faltan = proyecto_->archivosQueFaltan();
	if (faltan.isEmpty())
		return;
	avisar(u"Faltan %1 archivos del proyecto."_s.arg(faltan.size()));
	if (mostrarFaltantes(this, faltan))
		buscarFaltantes();
}

void Ventana::buscarFaltantes()
{
	if (proyecto_->archivosQueFaltan().isEmpty()) {
		motor_.reabrirFallidas();
		avisar(u"No falta ningún archivo."_s);
		return;
	}
	const QString carpeta = dialogos.carpeta(this, u"Buscar en una carpeta"_s, {});
	if (carpeta.isEmpty())
		return;
	QStringList siguen;
	cambiar(u"Buscar archivos"_s, [&](Proyecto &p) { siguen = p.reubicar(carpeta); });
	// Los que han vuelto a su sitio no cambian de ruta.
	motor_.reabrirFallidas();
	boveda_->rehacer(*sesion_);
	avisar(siguen.isEmpty() ? u"Se encontraron todos los archivos."_s
							: u"Siguen faltando %1 archivos."_s.arg(siguen.size()));
}

void Ventana::quitar(const QUuid &id)
{
	const Proyecto antes = *proyecto_;
	const QString motivo = sesion_->quitar(id);
	if (!motivo.isEmpty()) {
		avisar(motivo);
		return;
	}
	historial_->anotar(u"Quitar"_s, antes);
	bovedaCambiada();
}

void Ventana::cambiarContenido(const QUuid &id, const QString &dato)
{
	const Entrada *entrada = proyecto_->buscar(id);
	if (!entrada || dato.isEmpty())
		return;
	Proyecto prueba = *proyecto_;
	const QString motivo = prueba.reemplazar(id, dato);
	if (!motivo.isEmpty()) {
		dialogos.informar(this, u"Cambiar"_s, motivo);
		return;
	}
	if (enUso(id) && !dialogos.confirmar(this, u"Cambiar algo al aire"_s,
										 u"«%1» está al aire. El cambio se verá enseguida."_s.arg(entrada->nombre),
										 u"Cambiar"_s))
		return;
	cambiar(u"Cambiar archivo"_s, [&](Proyecto &p) { p.reemplazar(id, dato); });
}

void Ventana::menuEntrada(const QUuid &id, const QPoint &punto)
{
	const Entrada *entrada = proyecto_->buscar(id);
	if (!entrada)
		return;
	const TipoContenido tipo = entrada->contenido.tipo;
	auto *menu = new QMenu(this);
	menu->setObjectName(u"menuEntrada"_s);
	connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
	// Lo elegido se hace al cerrarse el menú, no con él todavía abierto.
	const auto accion = [this, menu](const QString &nombre, std::function<void()> hacer) {
		QAction *a = menu->addAction(nombre);
		connect(a, &QAction::triggered, this, std::move(hacer), Qt::QueuedConnection);
		return a;
	};
	accion(u"Renombrar…"_s, [this, id] {
		const Entrada *e = proyecto_->buscar(id);
		if (!e)
			return;
		const QString nombre = dialogos.texto(this, u"Nombre"_s, e->nombre, false).trimmed();
		if (!nombre.isEmpty())
			cambiar(u"Renombrar"_s, [&](Proyecto &p) { p.renombrar(id, nombre); });
	});
	accion(u"Duplicar"_s,
		   [this, id] { cambiar(u"Duplicar"_s, [&id](Proyecto &p) { p.duplicar(id); }); });
	if (esArchivo(tipo)) {
		accion(u"Cambiar archivo…"_s, [this, id] {
			cambiarContenido(id, dialogos.abrirArchivo(this, u"Cambiar archivo"_s, {}));
		});
	} else if (tipo == TipoContenido::Camara) {
		QMenu *camaras = menu->addMenu(u"Cambiar cámara"_s);
		for (const Motor::Camara &c : dialogos.camaras()) {
			QAction *a = camaras->addAction(c.nombre);
			connect(a, &QAction::triggered, this, [this, id, c] { cambiarContenido(id, c.id); },
					Qt::QueuedConnection);
		}
		if (camaras->isEmpty())
			camaras->addAction(u"No se encontró ninguna cámara"_s)->setEnabled(false);
	}
	if (tipo == TipoContenido::Titulo) {
		const QList<Persona> gente = personas(entrada->contenido.ajustes);
		QMenu *quien = menu->addMenu(u"Persona"_s);
		for (int i = 0; i < gente.size(); ++i) {
			QAction *a = quien->addAction(gente.at(i).nombre);
			a->setCheckable(true);
			a->setChecked(i == personaActual(entrada->contenido.ajustes));
			connect(a, &QAction::triggered, this, [this, id, i] {
				cambiar(u"Cambiar de persona"_s, [&](Proyecto &p) {
					if (const Entrada *e = p.buscar(id)) {
						Entrada otra = *e;
						otra.contenido.ajustes[u"actual"_s] = i;
						p.actualizar(otra);
					}
				});
			}, Qt::QueuedConnection);
		}
	}
	menu->addSeparator();
	accion(u"Mover al principio"_s,
		   [this, id] { cambiar(u"Mover"_s, [&id](Proyecto &p) { p.mover(id, 1); }); });
	accion(u"Mover al final"_s, [this, id] {
		cambiar(u"Mover"_s, [&id](Proyecto &p) { p.mover(id, int(p.entradas().size())); });
	});
	menu->addSeparator();
	if (esArchivo(tipo)) {
		const QString ruta = entrada->contenido.dato;
		accion(u"Mostrar en la carpeta"_s, [this, ruta] { dialogos.mostrarEnCarpeta(ruta); })
			->setEnabled(QFileInfo::exists(ruta));
	}
	QList<Salida> otras;
	for (const Salida &s : proyecto_->salidas())
		if (s.id != Salidas::youtube && s.id != Salidas::sala)
			otras.append(s);
	if (!otras.isEmpty() && !soloAudio(entrada->contenido)) {
		QMenu *lanzar = menu->addMenu(u"Lanzar a"_s);
		for (const Salida &s : otras) {
			QAction *a = lanzar->addAction(s.nombre);
			connect(a, &QAction::triggered, this, [this, id, salida = s.id] { sesion_->lanzar(id, {salida}); },
					Qt::QueuedConnection);
		}
	}
	if (retornoActivo() && !soloAudio(entrada->contenido))
		accion(u"Solo al retorno"_s, [this, id] { soloAlRetorno(id); })->setObjectName(u"soloAlRetorno"_s);
	if (tipo == TipoContenido::Composicion)
		accion(u"Editar composición…"_s, [this, id] { abrirEditor(id); });
	if (tipo == TipoContenido::Web)
		accion(u"Actualizar la página"_s, [this, id] {
			actualizarPagina(id);
		});
	accion(u"Ajustes…"_s, [this, id] { abrirAjustes(id); });
	if (tipo != TipoContenido::Composicion) {
		accion(u"Filtros…"_s, [this, id] { abrirFiltros(id); });
		accion(u"Copiar filtros"_s, [this, id] { filtrosCopiados_ = id; })
			->setEnabled(!entrada->contenido.filtros.isEmpty());
		const QUuid origen = filtrosCopiados_;
		accion(u"Pegar filtros"_s, [this, id, origen] {
			cambiar(u"Pegar filtros"_s, [&](Proyecto &p) { p.copiarFiltros(origen, id); });
		})->setEnabled(proyecto_->buscar(origen) != nullptr);
	}
	accion(u"Quitar"_s, [this, id] { quitar(id); });
	menu->popup(punto);
}

void Ventana::menuVolumen(const QUuid &id, const QPoint &punto)
{
	const Entrada *entrada = proyecto_->buscar(id);
	if (!entrada)
		return;
	const int antes = qRound(entrada->contenido.volumen * 100);
	auto *menu = new QMenu(this);
	menu->setObjectName(u"menuVolumen"_s);
	auto *fila = new QWidget;
	auto *en = new QHBoxLayout(fila);
	en->setContentsMargins(12, 6, 12, 6);
	auto *barra = new QSlider(Qt::Horizontal);
	barra->setRange(0, 100);
	barra->setValue(antes);
	barra->setFixedWidth(160);
	auto *cifra = new QLabel(u"%1 %"_s.arg(antes));
	cifra->setFixedWidth(42);
	en->addWidget(new QLabel(u"Volumen"_s));
	en->addWidget(barra);
	en->addWidget(cifra);
	auto *accion = new QWidgetAction(menu);
	accion->setDefaultWidget(fila);
	menu->addAction(accion);
	// Se oye al arrastrar; en la bóveda entra una sola vez, al cerrar.
	connect(barra, &QSlider::valueChanged, this, [this, id, cifra](int valor) {
		cifra->setText(u"%1 %"_s.arg(valor));
		motor_.probarVolumen(id, valor / 100.0);
	});
	connect(menu, &QMenu::aboutToHide, this, [this, id, menu, barra, antes] {
		const int valor = barra->value();
		menu->deleteLater();
		if (valor == antes)
			return;
		cambiar(u"Volumen"_s, [&](Proyecto &p) {
			if (const Entrada *e = p.buscar(id)) {
				Entrada otra = *e;
				otra.contenido.volumen = valor / 100.0;
				p.actualizar(otra);
			}
		});
	}, Qt::QueuedConnection);
	menu->popup(punto);
}

void Ventana::agregarArchivos(const QStringList &rutas)
{
	if (rutas.isEmpty())
		return;
	QList<Rechazo> rechazados;
	cambiar(u"Agregar archivos"_s, [&](Proyecto &p) {
		QSet<QUuid> antes;
		for (const Entrada &e : p.entradas())
			antes.insert(e.id);
		rechazados = p.agregarArchivos(rutas).rechazados;
		QList<QUuid> nuevas;
		for (const Entrada &e : p.entradas())
			if (!antes.contains(e.id))
				nuevas.append(e.id);
		destinoInicial(p, nuevas);
	});
	if (!rechazados.isEmpty()) {
		// El motivo ya nombra el archivo.
		QStringList lineas;
		for (const Rechazo &r : rechazados)
			lineas.append(r.motivo);
		dialogos.informar(this, u"Archivos no agregados"_s, lineas.join(u'\n'));
	}
}

void Ventana::agregarUna(Entrada entrada)
{
	cambiar(u"Agregar"_s, [this, &entrada](Proyecto &p) { destinoInicial(p, {p.agregar(entrada)}); });
}

bool Ventana::agregarRecibido(const QString &ruta, const QString &nombre)
{
	QUuid nueva;
	cambiar(u"Aceptar recibido"_s, [&](Proyecto &p) {
		nueva = p.agregarArchivo(ruta).id;
		if (nueva.isNull())
			return;
		if (!nombre.isEmpty())
			p.renombrar(nueva, nombre);
		destinoInicial(p, {nueva});
	});
	return !nueva.isNull();
}

void Ventana::pintarRecibidos(int cuantos)
{
	botonRecibidos_->setText(cuantos ? u"Recibidos (%1)"_s.arg(cuantos) : u"Recibidos"_s);
	Estilo::marcar(botonRecibidos_, "clase", cuantos ? u"previo"_s : QString());
}

void Ventana::pintarTelefonos(bool encendido, int conectados)
{
	// Encendido se ve por el color; con gente dentro, además cuántos.
	const QString icono{QChar(Estilo::Icono::telefono)};
	botonTelefonos_->setText(encendido && conectados ? u"%1 %2"_s.arg(icono).arg(conectados) : icono);
	botonTelefonos_->setToolTip(!encendido ? u"Teléfonos: apagado"_s
											: u"Teléfonos: encendido, %1 conectados"_s.arg(conectados));
	Estilo::marcar(botonTelefonos_, "activo", encendido ? u"sala"_s : QString());
}

void Ventana::abrirAjustes(const QUuid &id)
{
	const Entrada *actual = proyecto_->buscar(id);
	if (!actual)
		return;
	const Entrada antes = *actual;
	Entrada entrada = antes;
	MasAjustes mas;
	mas.filtros = [this, &antes](QWidget *padre, Contenido &c) {
		editarFiltros(padre, motor_, dialogos, antes, c);
	};
	mas.opciones = [this, &antes](QWidget *padre, Contenido &c) {
		editarOpciones(padre, motor_, dialogos, antes, c);
	};
	if (!editarEntrada(this, *proyecto_, dialogos, entrada, mas)) {
		motor_.probarContenido(id, antes.contenido);
		return;
	}
	const Contenido &a = antes.contenido, &b = entrada.contenido;
	const bool seNota = a.dato != b.dato || a.inicioMs != b.inicioMs || a.finMs != b.finMs;
	if (seNota && enUso(id) &&
		!dialogos.confirmar(this, u"Cambiar algo al aire"_s,
							u"«%1» está al aire. El cambio se verá enseguida."_s.arg(antes.nombre), u"Cambiar"_s))
		return;
	cambiar(u"Ajustes"_s, [&entrada](Proyecto &p) { p.actualizar(entrada); });
}

QString Ventana::carpetaGrabaciones() const
{
	return config_.carpeta.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)
									 : config_.carpeta;
}

void Ventana::menuGrabar()
{
	auto *menu = new QMenu(this);
	menu->setObjectName(u"menuGrabar"_s);
	connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
	QAction *pausar = menu->addAction(motor_.grabacionPausada() ? u"Seguir grabando"_s : u"Pausar"_s);
	pausar->setObjectName(u"pausarGrabacion"_s);
	connect(
		pausar, &QAction::triggered, this,
		[this] {
			motor_.pausarGrabacion(!motor_.grabacionPausada());
			actualizar();
		},
		Qt::QueuedConnection);
	QAction *detener = menu->addAction(u"Detener la grabación"_s);
	detener->setObjectName(u"detenerGrabacion"_s);
	connect(
		detener, &QAction::triggered, this,
		[this] {
			if (motor_.grabando())
				alternarGrabacion();
		},
		Qt::QueuedConnection);
	menu->popup(grabar_->mapToGlobal(QPoint(0, grabar_->height())));
}

void Ventana::alternarGrabacion()
{
	if (motor_.grabando()) {
		if (config_.confirmarDetenerGrabacion &&
			!dialogos.confirmar(this, u"Detener la grabación"_s, u"¿Detener la grabación?"_s, u"Detener"_s))
			return;
		const QString archivo = motor_.archivoGrabacion();
		motor_.detenerGrabacion();
		avisar(u"Grabación guardada en %1"_s.arg(QDir::toNativeSeparators(archivo)));
	} else {
		empezarGrabacion();
	}
	actualizar();
}

bool Ventana::empezarGrabacion()
{
	const QString motivo = motor_.grabar(carpetaGrabaciones());
	if (!motivo.isEmpty())
		dialogos.informar(this, u"Grabación"_s, motivo);
	else {
		quitarAviso(u"grabacion"_s);
		repeticionSola();
	}
	return motivo.isEmpty();
}

void Ventana::closeEvent(QCloseEvent *evento)
{
	if (copia_) {
		avisar(u"Se está copiando el proyecto: espera a que termine o cancela la copia antes de salir."_s);
		evento->ignore();
		return;
	}
	// El control no sigue moviendo la cámara mientras se cierra.
	if (mando_)
		mando_->suspender();
	if (editor_ && !editor_->puedeCerrar()) {
		evento->ignore();
		return;
	}
	if (guardar_ || motor_.transmitiendo()) {
		const bool ocupado = hayAlgoEnUso() || salidaSala_->visible();
		const QString texto = motor_.transmitiendo()
								  ? u"Se está transmitiendo. Si cierras, la transmisión se corta. ¿Cerrar?"_s
								  : u"Hay algo al aire, sonando o grabándose. ¿Cerrar?"_s;
		if (ocupado && !dialogos.confirmar(this, u"Cerrar el programa"_s, texto, u"Cerrar"_s)) {
			evento->ignore();
			return;
		}
	}
	if (guardar_) {
		// Sin destino no hay dónde guardar lo hecho sin preguntar.
		if (retenido_ && !proyecto_->entradas().isEmpty() ? !dejarProyecto()
														  : !asegurarGuardado(u"Salir sin guardar"_s)) {
			evento->ignore();
			return;
		}
		ajustes_.setValue(u"ventana"_s, saveGeometry());
	}
	// Una actualización nunca se instala si se cierra al aire o grabando.
	const bool estabaOcupado = motor_.ocupado();
	cerrarVista();
	detenerTransmision();
	motor_.detenerGrabacion();
	motor_.detenerRepeticion();
	motor_.detenerCamaraVirtual();
	if (!estabaOcupado)
		actualizador_->instalarPendiente();
	salidaSala_->cerrar();
	for (SalidaSala *salida : otrasSalidas_)
		salida->cerrar();
	os_inhibit_sleep_set_active(suspension_, false);
	sinSuspension_ = false;
	evento->accept();
}

bool Ventana::restaurarGeometria()
{
	const QByteArray geometria = ajustes_.value(u"ventana"_s).toByteArray();
	return !geometria.isEmpty() && restoreGeometry(geometria);
}

// ---- Configuración y perfiles ------------------------------------------------

QString Ventana::clave() const
{
	return leerClave(perfiles_.base(perfiles_.activo()) + u".clave"_s);
}

QString Ventana::claveIlegible() const
{
	bool ilegible = false;
	leerClave(perfiles_.base(perfiles_.activo()) + u".clave"_s, &ilegible);
	return ilegible ? u"La clave guardada no se puede leer en este PC; escríbela de nuevo."_s : QString();
}

void Ventana::usarPerfil()
{
	quitarAviso(u"perfil"_s);
	quitarAviso(u"clave"_s);
	QString aviso;
	Configuracion c = perfiles_.cargar(&aviso);
	if (!aviso.isEmpty())
		fijarAviso({u"perfil"_s, u"Problema con el perfil"_s, aviso, true});
	if (const QString ilegible = claveIlegible(); !ilegible.isEmpty())
		fijarAviso({u"clave"_s, u"Falta la clave de transmisión"_s, ilegible, false});
	// Lo que antes se guardaba aparte.
	if (c.carpeta.isEmpty())
		c.carpeta = ajustes_.value(u"grabaciones"_s).toString();
	const QString motivo = motor_.aplicarConfiguracion(c);
	config_ = motivo.isEmpty() ? c : motor_.configuracion();
	actualizador_->ponerDireccion(config_.actualizaciones);
	motor_.ocultar(QStringList{clave()} + preparacion_->canal().secretos());
	ponerAtajos();
	control_->configurar();
	if (mando_)
		mando_->configurar();
	if (!motivo.isEmpty())
		avisar(motivo);
}

QString Ventana::aplicarConfiguracion(const Configuracion &nueva, const std::optional<QString> &claveNueva)
{
	const Configuracion antes = config_;
	const bool video = nueva.baseAncho != antes.baseAncho || nueva.baseAlto != antes.baseAlto ||
					   nueva.salidaAncho != antes.salidaAncho || nueva.salidaAlto != antes.salidaAlto ||
					   nueva.cuadros != antes.cuadros || nueva.escalado != antes.escalado ||
					   nueva.formatoColor != antes.formatoColor || nueva.espacioColor != antes.espacioColor ||
					   nueva.rangoColor != antes.rangoColor || nueva.frecuencia != antes.frecuencia ||
					   nueva.canales != antes.canales;
	// Rehacer el video reabre todo lo que está puesto.
	if (video && sesion_ && !motor_.ocupado() && hayAlgoEnUso() &&
		!dialogos.confirmar(this, u"Cambiar el video"_s,
							u"Lo que está al aire se volverá a abrir desde el principio. ¿Continuar?"_s,
							u"Cambiar"_s))
		return u"No se cambió nada."_s;
	const QString motivo = motor_.aplicarConfiguracion(nueva);
	if (!motivo.isEmpty())
		return motivo;
	config_ = nueva;
	// La ventana para ClickShare va a la resolución del lienzo.
	salidaSala_->ajustar();
	control_->configurar();
	if (mando_)
		mando_->configurar();
	actualizador_->ponerDireccion(config_.actualizaciones);
	// Con la transmisión en marcha solo la tasa de bits cambia de verdad.
	if (motor_.transmitiendo() && nueva.ajustesCodificador != antes.ajustesCodificador)
		motor_.cambiarTasa(nueva.ajustesCodificador.value(u"bitrate"_s).toInt(6000));
	if (claveNueva) {
		motor_.ocultar({*claveNueva});
		const QString error = guardarClave(perfiles_.base(perfiles_.activo()) + u".clave"_s, *claveNueva);
		if (!error.isEmpty())
			return error;
		quitarAviso(u"clave"_s);
	}
	const QString error = perfiles_.guardar(config_);
	if (nueva.atajos != antes.atajos)
		ponerAtajos();
	if (sesion_)
		actualizar();
	return error;
}

QString Ventana::cambiarPerfil(const QString &nombre)
{
	if (motor_.ocupado())
		return u"No se puede cambiar de perfil mientras se transmite o se graba."_s;
	if (!perfiles_.cambiar(nombre))
		return u"Ese perfil ya no existe."_s;
	usarPerfil();
	actualizar();
	return {};
}

QString Ventana::crearPerfil(const QString &nombre, const Configuracion &base)
{
	if (motor_.ocupado())
		return u"No se puede cambiar de perfil mientras se transmite o se graba."_s;
	const QString motivo = perfiles_.crear(nombre, base);
	if (motivo.isEmpty())
		usarPerfil();
	return motivo;
}

QString Ventana::quitarPerfil()
{
	if (motor_.ocupado())
		return u"No se puede cambiar de perfil mientras se transmite o se graba."_s;
	const QString motivo = perfiles_.quitar(perfiles_.activo());
	if (motivo.isEmpty())
		usarPerfil();
	return motivo;
}

QString Ventana::importarPerfil(const QString &ruta)
{
	if (motor_.ocupado())
		return u"No se puede cambiar de perfil mientras se transmite o se graba."_s;
	const QString motivo = perfiles_.importar(ruta);
	if (motivo.isEmpty())
		usarPerfil();
	return motivo;
}

QString Ventana::motivoBloqueo() const
{
	if (motor_.transmitiendo())
		return u"Estás transmitiendo. Solo puedes cambiar la tasa de bits; el destino, el codificador, el video "
			   u"y el audio se desbloquean al terminar."_s;
	if (motor_.grabando())
		return u"Estás grabando. El formato, la codificación de la grabación, el video y el audio se desbloquean "
			   u"al detenerla."_s;
	return {};
}

// ---- Composiciones ------------------------------------------------------------

void Ventana::nuevaComposicion()
{
	const QString vacia = u"Vacía"_s;
	QStringList botones{vacia};
	botones << nombresDePlantillas() << u"Cancelar"_s;
	const int i = dialogos.elegir(this, u"Nueva composición"_s, u"¿Con qué se empieza?"_s, botones);
	if (i < 0 || i >= botones.size() - 1)
		return;
	int numero = 1;
	const auto existe = [this](const QString &nombre) {
		return std::ranges::any_of(proyecto_->entradas(), [&](const Entrada &e) { return e.nombre == nombre; });
	};
	while (existe(u"Composición %1"_s.arg(numero)))
		++numero;
	Entrada nueva = nuevaEntrada(TipoContenido::Composicion, u"Composición %1"_s.arg(numero));
	if (i > 0)
		nueva.piezas = piezasDePlantilla(botones.at(i), *proyecto_, dialogos.camaras());
	nueva.id = QUuid::createUuid();
	agregarUna(nueva);
	abrirEditor(nueva.id);
}

void Ventana::abrirEditor(const QUuid &id)
{
	const Entrada *composicion = proyecto_->buscar(id);
	if (!composicion || composicion->contenido.tipo != TipoContenido::Composicion || editor_)
		return;
	EntornoEditor entorno;
	entorno.proyecto = [this]() -> const Proyecto & { return *proyecto_; };
	entorno.aplicar = [this](const Entrada &copia) {
		const Entrada *actual = proyecto_->buscar(copia.id);
		if (actual && *actual == copia)
			return true;
		bool hecho = false;
		cambiar(u"Editar «%1»"_s.arg(copia.nombre), [&](Proyecto &p) { hecho = p.actualizar(copia); });
		return hecho;
	};
	entorno.previsualizar = [this, id] { sesion_->ponerEnPrevio(id); };
	entorno.alAire = [this, id] {
		QStringList donde;
		for (const Salida &s : proyecto_->salidas())
			if (sesion_->alAire(s.id) == id && !sesion_->enNegro(s.id))
				donde.append(s.nombre);
		return donde.join(u", "_s);
	};
	// Se cierra desde un botón suyo.
	entorno.cerrar = [this] { cerrarEditor(); };
	editor_ = new Editor(motor_, dialogos, std::move(entorno), *composicion);
	centro_->addWidget(editor_);
	centro_->setCurrentWidget(editor_);
}

void Ventana::cerrarEditor()
{
	if (!editor_)
		return;
	editor_->soltar();
	centro_->setCurrentIndex(0);
	centro_->removeWidget(editor_);
	editor_->setObjectName({});
	editor_->hide();
	editor_->deleteLater();
	editor_ = nullptr;
	actualizar();
}

void Ventana::abrirEntrada(const QUuid &id)
{
	const Entrada *e = proyecto_->buscar(id);
	if (e && e->contenido.tipo == TipoContenido::Composicion)
		abrirEditor(id);
	else
		abrirAjustes(id);
}

void Ventana::abrirConfiguracion(const QString &seccion)
{
	// Mientras se arma la pantalla no se puede mirar el control: la cámara se para antes.
	if (mando_)
		mando_->suspender();
	if (!configurando_) {
		configurando_ = new PantallaConfiguracion(*this);
		pantallas_->addWidget(configurando_);
	}
	pantallas_->setCurrentWidget(configurando_);
	if (!seccion.isEmpty())
		configurando_->mostrarSeccion(seccion);
}

void Ventana::cerrarConfiguracion()
{
	if (!configurando_)
		return;
	aprender_ = nullptr;
	pantallas_->setCurrentIndex(0);
	pantallas_->removeWidget(configurando_);
	// Se llama desde uno de sus botones.
	configurando_->setObjectName({});
	configurando_->deleteLater();
	configurando_ = nullptr;
	actualizar();
}

// ---- Asistente de primer inicio -----------------------------------------------

void Ventana::abrirAsistente()
{
	// Mientras se arma la pantalla no se puede mirar el control: la cámara se para antes.
	if (mando_)
		mando_->suspender();
	if (motor_.ocupado()) {
		avisar(u"El asistente se abre cuando no se esté transmitiendo ni grabando."_s);
		return;
	}
	if (editor_ && !editor_->puedeCerrar())
		return;
	if (editor_)
		cerrarEditor();
	cerrarConfiguracion();
	cerrarVista();
	if (!asistente_) {
		asistente_ = new Asistente(*this);
		asistente_->alCerrar = [this] {
			// Se llama desde uno de sus botones.
			QMetaObject::invokeMethod(this, [this] { cerrarAsistente(); }, Qt::QueuedConnection);
		};
		pantallas_->addWidget(asistente_);
	}
	pantallas_->setCurrentWidget(asistente_);
}

void Ventana::cerrarAsistente()
{
	if (!asistente_)
		return;
	ajustes_.setValue(u"asistente"_s, true);
	pantallas_->setCurrentIndex(0);
	pantallas_->removeWidget(asistente_);
	delete asistente_;
	asistente_ = nullptr;
	actualizar();
}

void Ventana::asistenteSiPrimeraVez()
{
	if (!ajustes_.contains(u"asistente"_s) && !retenido_ && proyecto_->entradas().isEmpty())
		abrirAsistente();
}

void Ventana::cambiarDesdeAsistente(const std::function<void(Proyecto &)> &modificar)
{
	cambiar(u"Preparar este PC"_s, modificar);
	actualizar();
}

// ---- Vista de todas las entradas ----------------------------------------------

QList<MonitorDelPc> Ventana::monitoresParaVista() const
{
	// Los de la sala y las demás salidas, aunque estén cerradas la sala, no se ofrecen.
	QStringList ocupados{salidaSala_->monitorRecordado()};
	if (retornoActivo())
		ocupados.append(ajustes_.value(u"salida/"_s + QUuid(Salidas::retorno).toString(QUuid::WithoutBraces) +
									   u"/monitor"_s)
							.toString());
	for (const SalidaSala *s : otrasSalidas_)
		if (s->visible())
			ocupados.append(s->monitorRecordado());
	QList<MonitorDelPc> libres;
	for (const MonitorDelPc &m : dialogos.monitores())
		if (!ocupados.contains(m.id))
			libres.append(m);
	return libres;
}

void Ventana::abrirVista(const QString &monitor)
{
	if (asistente_ || (editor_ && !editor_->puedeCerrar()))
		return;
	QScreen *pantalla = nullptr;
	if (!monitor.isEmpty()) {
		const bool libre = std::ranges::any_of(monitoresParaVista(),
											   [&monitor](const MonitorDelPc &m) { return m.id == monitor; });
		for (QScreen *p : QGuiApplication::screens())
			if (libre && SalidaSala::identificador(p) == monitor)
				pantalla = p;
		if (!pantalla) {
			avisar(u"Esa pantalla no se puede usar: es la de la sala o no está conectada."_s);
			return;
		}
	}
	if (editor_)
		cerrarEditor();
	cerrarConfiguracion();
	cerrarVista();
	vista_ = new VistaEntradas(*this);
	monitorVista_ = monitor;
	vista_->alCerrar = [this] {
		QMetaObject::invokeMethod(this, [this] { cerrarVista(); }, Qt::QueuedConnection);
	};
	vista_->menuDePantallas = [this](QMenu &menu) {
		menu.addSeparator();
		const auto ir = [this](const QString &id) {
			QMetaObject::invokeMethod(this, [this, id] { abrirVista(id); }, Qt::QueuedConnection);
		};
		if (!monitorVista_.isEmpty())
			menu.addAction(u"En la ventana del programa"_s, this, [ir] { ir({}); });
		for (const MonitorDelPc &m : monitoresParaVista())
			menu.addAction(u"Pantalla completa en %1%2"_s.arg(m.nombre,
															   m.principal ? u", la del operador"_s : QString()),
						   this, [ir, id = m.id] { ir(id); });
	};
	if (!pantalla) {
		pantallas_->addWidget(vista_);
		pantallas_->setCurrentWidget(vista_);
	} else {
		vista_->setParent(this, Qt::Window | Qt::FramelessWindowHint);
		vista_->setWindowTitle(u"Todas las entradas"_s);
		vista_->setAttribute(Qt::WA_QuitOnClose, false);
		vista_->setScreen(pantalla);
		vista_->setGeometry(pantalla->geometry());
		vista_->showFullScreen();
		if (pantalla != QGuiApplication::primaryScreen())
			activateWindow();
	}
	vista_->setFocus();
	vista_->actualizar();
}

void Ventana::cerrarVista()
{
	if (!vista_)
		return;
	if (monitorVista_.isEmpty()) {
		pantallas_->setCurrentIndex(0);
		pantallas_->removeWidget(vista_);
	}
	delete vista_;
	vista_ = nullptr;
	monitorVista_.clear();
	actualizar();
}

// Si la sala pasó a la pantalla donde está la vista, manda la sala.
void Ventana::revisarVista()
{
	if (!vista_ || monitorVista_.isEmpty())
		return;
	const auto ocupado = [this](const SalidaSala &salida) {
		return salida.visible() && salida.monitorRecordado() == monitorVista_;
	};
	if (ocupado(*salidaSala_) || (retornoActivo() && ocupado(retorno())))
		cerrarVista();
}

// ---- Teclado MIDI o botonera ---------------------------------------------------

void Ventana::iniciarMidi(std::unique_ptr<AparatosMidi> aparatos, int cadaMs)
{
	midi_ = std::make_unique<EntradaMidi>(std::move(aparatos), cadaMs);
	midi_->alMensaje = [this](quint32 crudo) { recibirMidi(crudo); };
}

void Ventana::recibirMidi(quint32 crudo)
{
	const auto mensaje = MensajeMidi::de(crudo);
	if (!mensaje)
		return;
	if (aprender_) {
		// Soltar una tecla no enseña nada.
		if (mensaje->tipo == MensajeMidi::Tipo::Nota && !mensaje->valor)
			return;
		const auto con = std::exchange(aprender_, nullptr);
		con(*mensaje);
		return;
	}
	const auto orden = lectorMidi_.leer(config_.midi, *mensaje);
	// Como el teclado: no actúa con una pregunta o un menú delante.
	if (!orden || QApplication::activeModalWidget() || QApplication::activePopupWidget() ||
		!admiteAtajo(orden->accion))
		return;
	if (esVolumenMidi(orden->accion))
		volumenMidi(orden->accion, orden->volumen);
	else
		ejecutarAtajo(orden->accion);
}

void Ventana::volumenMidi(const QString &accion, double volumen)
{
	const QStringList partes = accion.split(u':');
	QUuid id;
	if (partes.value(1) == u"general"_s) {
		motor_.probarGeneral(volumen);
	} else {
		if (partes.value(1) == u"mesa"_s)
			id = proyecto_->mesa();
		else if (partes.value(1) == u"ambiente"_s)
			id = proyecto_->ambiente();
		else if (const int n = partes.value(2).toInt(); n >= 1 && n <= proyecto_->entradas().size())
			id = proyecto_->entradas().at(n - 1).id;
		if (!proyecto_->buscar(id))
			return;
		motor_.probarVolumen(id, volumen);
	}
	// Mientras se mueve solo se oye; al parar entra en la bóveda en un solo paso.
	volumenesMidi_.insert(id, volumen);
	asentarMidi_.start();
}

void Ventana::asentarVolumenesMidi()
{
	const QHash<QUuid, double> puestos = std::exchange(volumenesMidi_, {});
	cambiar(u"Volumen"_s, [&puestos](Proyecto &p) {
		for (auto it = puestos.constBegin(); it != puestos.constEnd(); ++it) {
			if (it.key().isNull()) {
				p.ponerGeneral(it.value(), p.generalSilenciado());
			} else if (const Entrada *e = p.buscar(it.key())) {
				Entrada otra = *e;
				otra.contenido.volumen = it.value();
				p.actualizar(otra);
			}
		}
	});
	actualizar();
}

// ---- Cámara PTZ ----------------------------------------------------------------

void Ventana::abrirCamara()
{
	if (!paginaCamara_) {
		paginaCamara_ = new PaginaCamara(*this, *control_);
		pantallas_->addWidget(paginaCamara_);
	}
	pantallas_->setCurrentWidget(paginaCamara_);
	paginaCamara_->setFocus();
	paginaCamara_->actualizar();
}

void Ventana::cerrarCamara()
{
	if (paginaCamara_ && pantallas_->currentWidget() == paginaCamara_) {
		pantallas_->setCurrentIndex(0);
		setFocus();
		actualizar();
	}
}

void Ventana::ponerCamaras(const QUuid &ptz, const QUuid &general)
{
	cambiar(u"Cámaras"_s, [&](Proyecto &p) {
		p.ponerCamaraPtz(ptz);
		p.ponerCamaraGeneral(general);
	});
}

bool Ventana::event(QEvent *evento)
{
	// Con otra ventana delante no llega la orden de soltar.
	if (evento->type() == QEvent::WindowDeactivate && paginaCamara_)
		paginaCamara_->soltar();
	return QMainWindow::event(evento);
}

// ---- Salidas ------------------------------------------------------------------

void Ventana::agregarSalida(const QString &nombre)
{
	cambiar(u"Agregar salida"_s, [&nombre](Proyecto &p) { p.agregarSalida(nombre); });
}

void Ventana::renombrarSalida(const QUuid &id, const QString &nombre)
{
	if (!nombre.isEmpty())
		cambiar(u"Renombrar salida"_s, [&](Proyecto &p) { p.renombrarSalida(id, nombre); });
}

void Ventana::quitarSalida(const QUuid &id)
{
	const Proyecto antes = *proyecto_;
	const QString motivo = sesion_->quitarSalida(id);
	if (!motivo.isEmpty()) {
		avisar(motivo);
		return;
	}
	delete otrasSalidas_.take(id);
	historial_->anotar(u"Quitar salida"_s, antes);
	bovedaCambiada();
}

SalidaSala &Ventana::salidaDe(const QUuid &id)
{
	if (id == Salidas::sala)
		return *salidaSala_;
	SalidaSala *&salida = otrasSalidas_[id];
	if (!salida) {
		const Salida *datos = proyecto_->buscarSalida(id);
		salida = new SalidaSala(motor_, this, ajustes_, id, datos                  ? datos->nombre
								: id == Salidas::retorno ? u"Retorno"_s
								                         : u"Salida"_s);
		salida->alAviso = [this](const QString &texto) { avisar(texto); };
		salida->alCambiar = [this] { actualizar(); };
		conectarSalida(*salida);
		// Elegirle pantalla en el menú también lo activa.
		if (id == Salidas::retorno)
			salida->alCambiar = [this, salida = salida] {
				if (salida->visible())
					ajustes_.setValue(u"retorno/activo"_s, true);
				actualizar();
			};
	}
	return *salida;
}

void Ventana::capturarSalida(const QUuid &id)
{
	const Salida *salida = proyecto_->buscarSalida(id);
	const QImage imagen = motor_.capturar(id);
	QDir().mkpath(carpetaGrabaciones());
	const QString ruta = QDir(carpetaGrabaciones())
							 .filePath(u"captura %1 %2.png"_s.arg(
								 salida ? salida->nombre : u"salida"_s,
								 QDateTime::currentDateTime().toString(u"yyyy-MM-dd HH-mm-ss-zzz"_s)));
	avisar(!imagen.isNull() && imagen.save(ruta) ? u"Captura guardada en %1"_s.arg(QDir::toNativeSeparators(ruta))
												 : u"No se pudo guardar la captura."_s);
}

void Ventana::abrirFiltros(const QUuid &id)
{
	const Entrada *actual = proyecto_->buscar(id);
	if (!actual)
		return;
	Entrada entrada = *actual;
	const Entrada antes = entrada;
	if (editarFiltros(this, motor_, dialogos, antes, entrada.contenido))
		cambiar(u"Filtros"_s, [&entrada](Proyecto &p) { p.actualizar(entrada); });
}

// ---- Transmisión ---------------------------------------------------------------

QList<Comprobacion> Ventana::comprobaciones(bool deFondo)
{
	QList<Comprobacion> lista;
	const bool youtube = config_.servicio == u"youtube"_s;
	const DestinoEmision destino = destinoDe(config_, clave());
	const auto irA = [this](const char *seccion) {
		return [this, seccion] { abrirConfiguracion(QString::fromLatin1(seccion)); };
	};

	Comprobacion servicio{youtube ? u"YouTube"_s : u"Servidor"_s, {}, true, true, u"Configurar"_s, irA("emision")};
	if (const QString ilegible = claveIlegible(); !ilegible.isEmpty()) {
		servicio.bien = false;
		servicio.imprescindible = youtube;
		servicio.detalle = ilegible;
	} else if (youtube && destino.clave.isEmpty()) {
		servicio.bien = false;
		servicio.detalle = u"Falta la clave de transmisión."_s;
	} else if (destino.protocolo.isEmpty()) {
		servicio.bien = false;
		servicio.detalle = u"El servidor debe empezar por rtmp://, rtmps:// o srt://."_s;
	} else {
		servicio.detalle = youtube ? u"Clave guardada."_s : u"Servidor configurado."_s;
	}
	servicio.clave = u"servicio"_s;
	lista.append(servicio);

	Comprobacion internet{u"Internet"_s, {}, true, false, u"Configurar"_s, irA("emision")};
	// SRT va por UDP: no hay conexión que probar sin transmitir.
	if (!destino.protocolo.isEmpty() && destino.protocolo != u"SRT"_s) {
		const QUrl url(destino.servidor);
		internet.probar = [this, host = url.host(),
						   puerto = url.port(destino.protocolo == u"RTMPS"_s ? 443 : 1935)](auto responder) {
			dialogos.probarConexion(host, puerto, [responder](bool bien) {
				responder(bien, bien ? u"El servidor contesta."_s
									 : u"El servidor no contesta. Revisa la conexión a internet."_s);
			});
		};
	} else {
		internet.detalle = u"No se puede probar sin transmitir."_s;
	}
	internet.clave = u"internet"_s;
	lista.append(internet);

	const qint64 libres = dialogos.discoLibre(carpetaGrabaciones());
	// Lo que ocupa una hora a la tasa de la transmisión, redondeando hacia arriba.
	const qint64 porHora = qint64(config_.ajustesCodificador.value(u"bitrate"_s).toInt(6000) + 192) * 450000;
	lista.append({u"Disco"_s,
				  u"%1 GB libres, unas %2 horas."_s.arg(libres / 1000000000).arg(libres / porHora),
				  libres >= 10000000000LL && libres >= porHora, false, u"Cambiar carpeta"_s, irA("grabacion")});
	lista.last().clave = u"disco"_s;

	const QStringList faltan = preparacion_->faltan(deFondo);
	lista.append({u"Archivos"_s,
				  faltan.isEmpty() ? u"Están todos."_s
								   : u"Faltan %1: %2"_s.arg(faltan.size()).arg(QFileInfo(faltan.first()).fileName()),
				  faltan.isEmpty(), false, u"Buscar"_s, [this] { buscarFaltantes(); }});
	lista.last().clave = u"archivos"_s;
	lista.last().alPreparar = !faltan.isEmpty();

	// Cada cámara por separado: que lleguen cuadros nuevos, no solo que la fuente exista.
	for (const Entrada &e : proyecto_->entradas()) {
		if (e.contenido.tipo != TipoContenido::Camara && e.contenido.tipo != TipoContenido::CamaraRed)
			continue;
		const auto vista = preparacion_->vigia().estado(e.id);
		const bool responde = motor_.camaraResponde(e.id);
		using Estado = ImagenCamara::Estado;
		Comprobacion camara{e.nombre, u"Llega imagen."_s, true, false, u"Revisar"_s,
							[this, id = e.id] { abrirAjustes(id); }};
		camara.clave = u"camara"_s;
		if (vista == Estado::Congelada) {
			camara.bien = false;
			camara.detalle = u"La imagen está congelada: no llegan cuadros nuevos."_s;
		} else if (vista == Estado::Negro) {
			camara.bien = false;
			camara.detalle = u"Llega la imagen en negro. Revisa la tapa del lente y si está encendida."_s;
		} else if (vista == Estado::Sin || (!vista && !responde)) {
			camara.bien = false;
			camara.detalle = u"No llega imagen. Revisa si está encendida y su cable."_s;
		} else if (vista == Estado::Comprobando) {
			camara.pendiente = true;
			camara.detalle = u"Comprobando…"_s;
		}
		lista.append(camara);
	}

	const Mesa mesa = motor_.mesa();
	const Entrada *deLaMesa = proyecto_->buscar(proyecto_->mesa());
	const QString comoMesa = deLaMesa ? deLaMesa->nombre : QString();
	lista.append({u"Mesa de sonido"_s,
				  mesa.estado == EstadoMesa::Bien && !mesa.suena
					  ? u"«%1» está conectada, en silencio."_s.arg(comoMesa)
				  : mesa.estado == EstadoMesa::Bien       ? u"Llega señal de «%1»."_s.arg(comoMesa)
				  : mesa.estado == EstadoMesa::SinSenal   ? u"No llega señal de «%1»."_s.arg(comoMesa)
				  : mesa.estado == EstadoMesa::Silenciada ? u"«%1» está silenciada."_s.arg(comoMesa)
				  : mesa.estado == EstadoMesa::Comprobando
					  ? u"Todavía no llega señal de «%1»: se está comprobando."_s.arg(comoMesa)
					  : u"No se ha dicho cuál entrada es la mesa."_s,
				  mesa.estado == EstadoMesa::Bien, false, u"Revisar"_s,
				  [this] { abrirConfiguracion(u"audio"_s); }});
	lista.last().clave = u"mesa"_s;
	// Lo que de verdad se oyó en la mezcla en los últimos tres segundos.
	const double pico = motor_.picoRecienteDb();
	const QString nivel = u"%1 dB"_s.arg(qRound(pico));
	lista.append({u"Sonido de la transmisión"_s,
				  proyecto_->generalSilenciado() ? u"La transmisión está silenciada."_s
				  : pico < -50 ? u"Casi no suena nada (%1). Haz una prueba de sonido."_s.arg(nivel)
				  : pico > -1  ? u"Está saturando (%1). Baja el volumen."_s.arg(nivel)
							   : u"Suena: pico de %1."_s.arg(nivel),
				  !proyecto_->generalSilenciado() && pico >= -50 && pico <= -1, false, u"Revisar"_s,
				  [this] { mostrarMezclador(); }});
	lista.last().alPreparar = false; // Antes de empezar el culto, el silencio es normal.

	const bool algo = !sesion_->alAire(Salidas::youtube).isNull() && !sesion_->enNegro(Salidas::youtube);
	lista.append({u"Imagen en YouTube"_s,
				  algo ? u"Hay algo puesto."_s : u"No hay nada puesto: se transmitiría en negro."_s, algo, false,
				  u"Volver a la bóveda"_s, [] {}});
	lista.last().alPreparar = false;

	comprobarSalidas(lista);
	if (controlDeJuego)
		if (std::optional<Comprobacion> control = controlDeJuego()) {
			control->clave = u"control"_s;
			lista.append(*control);
		}
	preparacion_->agregarComprobaciones(lista);
	return lista;
}

void Ventana::alternarTransmision()
{
	if (motor_.transmitiendo()) {
		if (config_.confirmarDetener &&
			!dialogos.confirmar(this, u"Detener la transmisión"_s, u"¿Detener la transmisión?"_s, u"Detener"_s))
			return;
		detenerTransmision();
		return;
	}
	bool grabar = config_.grabarAlTransmitir;
	const QString accion = config_.servicio == u"youtube"_s ? u"Transmitir a YouTube"_s : u"Transmitir"_s;
	const bool adelante = antesDeTransmitir(this, [this] { return comprobaciones(); }, accion, grabar);
	if (!adelante)
		return;
	if (grabar != config_.grabarAlTransmitir) {
		Configuracion c = config_;
		c.grabarAlTransmitir = grabar;
		aplicarConfiguracion(c, std::nullopt);
	}
	iniciarTransmision();
}

void Ventana::iniciarTransmision()
{
	// Ya se está preparando YouTube: un segundo clic no empieza otra.
	if (preparandoEmision_)
		return;
	CanalYoutube &canal = preparacion_->canal();
	if (!canal.necesitaPreparar()) {
		emitir();
		return;
	}
	// El canal crea la transmisión si hace falta; a los pocos segundos se emite igual.
	preparandoEmision_ = true;
	actualizar();
	canal.antesDeEmitir([this] {
		preparandoEmision_ = false;
		emitir();
		actualizar();
	});
}

void Ventana::emitir()
{
	const DestinoEmision destino = destinoDe(config_, clave());
	if (config_.servicio == u"youtube"_s && destino.clave.isEmpty()) {
		const QString ilegible = claveIlegible();
		dialogos.informar(this, u"Transmisión"_s,
						  ilegible.isEmpty() ? u"Falta la clave de transmisión."_s : ilegible);
		return;
	}
	bool falloCodificador = false;
	QString motivo = arrancarEmision ? arrancarEmision(destino, &falloCodificador)
									 : motor_.transmitir(destino, &falloCodificador);
	if (!motivo.isEmpty() && falloCodificador &&
		dialogos.confirmar(this, u"No arrancó el codificador"_s,
						   u"%1\n\n¿Transmitir con x264, que usa el procesador?"_s.arg(motivo), u"Usar x264"_s)) {
		Configuracion c = config_;
		c.codificador = u"obs_x264"_s;
		c.ajustesCodificador = {};
		aplicarConfiguracion(c, std::nullopt);
		motivo = motor_.transmitir(destino);
	}
	if (!motivo.isEmpty()) {
		dialogos.informar(this, u"Transmisión"_s, motivo);
		actualizar();
		return;
	}
	repeticionSola();
	preparacion_->canal().emisionEmpezada();
	// Al aire se trabaja viendo los monitores.
	preparacion_->ocultar();
	// Si el programa se cierra de golpe, al volver se ofrece seguir.
	ajustes_.setValue(u"transmitiendo"_s, true);
	ajustes_.sync();
	recientesEstados_.clear();
	quitarAviso(u"transmision"_s);
	if (config_.grabarAlTransmitir && !motor_.grabando())
		empezarGrabacion();
	actualizar();
}

void Ventana::detenerTransmision()
{
	const bool habia = motor_.transmitiendo();
	motor_.detenerTransmision();
	preparacion_->canal().emisionTerminada();
	ajustes_.setValue(u"transmitiendo"_s, false);
	if (habia && sesion_)
		actualizar();
}

void Ventana::ofrecerSeguir()
{
	if (!ajustes_.value(u"transmitiendo"_s).toBool())
		return;
	ajustes_.setValue(u"transmitiendo"_s, false);
	// Nunca empieza solo.
	if (dialogos.confirmar(this, u"El programa se cerró transmitiendo"_s,
						   u"La última vez el programa se cerró mientras transmitía. ¿Seguir transmitiendo?"_s,
						   u"Seguir transmitiendo"_s))
		iniciarTransmision();
}

QString Ventana::alerta() const
{
	return alertas().value(0);
}

QStringList Ventana::alertas() const
{
	QList<Aviso> todos = fijos_;
	for (const Aviso &a : pasajeros_)
		if (!oculto(a.clave))
			todos.append(a);
	// Los graves primero.
	std::ranges::stable_partition(todos, [](const Aviso &a) { return a.grave; });
	QStringList titulos;
	for (const Aviso &a : todos)
		titulos.append(a.titulo);
	return titulos;
}

void Ventana::fijarAviso(const Aviso &aviso)
{
	fijos_.removeIf([&](const Aviso &a) { return a.clave == aviso.clave; });
	fijos_.append(aviso);
	pintarAvisos();
}

void Ventana::quitarAviso(const QString &clave)
{
	// Una página que se recuperó sola deja de estar marcada al cerrar su aviso.
	if (clave.startsWith(u"caida:"_s)) {
		const QUuid id = QUuid::fromString(clave.mid(6));
		if (paginasCaidas_.value(id)) {
			paginasCaidas_.remove(id);
			marcarCaidas();
		}
	}
	if (fijos_.removeIf([&](const Aviso &a) { return a.clave == clave; }))
		pintarAvisos();
}

void Ventana::pintarAvisos()
{
	struct Banda {
		Aviso aviso;
		bool fijo;
	};
	QList<Banda> bandas;
	for (const Aviso &a : fijos_)
		bandas.append({a, true});
	for (const Aviso &a : pasajeros_)
		if (!oculto(a.clave))
			bandas.append({a, false});
	std::ranges::stable_partition(bandas, [](const Banda &b) { return b.aviso.grave; });
	const bool enDirecto = estadoTransmision().activa || motor_.grabando();
	// De uno en uno, para no dejar sin sitio a la bóveda. Si cambia cuáles hay, se
	// vuelve al primero, que es el más grave.
	QString claves;
	for (const Banda &b : bandas)
		claves += b.aviso.clave + u'|';
	if (claves != avisosPuestos_) {
		avisosPuestos_ = claves;
		avisoVisto_ = 0;
	}
	const int cuantos = int(bandas.size());
	avisoVisto_ = cuantos ? avisoVisto_ % cuantos : 0;
	// El botón del aviso de la mesa cambia con esto.
	QString pintada = enDirecto ? u"directo\n"_s : QString();
	pintada += QString::number(avisoVisto_);
	for (const Banda &b : bandas)
		pintada += b.aviso.clave + u'|' + b.aviso.titulo + u'|' + b.aviso.texto + u'\n';
	// Solo si cambia: rehacerlas cada segundo se comería los clics.
	if (pintada == bandaPintada_)
		return;
	bandaPintada_ = pintada;

	for (QFrame *vieja : bandaAlerta_->findChildren<QFrame *>(u"alerta"_s)) {
		vieja->setObjectName({});
		vieja->hide();
		vieja->deleteLater();
	}
	for (const Banda &b : bandas) {
		auto *marco = new QFrame;
		marco->setObjectName(u"alerta"_s);
		marco->setProperty("clave", b.aviso.clave);
		marco->setProperty("grave", b.aviso.grave ? u"si"_s : u"no"_s);
		auto *fila = new QHBoxLayout(marco);
		fila->setContentsMargins(18, 6, 18, 6);
		auto *textos = new QVBoxLayout;
		auto *titulo = new QLabel(b.aviso.titulo);
		titulo->setStyleSheet(u"font-size: 16px; font-weight: 700;"_s);
		auto *texto = new QLabel(b.aviso.texto);
		texto->setWordWrap(true);
		textos->addWidget(titulo);
		textos->addWidget(texto);
		fila->addLayout(textos, 1);
		const auto boton = [&](const QString &rotulo, const char *nombre, std::function<void()> hacer) {
			auto *bot = Estilo::boton(rotulo, qstrcmp(nombre, "reintentarMesa") == 0 ? "claro" : "");
			bot->setObjectName(QString::fromLatin1(nombre));
			// En cola: la acción puede rehacer las bandas, con este botón dentro.
			connect(bot, &QPushButton::clicked, this, std::move(hacer), Qt::QueuedConnection);
			fila->addWidget(bot);
		};
		const QString clave = b.aviso.clave;
		if (clave == u"reconexion"_s)
			boton(u"Reintentar ahora"_s, "reintentar", [this] { motor_.reintentarAhora(); });
		if (clave == u"transmision"_s)
			boton(u"Volver a transmitir"_s, "volverATransmitir", [this] { iniciarTransmision(); });
		if (clave == u"grabacion"_s)
			boton(u"Volver a grabar"_s, "volverAGrabar", [this] {
				empezarGrabacion();
				actualizar();
			});
		if (clave.startsWith(u"caida:"_s))
			boton(u"Actualizar la página"_s, "actualizarPagina",
				  [this, id = QUuid::fromString(clave.mid(6))] { actualizarPagina(id); });
		if (clave == u"cierre"_s)
			boton(u"Guardar informe…"_s, "informeCierre", [this] { guardarInforme(); });
		if (clave == u"repeticion"_s)
			boton(u"Agregar a la bóveda"_s, "agregarRepeticion", [this] {
				agregarABoveda(ultimaRepeticion_);
				quitarAviso(u"repeticion"_s);
			});
		if (clave == u"mesa"_s)
			boton(u"Reintentar ahora"_s, "reintentarMesa", [this] { motor_.reintentarMesa(); });
		if (clave == u"mesaSilenciada"_s)
			boton(u"Activar"_s, "activarMesa", [this] {
				cambiar(u"Activar la mesa"_s, [](Proyecto &p) {
					if (const Entrada *e = p.buscar(p.mesa())) {
						Entrada otra = *e;
						otra.contenido.audio = true;
						if (otra.contenido.volumen <= 0)
							otra.contenido.volumen = 1;
						p.actualizar(otra);
					}
					p.ponerGeneral(p.volumenGeneral() > 0 ? p.volumenGeneral() : 1, false);
				});
				vigilar();
			});
		if (b.fijo)
			boton(u"Cerrar"_s, "cerrarAviso", [this, clave] { quitarAviso(clave); });
		else if (clave == u"mesa"_s && !enDirecto)
			// Sin nadie mirando no hace falta que vuelva cada minuto. Arriba se sigue viendo.
			boton(u"Ocultar hasta transmitir"_s, "ocultarAviso", [this] {
				mesaOculta_ = true;
				pintarAvisos();
			});
		else
			boton(u"Ocultar 1 minuto"_s, "ocultarAviso", [this, clave] {
				ocultos_[clave].start();
				pintarAvisos();
			});
		const int esta = int(&b - bandas.constData());
		if (cuantos > 1)
			boton(u"%1 de %2 ›"_s.arg(esta + 1).arg(cuantos), "otroAviso", [this] {
				++avisoVisto_;
				pintarAvisos();
			});
		bandaAlerta_->layout()->addWidget(marco);
		marco->setVisible(esta == avisoVisto_);
	}
	bandaAlerta_->setVisible(!bandas.isEmpty());
}

void Ventana::vigilar()
{
	const EstadoTransmision e = estadoTransmision();
	// Sin conexión no hay cuadros que comparar.
	if (e.activa && e.conectada) {
		recientesEstados_.append(e);
		if (recientesEstados_.size() > 10)
			recientesEstados_.removeFirst();
	} else {
		recientesEstados_.clear();
	}
	pasajeros_.clear();
	if (e.activa && e.reconectando) {
		const QString intento = config_.reintentos > 0
									? u"intento %1 de %2"_s.arg(e.reintento).arg(config_.reintentos)
									: u"intento %1"_s.arg(e.reintento);
		pasajeros_.append({u"reconexion"_s, u"Se cortó la conexión"_s,
						   u"Reintentando (%1). %2"_s.arg(intento, motor_.grabando() ? u"La grabación sigue."_s
																					: u"No se está grabando."_s),
						   true});
	}
	if (config_.avisarDisco && (motor_.ocupado() || e.activa)) {
		const qint64 libres = dialogos.discoLibre(carpetaGrabaciones());
		const qint64 porHora = qint64(config_.ajustesCodificador.value(u"bitrate"_s).toInt(6000) + 192) * 450000;
		if (libres < 10000000000LL || libres < porHora)
			pasajeros_.append(
				{u"disco"_s, u"Queda poco disco"_s,
				 u"%1 GB libres. Libera espacio o cambia la carpeta de grabaciones."_s.arg(libres / 1000000000)});
	}
	const EstadoTransmision antes = recientesEstados_.value(0);
	const int nuevos = e.cuadros - antes.cuadros;
	if (!recientesEstados_.isEmpty() && nuevos > 0) {
		// Más de un 2 % en los últimos diez segundos.
		if (e.congestion > 0.6f || (e.perdidosRed - antes.perdidosRed) * 50 > nuevos)
			pasajeros_.append({u"red"_s, u"Conexión inestable"_s,
							   u"Se están perdiendo cuadros por la red. Si sigue, baja la tasa de bits."_s});
		if ((e.perdidosCodificacion - antes.perdidosCodificacion + e.perdidosDibujo - antes.perdidosDibujo) * 50 >
			nuevos)
			pasajeros_.append({u"equipo"_s, u"El equipo está sobrecargado"_s,
							   u"No alcanza a procesar todos los cuadros. Cierra otros programas."_s});
	}
	avisosDeAudio();
	actualizador_->revisar();
	revisarVista();
	ocultos_.removeIf([](const auto &oculto) { return oculto.value().elapsed() >= 60000; });
	pintarAvisos();
}

bool Ventana::oculto(const QString &clave) const
{
	return ocultos_.contains(clave) || (mesaOculta_ && clave == u"mesa"_s);
}

void Ventana::mostrarMezclador()
{
	cerrarConfiguracion();
	if (editor_ && editor_->puedeCerrar())
		cerrarEditor();
	mezclador_->plegar(false);
	ajustes_.setValue(u"mezcladorPlegado"_s, false);
}

void Ventana::ponerMesa(const QUuid &entrada)
{
	cambiar(u"Mesa de sonido"_s, [&entrada](Proyecto &p) { p.ponerMesa(entrada); });
}

void Ventana::destinoInicial(Proyecto &p, const QList<QUuid> &nuevas) const
{
	if (config_.salidaMesa.isEmpty() || p.mesa().isNull())
		return;
	for (const QUuid &id : nuevas) {
		const Entrada *e = p.buscar(id);
		if (!e || soloAudio(e->contenido) ||
			(e->contenido.tipo != TipoContenido::Video && e->contenido.tipo != TipoContenido::Lista))
			continue;
		Entrada otra = *e;
		otra.contenido.recorrido = Recorrido::Mesa;
		p.actualizar(otra);
	}
}

// Se suman a los avisos pasajeros de cada segundo.
void Ventana::avisosDeAudio()
{
	const Mesa mesa = motor_.mesa();
	const Entrada *entrada = proyecto_->buscar(proyecto_->mesa());
	const QString nombre = entrada ? entrada->nombre : u"la consola"_s;

	static const char *colores[] = {"#8a909c", "#3fb96a", "#e05a4a", "#e8c23f", "#8a909c"};
	const QString texto = mesa.estado == EstadoMesa::Bien       ? u"Mesa: bien"_s
						  : mesa.estado == EstadoMesa::SinSenal ? u"Mesa: sin señal"_s
						  : mesa.estado == EstadoMesa::Silenciada
							  ? u"Mesa: silenciado"_s
						  : mesa.estado == EstadoMesa::Comprobando ? u"Mesa: comprobando"_s
																   : u"Mesa: sin configurar"_s;
	estadoMesa_->setText(u"<span style='color:%1'>●</span> %2"_s.arg(
		QString::fromLatin1(colores[int(mesa.estado)]), texto));

	const bool enDirecto = estadoTransmision().activa || motor_.grabando();
	if (!mesa.alerta || enDirecto)
		mesaOculta_ = false;
	if (mesa.alerta) {
		if (!sinSenalDesde_.isValid())
			sinSenalDesde_ = QDateTime::currentDateTime().addMSecs(-mesa.sinSenalMs);
		const QString que = mesa.motivo == Vigilancia::Motivo::Ausente
								? u"El equipo no encuentra el dispositivo. Revisa el cable USB de «%1»."_s
							: mesa.motivo == Vigilancia::Motivo::Muda
								? u"El dispositivo no entrega audio. Revisa el cable USB de «%1»."_s
							: mesa.motivo == Vigilancia::Motivo::Ceros
								? u"Llega silencio digital. Revisa en «%1» qué envía por el USB."_s
								: u"Llega un nivel muy bajo. Revisa los faders y el envío de «%1»."_s;
		pasajeros_.append({u"mesa"_s, u"No llega audio de la mesa"_s,
						   u"La entrada ya se reinició y sigue sin señal desde las %1. "_s.arg(
							   sinSenalDesde_.toString(u"HH:mm:ss"_s)) +
							   que.arg(nombre),
						   true});
	} else {
		sinSenalDesde_ = {};
		ocultos_.remove(u"mesa"_s);
	}
	const EstadoTransmision e = estadoTransmision();
	if (mesa.estado == EstadoMesa::Silenciada && e.activa)
		pasajeros_.append({u"mesaSilenciada"_s, u"La mesa está silenciada"_s,
						   u"Se está transmitiendo sin el sonido de «%1»."_s.arg(nombre), true});
	if (motor_.mesaSinSonido())
		pasajeros_.append({u"videoSinSonido"_s, u"Lo que va a la mesa puede salir sin sonido"_s,
						   u"La entrada de la mesa está silenciada, sin señal o sin configurar, o falta la salida "
						   u"hacia la mesa."_s,
						   true});
	if (entrada && motor_.recorrido(entrada->contenido) != Recorrido::Transmision)
		pasajeros_.append({u"bucle"_s, u"Riesgo de acople: la mesa se envía a la mesa"_s,
						   u"«%1» tiene como destino la propia mesa. Cámbialo a «La transmisión»."_s.arg(nombre), true});
	if (motor_.acopleAudifonos())
		pasajeros_.append({u"acople"_s, u"Riesgo de acople: los audífonos son la mesa"_s,
						   u"Los audífonos y la salida hacia la mesa son el mismo aparato, así que no se abren. Elige "
						   u"otros audífonos en Configuración, Audio."_s,
						   true});
	if (motor_.ambienteDuplicado())
		pasajeros_.append({u"ambiente"_s, u"El micrófono ambiente es el mismo aparato que la mesa"_s,
						   u"Se dejó callado para que la mezcla no suene dos veces. Elige para el ambiente otra entrada, "
						   u"que no vaya en la mezcla."_s,
						   false});
	const QStringList faltan = motor_.salidasAusentes();
	if (!faltan.isEmpty())
		pasajeros_.append({u"salidas"_s, u"Falta una salida de sonido"_s,
						   u"No se encuentra: %1. Se sigue intentando; no se usará otra."_s.arg(faltan.join(u", "_s)),
						   false});
}

void Ventana::resizeEvent(QResizeEvent *evento)
{
	QMainWindow::resizeEvent(evento);
	// Mientras no se haya elegido, el panel se pliega solo en una ventana estrecha.
	if (lateral_ && !ajustes_.contains(u"lateralPlegado"_s))
		lateral_->plegar(width() < 1300);
}

void Ventana::iniciarMando(std::unique_ptr<FuenteMandos> fuente)
{
	EntornoMando entorno;
	entorno.configuracion = [this]() -> const Configuracion & { return config_; };
	// En Configuración y en el asistente el control se prueba, no mueve la cámara.
	entorno.puedeMover = [this] {
		const QWidget *pantalla = pantallas_->currentWidget();
		return sesion_ && pantalla != configurando_ && pantalla != asistente_;
	};
	entorno.ejecutar = [this](const QString &accion) {
		if (admiteAtajo(accion))
			ejecutarAtajo(accion);
	};
	entorno.avisar = [this](const QString &texto) { avisar(texto); };
	entorno.enPrimerPlano = [] { return QApplication::activeWindow() != nullptr; };
	mando_ = std::make_unique<ControlMando>(std::move(fuente), *control_, std::move(entorno));
	// Su paso en la preparación, solo si hay un control o algo que arreglar.
	controlDeJuego = [this]() -> std::optional<Comprobacion> {
		const QString cual = mando_ ? mando_->texto() : QString();
		const QString problema = mando_ ? mando_->problema() : QString();
		if (cual.isEmpty() && problema.isEmpty())
			return std::nullopt;
		return Comprobacion{u"Control de juego"_s,
							problema.isEmpty() ? u"Conectado: "_s + cual : problema,
							problema.isEmpty(),
							false,
							u"Revisar"_s,
							[this] { abrirConfiguracion(u"mando"_s); }};
	};
}

QString Ventana::guardarMando(const QJsonObject &mando)
{
	config_.mando = mando;
	if (mando_)
		mando_->configurar();
	return perfiles_.guardar(config_);
}

bool Ventana::nativeEvent(const QByteArray &tipo, void *mensaje, qintptr *resultado)
{
	// El PC se va a suspender: la cámara se para ya.
	if (mando_ && esSuspension(mensaje))
		mando_->suspender();
	if (const int id = atajoGlobalDe(mensaje); id >= 0 && teclado_) {
		teclado_->pulsadoGlobal(id);
		return true;
	}
	// Windows puede terminar el proceso en cuanto se conteste.
	if (esFinDeSesion(mensaje))
		terminarSesion();
	return QMainWindow::nativeEvent(tipo, mensaje, resultado);
}

void Ventana::ponerAtajos()
{
	if (!teclado_)
		return;
	const quintptr ventana = quintptr(winId());
	const QStringList fallidas = teclado_->poner(
		config_.atajos,
		[this, ventana](int id, const QKeySequence &teclas) { return dialogos.registrarGlobal(ventana, id, teclas); },
		[this, ventana](int id) { dialogos.quitarGlobal(ventana, id); });
	quitarAviso(u"atajos"_s);
	if (fallidas.isEmpty())
		return;
	// Cada motivo, con sus acciones.
	QMap<Teclado::Fallo, QStringList> porMotivo;
	for (const QString &accion : fallidas)
		for (const Atajo &a : Atajos::de(config_.atajos, accion))
			if (const Teclado::Fallo f = teclado_->fallo(accion, a.teclas); f != Teclado::Fallo::Ninguno && a.global)
				porMotivo[f].append(u"%1 (%2)"_s.arg(nombreDeAccion(accion), nombreDeTeclas(a.teclas)));
	QStringList texto;
	for (auto it = porMotivo.constBegin(); it != porMotivo.constEnd(); ++it) {
		const QString motivo =
			it.key() == Teclado::Fallo::Ocupado     ? u"Otra aplicación ya usa esas teclas"_s
			: it.key() == Teclado::Fallo::Rechazado ? u"Windows no admite esas teclas"_s
													: u"En segundo plano hace falta Ctrl, Alt, Windows o F1–F24"_s;
		texto.append(u"%1: %2."_s.arg(motivo, it.value().join(u", "_s)));
	}
	fijarAviso({u"atajos"_s, u"Un atajo no funciona en segundo plano"_s, texto.join(u' '), false});
}

void Ventana::mostrarAtajos()
{
	listaDeAtajos(this, config_.atajos)->open();
}

QString Ventana::conAtajo(const QString &texto, const QString &accion) const
{
	const QList<Atajo> atajos = Atajos::de(config_.atajos, accion);
	return atajos.isEmpty() ? texto : u"%1 (%2)"_s.arg(texto, nombreDeTeclas(atajos.first().teclas));
}

void Ventana::alternarLogo(const QUuid &id)
{
	if (motor_.tapa(id) != Tapa::Logo &&
		config_.logos.value(id.toString(QUuid::WithoutBraces)).toString().isEmpty()) {
		avisar(u"Elige primero la imagen del logo en Configuración, Salidas."_s);
		return;
	}
	motor_.ponerTapa(id, motor_.tapa(id) == Tapa::Logo ? Tapa::Ninguna : Tapa::Logo);
	actualizar();
}

bool Ventana::admiteAtajo(const QString &accion) const
{
	// Parar la cámara vale siempre.
	if (accion == u"ptz:detener"_s || (accion == u"ptz:seguir"_s && control_->seguimiento()))
		return true;
	// En Configuración no actúa ninguno, y en el editor solo lo que es suyo.
	if (!sesion_ || (pantallas_->currentIndex() != 0 && (!vista_ || pantallas_->currentWidget() != vista_) &&
					 (!paginaCamara_ || pantallas_->currentWidget() != paginaCamara_)))
		return false;
	if (accion == u"automatizacion:cancelar"_s)
		return culto_->corriendo();
	// Con la lista de preparación delante no se lanza nada que no se ve.
	if (preparacion_->abierta())
		return false;
	return !editor_ || accion == u"deshacer"_s || accion == u"rehacer"_s;
}

void Ventana::ejecutarAtajo(const QString &accion)
{
	const QStringList partes = accion.split(u':');
	const QString &que = partes.first();
	// La salida que nombra la acción; nula si el proyecto no tiene tantas.
	const auto salida = [&]() -> QUuid {
		if (partes.value(1) == u"youtube"_s)
			return Salidas::youtube;
		if (partes.value(1) == u"sala"_s)
			return Salidas::sala;
		int n = partes.value(2).toInt();
		for (const Salida &s : proyecto_->salidas())
			if (s.id != Salidas::youtube && s.id != Salidas::sala && --n == 0)
				return s.id;
		return {};
	};
	// Lo que necesita la pantalla principal.
	if (que == u"himnos"_s || que == u"biblia"_s || que == u"patente"_s)
		cerrarCamara();
	if (que == u"camara"_s) {
		abrirCamara();
	} else if (que == u"verTodo"_s) {
		// Después: la tecla puede venir de la propia vista, que se destruye al cerrarla.
		QMetaObject::invokeMethod(this, [this] { vista_ ? cerrarVista() : abrirVista(); }, Qt::QueuedConnection);
	} else if (accion == u"ptz:detener"_s) {
		control_->detener();
	} else if (accion == u"ptz:seguir"_s) {
		control_->seguimiento(!control_->seguimiento());
	} else if (accion == u"ptz:alternar"_s) {
		control_->alternar();
	} else if (accion == u"ptz:anterior"_s || accion == u"ptz:siguiente"_s) {
		// Entre las posiciones con nombre, desde la última que se llamó.
		const int sentido = accion.endsWith(u"siguiente"_s) ? 1 : -1;
		int memoria = control_->ultima();
		if (memoria < 0 && sentido < 0)
			memoria = 0;
		for (int i = 0; i < Visca::memorias; ++i) {
			memoria = (memoria + sentido + Visca::memorias) % Visca::memorias;
			if (!config_.ptzPosiciones.value(QString::number(memoria)).toString().isEmpty()) {
				control_->ir(memoria);
				break;
			}
		}
	} else if (que == u"ptz"_s) {
		const int memoria = partes.value(1).toInt() - 1;
		if (!config_.ptzPosiciones.value(QString::number(memoria)).toString().isEmpty())
			control_->ir(memoria);
		else if (control_->configurada())
			avisar(u"La posición %1 de la cámara no está guardada."_s.arg(memoria + 1));
	} else if (que == u"lanzar"_s && partes.size() == 1) {
		if (sesion_->previo().isNull())
			avisar(u"El Previo está vacío: no hay nada que intercambiar."_s);
		else
			fundido_->click();
	} else if (que == u"corte"_s) {
		corte_->click();
	} else if (que == u"negro"_s && partes.size() == 1) {
		const bool poner = std::ranges::any_of(proyecto_->salidas(),
											   [this](const Salida &s) { return !sesion_->enNegro(s.id); });
		for (const Salida &s : proyecto_->salidas())
			sesion_->ponerNegro(s.id, poner);
		// El retorno que sigue a la Sala ya va con ella; el separado, aparte.
		if (!poner || !sesion_->sigueYouTube(Salidas::retorno))
			sesion_->ponerNegro(Salidas::retorno, poner);
	} else if (que == u"negro"_s) {
		if (const QUuid id = salida(); !id.isNull())
			sesion_->ponerNegro(id, !sesion_->enNegro(id));
	} else if (que == u"logo"_s) {
		if (const QUuid id = salida(); !id.isNull())
			alternarLogo(id);
	} else if (que == u"pausa"_s || que == u"inicio"_s) {
		QUuid id = sesion_->alAire(Salidas::youtube);
		if (!motor_.medio(id).hay)
			id = sesion_->alAire(Salidas::sala);
		const EstadoMedio medio = motor_.medio(id);
		if (!medio.hay)
			return;
		if (que == u"inicio"_s)
			motor_.irA(id, 0);
		else
			motor_.reproducir(id, !medio.reproduciendo);
	} else if (accion == u"silencio:mesa"_s) {
		const QUuid mesa = proyecto_->mesa();
		if (!proyecto_->buscar(mesa)) {
			avisar(u"Todavía no se ha dicho cuál es la mesa de sonido."_s);
			return;
		}
		cambiar(u"Sonido"_s, [&mesa](Proyecto &p) {
			if (const Entrada *e = p.buscar(mesa)) {
				Entrada otra = *e;
				otra.contenido.audio = !otra.contenido.audio;
				p.actualizar(otra);
			}
		});
	} else if (accion == u"silencio:general"_s) {
		cambiar(u"Silenciar la transmisión"_s, [](Proyecto &p) {
			p.ponerGeneral(p.volumenGeneral(), !p.generalSilenciado());
		});
	} else if (accion == u"repeticion:guardar"_s) {
		guardarRepeticion();
	} else if (accion == u"repeticion"_s) {
		alternarRepeticion();
	} else if (accion == u"camaraVirtual"_s) {
		alternarCamaraVirtual();
	} else if (que == u"grabar"_s) {
		if (grabar_->isEnabled())
			alternarGrabacion();
	} else if (que == u"transmitir"_s) {
		transmitir_->click();
	} else if (que == u"captura"_s) {
		capturarSalida(salida());
	} else if (accion == u"retorno:previo"_s) {
		enviarPrevioAlRetorno();
	} else if (accion == u"retorno:igual"_s) {
		retornoIgual();
	} else if (accion == u"retorno:negro"_s) {
		if (retornoActivo())
			retornoNegro();
		else
			avisar(u"El retorno está apagado: actívalo en Configuración, Salidas."_s);
	} else if (que == u"sala"_s) {
		if (salidaSala_->visible())
			salidaSala_->cerrar();
		else if (!salidaSala_->monitorRecordado().isEmpty())
			salidaSala_->abrirEn(salidaSala_->monitorRecordado(), false);
		else
			avisar(u"Elige primero en qué monitor va la sala, con el botón del monitor «Sala»."_s);
	} else if (accion == u"letra:siguiente"_s || accion == u"letra:anterior"_s) {
		const int sentido = accion.endsWith(u"siguiente"_s) ? 1 : -1;
		// Si lo último lo puso el orden del culto, el mando sigue con él.
		if (culto_->manda()) {
			culto_->avanzar(sentido);
			return;
		}
		if (motor_.hayLetra()) {
			lateral_->pasoLetra(sentido);
			return;
		}
		// Sin letra puesta, las teclas del mando pasan láminas, fotos o videos de lo que
		// está al aire.
		QUuid id = sesion_->alAire(Salidas::youtube);
		if (!motor_.medio(id).elementos)
			id = sesion_->alAire(Salidas::sala);
		if (motor_.medio(id).elementos)
			motor_.saltar(id, sentido);
	} else if (accion == u"culto:siguiente"_s || accion == u"culto:anterior"_s) {
		culto_->avanzar(accion.endsWith(u"siguiente"_s) ? 1 : -1);
	} else if (accion == u"automatizacion:cancelar"_s) {
		culto_->detener();
	} else if (que == u"automatizacion"_s) {
		culto_->ejecutarCasilla(partes.value(1).toInt());
	} else if (accion == u"letra:quitar"_s) {
		motor_.quitarLetra();
	} else if (que == u"himnos"_s) {
		lateral_->buscarHimno();
	} else if (que == u"biblia"_s) {
		lateral_->buscarVersiculo();
	} else if (que == u"patente"_s) {
		lateral_->escribir();
	} else if (que == u"deshacer"_s || que == u"rehacer"_s) {
		deshacer(que == u"rehacer"_s);
	} else if (que == u"guardar"_s) {
		ruta_.isEmpty() ? void(guardarComo()) : void(guardarAhora());
	} else if (que == u"atajos"_s) {
		mostrarAtajos();
	} else if (que == u"previo"_s || que == u"lanzar"_s) {
		const int n = partes.value(1).toInt();
		if (n < 1 || n > proyecto_->entradas().size())
			return;
		const QUuid id = proyecto_->entradas().at(n - 1).id;
		if (que == u"previo"_s)
			sesion_->ponerEnPrevio(id);
		else
			sesion_->lanzar(id);
	}
}

namespace {

// Los textos de dentro de un valor, limpios; las claves del JSON no se tocan.
QJsonValue limpio(const QJsonValue &v, const Informe::Privado &privado, const QString &programa)
{
	if (v.isString())
		return Informe::limpiar(Informe::sinRutas(v.toString(), programa), privado);
	if (v.isArray()) {
		QJsonArray a;
		for (const QJsonValue &x : v.toArray())
			a.append(limpio(x, privado, programa));
		return a;
	}
	if (!v.isObject())
		return v;
	QJsonObject o = v.toObject();
	for (auto it = o.begin(); it != o.end(); ++it)
		it.value() = limpio(it.value(), privado, programa);
	return o;
}

} // namespace

void Ventana::guardarInforme()
{
	if (!dialogos.confirmar(
			this, u"Informe para soporte"_s,
			u"El archivo ZIP lleva:\n\n"
			"• Los registros del programa, de esta vez y de la anterior.\n"
			"• La versión del programa, de Windows y la tarjeta gráfica.\n"
			"• La configuración del perfil, sin claves.\n"
			"• Cuántas cosas de cada tipo tiene el proyecto, sin sus nombres.\n\n"
			"No lleva la clave de YouTube, direcciones, usuarios ni claves de cámaras, tu nombre de Windows, "
			"textos de títulos ni patentes. El programa no lo envía a ningún sitio: tú decides a quién dárselo."_s,
			u"Guardar…"_s))
		return;
	const QString documentos = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
	const QString ruta = dialogos.guardarArchivo(
		this, u"Guardar el informe"_s,
		QDir(documentos).filePath(u"informe soporte %1.zip"_s.arg(
			QDateTime::currentDateTime().toString(u"yyyy-MM-dd HH-mm"_s))),
		u"Archivo ZIP (*.zip)"_s);
	if (ruta.isEmpty())
		return;

	Informe::Privado privado{{}, QDir::homePath(), qEnvironmentVariable("USERNAME")};
	QStringList &s = privado.secretos;
	// El servidor propio, también sin la dirección alrededor.
	s << config_.ptzIp << preparacion_->canal().secretos();
	s << clave() << config_.servidor << QUrl(config_.servidor).host() << config_.usuario << lateral_->recientes();
	for (const QString &perfil : perfiles_.nombres())
		s << leerClave(perfiles_.base(perfil) + u".clave"_s);
	const auto deContenido = [&s](const Contenido &c) {
		if (c.tipo == TipoContenido::Texto)
			s << c.dato << c.dato.split(u'\n', Qt::SkipEmptyParts);
		for (const Persona &p : personas(c.ajustes))
			s << p.nombre << p.cargo;
		s << c.ajustes[u"texto"_s].toString() << c.ajustes[u"usuario"_s].toString();
		if (c.tipo == TipoContenido::CamaraRed) {
			s << c.dato << QUrl(c.dato).host() << QUrl(c.dato).userName() << QUrl(c.dato).password()
			  << descifrarTexto(c.ajustes[u"clave"_s].toString());
			for (const auto &[parametro, valor] :
				 secretosDeTexto(descifrarTexto(c.ajustes[u"secretos"_s].toString())))
				s << valor;
		}
	};
	// Cuántas cosas hay de cada tipo, sin nombres.
	QMap<QString, int> tipos;
	int filtros = 0;
	for (const Entrada &e : proyecto_->entradas()) {
		s << e.nombre;
		deContenido(e.contenido);
		// En el orden de TipoContenido.
		static const QStringList deTipo{u"Cámara"_s,   u"Video"_s,        u"Imagen"_s,  u"Texto"_s,
										u"Himnos"_s,   u"Composición"_s,  u"Fotos"_s,   u"Lista"_s,
										u"Audio"_s,    u"Color"_s,        u"Pantalla"_s, u"Ventana"_s,
										u"Página web"_s, u"Cuenta regresiva"_s, u"Reloj"_s, u"Título"_s,
										u"Presentación"_s, u"Cámara por red"_s, u"Entrada de audio"_s};
		++tipos[deTipo.value(int(e.contenido.tipo), u"Otro"_s)];
		filtros += int(e.contenido.filtros.size());
		for (const Pieza &p : e.piezas) {
			s << p.nombre;
			deContenido(p.contenido);
		}
	}

	QString texto = u"Versión del programa: %1\nMotor de OBS: %2\nWindows: %3 (%4)\nTarjeta gráfica: %5\n"
					u"Fecha: %6\n\nProyecto\n  Entradas: %7\n"_s
						.arg(QLatin1StringView(VERSION_PROGRAMA), QString::fromUtf8(obs_get_version_string()),
							 QSysInfo::prettyProductName(), QSysInfo::kernelVersion(), Motor::tarjeta(),
							 QDateTime::currentDateTime().toString(Qt::ISODate))
						.arg(proyecto_->entradas().size());
	for (auto it = tipos.constBegin(); it != tipos.constEnd(); ++it)
		texto += u"    %1: %2\n"_s.arg(it.key()).arg(it.value());
	texto += u"  Salidas: %1\n  Filtros: %2\n"_s.arg(proyecto_->salidas().size()).arg(filtros);
	// De los himnos, solo cuántos hay: ni títulos ni letras.
	texto += u"  Himnos: %1\n  Biblias: %2\n"_s.arg(lateral_->himnos().himnario().cuantos())
				 .arg(lateral_->biblia().cuantas());

	QList<Informe::Archivo> archivos{{u"informe.txt"_s, texto.toUtf8()}};
	// Los cierres de golpe: la pila siempre; el volcado, solo si se pide.
	const QDir volcados(Cierres::carpetaVolcados(motor_.carpeta()));
	const bool conMemoria =
		!volcados.entryList({u"*.dmp"_s}, QDir::Files).isEmpty() &&
		dialogos.confirmar(
			this, u"Volcado del cierre inesperado"_s,
			u"El programa guardó un volcado de cuando se cerró solo. Ayuda a encontrar la causa, pero lleva "
			"partes de lo que había en memoria en ese momento: puede incluir la clave de YouTube, otras claves "
			"o textos del proyecto. Inclúyelo solo si vas a dárselo a alguien de confianza. Nunca se envía solo."_s,
			u"Incluir el volcado"_s);
	for (const QString &nombre : volcados.entryList({u"*.txt"_s, u"*.dmp"_s}, QDir::Files)) {
		if (nombre.endsWith(u".dmp"_s) && !conMemoria)
			continue;
		if (QFile archivo(volcados.filePath(nombre)); archivo.open(QIODevice::ReadOnly))
			archivos.append({u"cierres/"_s + nombre, archivo.readAll()});
	}
	QJsonObject ajustes = config_.aJson();
	// Lo de un servidor propio es de quien lo alquila: ni limpio.
	for (const QString &campo : {u"servidor"_s, u"usuario"_s, u"ptzIp"_s})
		if (!ajustes[campo].toString().isEmpty())
			ajustes[campo] = u"<oculto>"_s;
	// Las posiciones pueden llevar nombres de personas: solo cuántas hay.
	ajustes[u"ptzPosiciones"_s] = int(config_.ptzPosiciones.size());
	// Lleva la dirección de la cámara con la que se aprendió su sentido.
	QJsonObject seguimiento = config_.seguimiento;
	seguimiento.remove(u"signoIp"_s);
	ajustes[u"seguimiento"_s] = seguimiento;
	const QString programa = QDir::cleanPath(QCoreApplication::applicationDirPath() + u"/../.."_s);
	archivos.append(
		{u"configuracion.json"_s, QJsonDocument(limpio(ajustes, privado, programa).toObject()).toJson()});
	for (const QString &nombre : {u"registro.log"_s, u"registro.anterior.log"_s}) {
		QFile registro(motor_.carpeta() + u'/' + nombre);
		if (!registro.open(QIODevice::ReadOnly))
			continue;
		// De uno muy largo, el final.
		if (registro.size() > 2'000'000) {
			registro.seek(registro.size() - 2'000'000);
			// Desde una línea entera: media línea podría ser media ruta, que no se reconoce.
			registro.readLine();
		}
		archivos.append(
			{nombre, Informe::limpiarRegistro(QString::fromUtf8(registro.readAll()), privado, programa).toUtf8()});
	}

	const QByteArray zip = Informe::zip(archivos);
	QSaveFile destino(ruta);
	const bool bien = destino.open(QIODevice::WriteOnly) && destino.write(zip) == zip.size() && destino.commit();
	avisar(bien ? u"Informe guardado en %1"_s.arg(QDir::toNativeSeparators(ruta))
				: u"No se pudo guardar el informe: %1"_s.arg(destino.errorString()));
}
