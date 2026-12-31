#include "dialogos.h"

#include "nuevos.h"
#include "sala.h"
#include "teclado.h"
#include "telefonos.h"

#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QCheckBox>
#include <QClipboard>
#include <QMimeData>
#include <QUrl>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QProcess>
#include <QStorageInfo>
#include <QTcpSocket>
#include <QTimer>
#include <QVBoxLayout>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QFileInfo>

using namespace Qt::StringLiterals;

Dialogos::Dialogos()
{
	elegir = [](QWidget *parent, const QString &titulo, const QString &texto, const QStringList &botones) {
		QMessageBox caja(QMessageBox::Question, titulo, texto, QMessageBox::NoButton, parent);
		QList<QPushButton *> puestos;
		for (const QString &b : botones)
			puestos.append(caja.addButton(b, QMessageBox::ActionRole));
		caja.exec();
		return int(puestos.indexOf(caja.clickedButton()));
	};
	abrirArchivos = [](QWidget *parent, const QString &titulo, const QString &filtro) {
		return QFileDialog::getOpenFileNames(parent, titulo, {}, filtro);
	};
	abrirArchivo = [](QWidget *parent, const QString &titulo, const QString &filtro) {
		return QFileDialog::getOpenFileName(parent, titulo, {}, filtro);
	};
	guardarArchivo = [](QWidget *parent, const QString &titulo, const QString &ruta, const QString &filtro) {
		return QFileDialog::getSaveFileName(parent, titulo, ruta, filtro);
	};
	carpeta = [](QWidget *parent, const QString &titulo, const QString &actual) {
		return QFileDialog::getExistingDirectory(parent, titulo, actual);
	};
	texto = [](QWidget *parent, const QString &titulo, const QString &actual, bool variasLineas) {
		QInputDialog d(parent);
		d.setWindowTitle(titulo);
		d.setLabelText(titulo);
		d.setOption(QInputDialog::UsePlainTextEditForTextInput, variasLineas);
		d.setTextValue(actual);
		d.setOkButtonText(u"Aceptar"_s);
		d.setCancelButtonText(u"Cancelar"_s);
		return d.exec() == QDialog::Accepted ? d.textValue() : QString();
	};
	color = [](QWidget *parent, const QString &titulo, const QColor &actual) {
		return QColorDialog::getColor(actual, parent, titulo);
	};
	registrarGlobal = registrarAtajoGlobal;
	quitarGlobal = quitarAtajoGlobal;
	mostrarEnCarpeta = [](const QString &ruta) {
		QProcess explorador;
		explorador.setProgram(u"explorer.exe"_s);
		// El explorador no entiende las comillas habituales.
		explorador.setNativeArguments(u"/select,\"%1\""_s.arg(QDir::toNativeSeparators(ruta)));
		explorador.startDetached();
	};
	redes = redesDelEquipo;
	copiar = [](const QString &texto) { QGuiApplication::clipboard()->setText(texto); };
	portapapeles = [] {
		Portapapeles p;
		const QMimeData *datos = QGuiApplication::clipboard()->mimeData();
		if (!datos)
			return p;
		for (const QUrl &url : datos->urls())
			if (url.isLocalFile())
				p.archivos.append(url.toLocalFile());
		if (datos->hasImage())
			p.imagen = QGuiApplication::clipboard()->image();
		p.texto = datos->text();
		return p;
	};
	direccionesCamara = [] { return direccionesDeLaRedLocal(); };
	camaras = [] { return Motor::camaras(); };
	pantallas = [] { return Motor::pantallas(); };
	ventanas = [] { return Motor::ventanas(); };
	microfonos = [] { return Motor::microfonos(); };
	salidasDeAudio = [] { return Motor::salidasDeAudio(); };
	monitores = [] {
		QList<MonitorDelPc> lista;
		for (const QScreen *p : QGuiApplication::screens()) {
			const QSize t = p->geometry().size() * p->devicePixelRatio();
			lista.append({SalidaSala::identificador(p), u"%1 (%2x%3)"_s.arg(p->name()).arg(t.width()).arg(t.height()),
						  p == QGuiApplication::primaryScreen()});
		}
		return lista;
	};
	const auto suelta = [](const char *tipo, const char *clave, const QString &id) {
		obs_data_t *datos = obs_data_create();
		obs_data_set_string(datos, clave, id.toUtf8().constData());
		obs_source_t *fuente = obs_source_create_private(tipo, "asistente", datos);
		obs_data_release(datos);
		return fuente;
	};
	abrirCamara = [suelta](const QString &id) { return suelta("dshow_input", "video_device_id", id); };
	abrirMicrofono = [suelta](const QString &tipo, const QString &id) {
		return suelta(tipo.toUtf8().constData(), "device_id", id);
	};
	probarConexion = [](const QString &servidor, int puerto, std::function<void(bool)> listo) {
		auto *enchufe = new QTcpSocket;
		const auto acabar = [enchufe, listo](bool bien) {
			// Una sola respuesta: conectar, fallar o tardar demasiado.
			enchufe->disconnect();
			enchufe->abort();
			enchufe->deleteLater();
			listo(bien);
		};
		QObject::connect(enchufe, &QTcpSocket::connected, enchufe, [acabar] { acabar(true); });
		QObject::connect(enchufe, &QTcpSocket::errorOccurred, enchufe, [acabar] { acabar(false); });
		QTimer::singleShot(4000, enchufe, [acabar] { acabar(false); });
		enchufe->connectToHost(servidor, quint16(puerto));
	};
	discoLibre = [](const QString &carpeta) {
		// La carpeta puede no existir todavía.
		QDir existente(carpeta);
		while (!existente.exists() && existente.cdUp())
			;
		return QStorageInfo(existente).bytesAvailable();
	};
}

bool Dialogos::confirmar(QWidget *parent, const QString &titulo, const QString &mensaje, const QString &si) const
{
	return elegir(parent, titulo, mensaje, {si, u"Cancelar"_s}) == 0;
}

void Dialogos::informar(QWidget *parent, const QString &titulo, const QString &mensaje) const
{
	elegir(parent, titulo, mensaje, {u"Aceptar"_s});
}

QString filtroDeArchivos(TipoContenido tipo)
{
	const QString nombre = tipo == TipoContenido::Video    ? u"Videos"_s
						   : tipo == TipoContenido::Imagen ? u"Imágenes"_s
						   : tipo == TipoContenido::Audio  ? u"Audios"_s
														   : u"Presentaciones"_s;
	return u"%1 (*.%2)"_s.arg(nombre, extensiones(tipo).join(u" *."_s));
}

bool mostrarFaltantes(QWidget *parent, const QStringList &rutas)
{
	QDialog dialogo(parent);
	dialogo.setObjectName(u"faltantes"_s);
	dialogo.setWindowTitle(u"Archivos que faltan"_s);
	dialogo.resize(640, 320);
	auto *todo = new QVBoxLayout(&dialogo);
	todo->addWidget(new QLabel(u"No se encontraron estos archivos:"_s));
	auto *lista = new QListWidget;
	for (const QString &ruta : rutas)
		lista->addItem(QDir::toNativeSeparators(ruta));
	todo->addWidget(lista);
	auto *botones = new QDialogButtonBox;
	botones->addButton(u"Buscar en una carpeta…"_s, QDialogButtonBox::AcceptRole);
	botones->addButton(u"Cerrar"_s, QDialogButtonBox::RejectRole);
	QObject::connect(botones, &QDialogButtonBox::accepted, &dialogo, &QDialog::accept);
	QObject::connect(botones, &QDialogButtonBox::rejected, &dialogo, &QDialog::reject);
	todo->addWidget(botones);
	return dialogo.exec() == QDialog::Accepted;
}

bool editarEntrada(QWidget *parent, const Proyecto &proyecto, const Dialogos &dialogos, Entrada &entrada,
				   const MasAjustes &mas)
{
	QDialog dialogo(parent);
	dialogo.setWindowTitle(u"Ajustes de «%1»"_s.arg(entrada.nombre));
	dialogo.setMinimumWidth(420);
	auto *forma = new QFormLayout(&dialogo);
	const TipoContenido tipo = entrada.contenido.tipo;
	// Lo que el programa reproduce: tiene repetir y qué pasa al terminar.
	const bool medio = esReproducible(tipo);
	const bool conTrozo = tipo == TipoContenido::Video || tipo == TipoContenido::Audio;
	const bool conSonido = conTrozo || tipo == TipoContenido::Lista || tipo == TipoContenido::EntradaAudio ||
						   tipo == TipoContenido::CamaraRed || tipo == TipoContenido::Camara || tipo == TipoContenido::Composicion ||
						   tipo == TipoContenido::Web;

	auto *nombre = new QLineEdit(entrada.nombre);
	nombre->setObjectName(u"nombre"_s);
	forma->addRow(u"Nombre"_s, nombre);

	// El archivo se comprueba con las reglas del núcleo antes de aceptarlo.
	Contenido elegido = entrada.contenido;
	if (esArchivo(tipo)) {
		auto *fila = new QWidget;
		auto *en = new QHBoxLayout(fila);
		en->setContentsMargins(0, 0, 0, 0);
		auto *ruta = new QLabel(QFileInfo(elegido.dato).fileName());
		ruta->setToolTip(QDir::toNativeSeparators(elegido.dato));
		auto *cambiar = new QPushButton(u"Cambiar archivo…"_s);
		cambiar->setObjectName(u"archivo"_s);
		en->addWidget(ruta, 1);
		en->addWidget(cambiar);
		forma->addRow(u"Archivo"_s, fila);
		QObject::connect(cambiar, &QPushButton::clicked, &dialogo, [&, ruta] {
			const QString nueva = dialogos.abrirArchivo(&dialogo, u"Cambiar archivo"_s, {});
			if (nueva.isEmpty())
				return;
			Proyecto prueba = proyecto;
			const QString motivo = prueba.reemplazar(entrada.id, nueva);
			if (!motivo.isEmpty()) {
				dialogos.informar(&dialogo, u"Cambiar archivo"_s, motivo);
				return;
			}
			elegido = prueba.buscar(entrada.id)->contenido;
			ruta->setText(QFileInfo(elegido.dato).fileName());
			ruta->setToolTip(QDir::toNativeSeparators(elegido.dato));
		});
	}
	// Una presentación ya tiene arriba su botón para cambiar de archivo.
	if (tieneVentanaPropia(tipo) && !esArchivo(tipo)) {
		auto *cambiar = new QPushButton(u"Cambiar %1…"_s.arg(nombreDeTipoNuevo(tipo).toLower()));
		cambiar->setObjectName(u"contenidoTipo"_s);
		QObject::connect(cambiar, &QPushButton::clicked, &dialogo,
						 [&] { editarContenidoDeTipo(&dialogo, dialogos, elegido); });
		forma->addRow(cambiar);
	}
	QComboBox *camara = nullptr;
	if (tipo == TipoContenido::Camara) {
		camara = new QComboBox;
		camara->setObjectName(u"camara"_s);
		for (const Motor::Camara &c : dialogos.camaras())
			camara->addItem(c.nombre, c.id);
		if (camara->findData(entrada.contenido.dato) < 0)
			camara->addItem(u"La actual (no está conectada)"_s, entrada.contenido.dato);
		camara->setCurrentIndex(camara->findData(entrada.contenido.dato));
		forma->addRow(u"Cámara"_s, camara);
	}

	QComboBox *destino = nullptr;
	if (!soloAudio(entrada.contenido)) {
		destino = new QComboBox;
		destino->setObjectName(u"destino"_s);
		destino->addItem(u"YouTube y Sala"_s);
		destino->addItem(u"Solo YouTube"_s);
		destino->addItem(u"Solo Sala"_s);
		const bool yt = entrada.destinoHabitual.contains(Salidas::youtube);
		const bool sala = entrada.destinoHabitual.contains(Salidas::sala);
		destino->setCurrentIndex(yt && sala ? 0 : yt ? 1 : 2);
		forma->addRow(u"Doble clic lanza a"_s, destino);
	}

	QPlainTextEdit *texto = nullptr;
	if (tipo == TipoContenido::Texto) {
		texto = new QPlainTextEdit(entrada.contenido.dato);
		texto->setObjectName(u"texto"_s);
		texto->setFixedHeight(100);
		forma->addRow(u"Texto"_s, texto);
	}
	QString color = entrada.contenido.dato;
	if (tipo == TipoContenido::Color) {
		auto *elegir = new QPushButton(color);
		elegir->setObjectName(u"color"_s);
		QObject::connect(elegir, &QPushButton::clicked, &dialogo, [&, elegir] {
			const QColor nuevo = dialogos.color(&dialogo, u"Color"_s, QColor(color));
			if (nuevo.isValid()) {
				color = nuevo.name();
				elegir->setText(color);
			}
		});
		forma->addRow(u"Color"_s, elegir);
	}

	QSlider *volumen = nullptr;
	QCheckBox *sonido = nullptr;
	if (conSonido) {
		sonido = new QCheckBox(u"Con sonido"_s);
		sonido->setObjectName(u"sonido"_s);
		sonido->setChecked(entrada.contenido.audio);
		forma->addRow(QString(), sonido);
		volumen = new QSlider(Qt::Horizontal);
		volumen->setObjectName(u"volumen"_s);
		volumen->setRange(0, 100);
		volumen->setValue(qRound(entrada.contenido.volumen * 100));
		forma->addRow(u"Volumen"_s, volumen);
	}

	QCheckBox *repetir = nullptr;
	QCheckBox *empezar = nullptr;
	QCheckBox *rebobinar = nullptr;
	QComboBox *alTerminar = nullptr;
	QComboBox *siguiente = nullptr;
	QDoubleSpinBox *inicio = nullptr;
	QDoubleSpinBox *fin = nullptr;
	if (medio) {
		repetir = new QCheckBox(u"Repetir en bucle"_s);
		repetir->setObjectName(u"repetir"_s);
		repetir->setChecked(entrada.contenido.repetir);
		forma->addRow(QString(), repetir);
		empezar = new QCheckBox(u"Empezar solo al lanzarlo"_s);
		empezar->setObjectName(u"empezar"_s);
		empezar->setChecked(entrada.reproduccion.empezarAlLanzar);
		forma->addRow(QString(), empezar);
		rebobinar = new QCheckBox(u"Volver al inicio al quitarlo"_s);
		rebobinar->setObjectName(u"rebobinar"_s);
		rebobinar->setChecked(entrada.reproduccion.rebobinarAlSalir);
		forma->addRow(QString(), rebobinar);

		alTerminar = new QComboBox;
		alTerminar->setObjectName(u"alTerminar"_s);
		alTerminar->addItem(u"Quedarse en el último cuadro"_s, int(AlTerminar::UltimoCuadro));
		alTerminar->addItem(u"Volver a lo anterior"_s, int(AlTerminar::VolverAnterior));
		alTerminar->addItem(u"Ir a otra entrada"_s, int(AlTerminar::IrAEntrada));
		alTerminar->addItem(u"Negro"_s, int(AlTerminar::Negro));
		alTerminar->setCurrentIndex(alTerminar->findData(int(entrada.reproduccion.alTerminar)));
		forma->addRow(u"Al terminar"_s, alTerminar);
		siguiente = new QComboBox;
		siguiente->setObjectName(u"siguiente"_s);
		for (const Entrada &otra : proyecto.entradas())
			if (otra.id != entrada.id)
				siguiente->addItem(otra.nombre, otra.id);
		siguiente->setCurrentIndex(siguiente->findData(entrada.reproduccion.entradaSiguiente));
		forma->addRow(u"Ir a"_s, siguiente);
		const auto activar = [alTerminar, siguiente] {
			siguiente->setEnabled(alTerminar->currentData().toInt() == int(AlTerminar::IrAEntrada));
		};
		QObject::connect(alTerminar, &QComboBox::currentIndexChanged, &dialogo, activar);
		activar();

	}
	if (conTrozo) {
		const auto segundos = [](int ms) {
			auto *s = new QDoubleSpinBox;
			s->setRange(0, 86400);
			s->setDecimals(1);
			s->setSuffix(u" s"_s);
			s->setValue(ms / 1000.0);
			return s;
		};
		inicio = segundos(entrada.contenido.inicioMs);
		inicio->setObjectName(u"inicio"_s);
		forma->addRow(u"Empieza en"_s, inicio);
		fin = segundos(entrada.contenido.finMs);
		fin->setObjectName(u"fin"_s);
		fin->setSpecialValueText(u"Hasta el final"_s);
		forma->addRow(u"Termina en"_s, fin);
	}

	if (tipo != TipoContenido::Composicion && (mas.filtros || mas.opciones)) {
		auto *fila = new QWidget;
		auto *en = new QHBoxLayout(fila);
		en->setContentsMargins(0, 0, 0, 0);
		const auto boton = [&](const QString &texto, const QString &nombreObjeto,
							   const std::function<void(QWidget *, Contenido &)> &abrir) {
			if (!abrir)
				return;
			auto *b = new QPushButton(texto);
			b->setObjectName(nombreObjeto);
			en->addWidget(b);
			QObject::connect(b, &QPushButton::clicked, &dialogo, [&elegido, &dialogo, abrir] {
				abrir(&dialogo, elegido);
			});
		};
		boton(u"Filtros…"_s, u"filtros"_s, mas.filtros);
		// Las de una cámara por red enseñarían la dirección con la clave.
		if (tipo != TipoContenido::CamaraRed)
			boton(u"Opciones avanzadas…"_s, u"avanzadas"_s, mas.opciones);
		en->addStretch();
		forma->addRow(fila);
	}
	auto *botones = new QDialogButtonBox;
	botones->addButton(u"Aceptar"_s, QDialogButtonBox::AcceptRole);
	botones->addButton(u"Cancelar"_s, QDialogButtonBox::RejectRole);
	QObject::connect(botones, &QDialogButtonBox::accepted, &dialogo, &QDialog::accept);
	QObject::connect(botones, &QDialogButtonBox::rejected, &dialogo, &QDialog::reject);
	forma->addRow(botones);

	if (dialogo.exec() != QDialog::Accepted)
		return false;

	entrada.contenido.tipo = elegido.tipo;
	entrada.contenido.dato = elegido.dato;
	entrada.contenido.ajustes = elegido.ajustes;
	entrada.contenido.filtros = elegido.filtros;
	entrada.contenido.elementos = elegido.elementos;
	if (camara)
		entrada.contenido.dato = camara->currentData().toString();
	if (!nombre->text().trimmed().isEmpty())
		entrada.nombre = nombre->text().trimmed();
	if (destino) {
		entrada.destinoHabitual = destino->currentIndex() == 0   ? Destinos{Salidas::youtube, Salidas::sala}
								  : destino->currentIndex() == 1 ? Destinos{Salidas::youtube}
																 : Destinos{Salidas::sala};
	}
	if (texto)
		entrada.contenido.dato = texto->toPlainText();
	if (tipo == TipoContenido::Color)
		entrada.contenido.dato = color;
	if (sonido) {
		entrada.contenido.audio = sonido->isChecked();
		entrada.contenido.volumen = volumen->value() / 100.0;
	}
	if (medio) {
		entrada.contenido.repetir = repetir->isChecked();
		entrada.reproduccion.empezarAlLanzar = empezar->isChecked();
		entrada.reproduccion.rebobinarAlSalir = rebobinar->isChecked();
		entrada.reproduccion.alTerminar = AlTerminar(alTerminar->currentData().toInt());
		entrada.reproduccion.entradaSiguiente = siguiente->currentData().toUuid();
	}
	if (conTrozo) {
		entrada.contenido.inicioMs = qRound(inicio->value() * 1000);
		entrada.contenido.finMs = qRound(fin->value() * 1000);
		if (entrada.contenido.finMs && entrada.contenido.finMs <= entrada.contenido.inicioMs)
			entrada.contenido.finMs = 0;
	}
	return true;
}
