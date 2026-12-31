// Los botones de la repetición y de la cámara virtual.

#include "ventana.h"

#include "estilo.h"

#include <QDir>
#include <QHBoxLayout>
#include <QMenu>
#include <QPushButton>

using namespace Qt::StringLiterals;

namespace {

const QString SIN_CAMARA =
	u"La cámara virtual no está instalada en este PC.\n\n"
	"La instala el instalador de este programa, que pide permiso de administrador una sola vez. Si en "
	"el PC ya está OBS Studio con su cámara virtual, se usa esa. Después de instalarla hay que volver "
	"a abrir el programa."_s;

} // namespace

void Ventana::armarExtras(QHBoxLayout *fila)
{
	// Uno solo para lo que se usa poco: la barra tiene que caber a 1366 de ancho.
	mas_ = Estilo::boton(u"Más"_s);
	mas_->setObjectName(u"mas"_s);
	connect(mas_, &QPushButton::clicked, this, [this] { menuMas(); });
	fila->addWidget(mas_);
	// Un icono: la barra tiene que caber con todo encendido.
	guardarRepeticion_ = Estilo::botonIcono(Estilo::Icono::guardar, u"Guardar la repetición"_s);
	guardarRepeticion_->setObjectName(u"guardarRepeticion"_s);
	guardarRepeticion_->hide();
	connect(guardarRepeticion_, &QPushButton::clicked, this, [this] { guardarRepeticion(); });
	fila->addWidget(guardarRepeticion_);

	motor_.alGuardarRepeticion = [this](const QString &archivo) { repeticionGuardada(archivo); };
	motor_.alConvertir = [this](const QString &origen, const QString &archivo) {
		avisar(archivo.isEmpty()
				   ? u"No se pudo hacer la copia en MP4 de %1. El MKV sigue ahí."_s.arg(QDir::toNativeSeparators(origen))
				   : u"Copia en MP4 lista: %1"_s.arg(QDir::toNativeSeparators(archivo)));
	};
}

void Ventana::actualizarExtras()
{
	const bool repite = motor_.repeticion();
	guardarRepeticion_->setVisible(repite);
	guardarRepeticion_->setToolTip(conAtajo(
		u"Guardar en un archivo los últimos %1 segundos"_s.arg(config_.repeticionSegundos), u"repeticion:guardar"_s));

	const bool activa = motor_.camaraVirtual();
	// Una marca discreta: el rojo es para transmitir, grabar y detener.
	mas_->setText(activa ? u"Más •"_s : u"Más"_s);
	const Salida *salida = activa ? proyecto_->buscarSalida(motor_.salidaCamaraVirtual()) : nullptr;
	mas_->setToolTip(salida ? u"La cámara virtual enseña %1"_s.arg(salida->nombre)
							: u"Cámara virtual y repetición"_s);
}

void Ventana::menuMas()
{
	auto *menu = new QMenu(this);
	menu->setObjectName(u"menuMas"_s);
	connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
	QAction *camara = menu->addAction(motor_.camaraVirtual() ? u"Cámara virtual (encendida)…"_s
															 : u"Cámara virtual…"_s);
	camara->setObjectName(u"camaraVirtual"_s);
	connect(
		camara, &QAction::triggered, this, [this] { menuCamaraVirtual(); }, Qt::QueuedConnection);
	QAction *repetir = menu->addAction(
		motor_.repeticion()
			? u"Apagar la repetición"_s
			: u"Tener a mano los últimos %1 segundos (repetición)"_s.arg(config_.repeticionSegundos));
	repetir->setObjectName(u"repeticion"_s);
	connect(
		repetir, &QAction::triggered, this, [this] { alternarRepeticion(); }, Qt::QueuedConnection);
	menu->popup(mas_->mapToGlobal(QPoint(0, mas_->height())));
}

void Ventana::alternarRepeticion()
{
	if (motor_.repeticion()) {
		motor_.detenerRepeticion();
		avisar(u"Repetición apagada."_s);
	} else {
		const QString motivo = motor_.iniciarRepeticion(carpetaGrabaciones());
		if (!motivo.isEmpty())
			dialogos.informar(this, u"Repetición"_s, motivo);
	}
	actualizar();
}

void Ventana::guardarRepeticion()
{
	const QString motivo = motor_.guardarRepeticion();
	// Con el programa en segundo plano no debe salir ninguna ventana.
	avisar(motivo.isEmpty() ? u"Guardando la repetición…"_s : motivo);
}

void Ventana::repeticionSola()
{
	if (!config_.repeticionSola || motor_.repeticion())
		return;
	const QString motivo = motor_.iniciarRepeticion(carpetaGrabaciones());
	if (!motivo.isEmpty())
		avisar(motivo);
}

void Ventana::repeticionGuardada(const QString &archivo)
{
	ultimaRepeticion_ = archivo;
	if (config_.repeticionABoveda) {
		agregarABoveda(archivo);
		avisar(u"Repetición guardada y agregada a la bóveda."_s);
		return;
	}
	fijarAviso({u"repeticion"_s, u"Repetición guardada"_s, QDir::toNativeSeparators(archivo), false});
}

void Ventana::agregarABoveda(const QString &archivo)
{
	cambiar(u"Agregar la repetición"_s, [this, &archivo](Proyecto &p) {
		const ResultadoCreacion r = p.agregarArchivo(archivo);
		if (r.id.isNull())
			avisar(r.motivo);
		else
			destinoInicial(p, {r.id});
	});
}

void Ventana::alternarCamaraVirtual()
{
	if (motor_.camaraVirtual()) {
		motor_.detenerCamaraVirtual();
	} else {
		QUuid salida = QUuid::fromString(config_.camaraSalida);
		if (!proyecto_->buscarSalida(salida))
			salida = Salidas::youtube;
		if (const QString motivo = motor_.iniciarCamaraVirtual(salida); !motivo.isEmpty())
			avisar(motivo);
	}
	actualizar();
}

void Ventana::menuCamaraVirtual()
{
	if (!motor_.camaraVirtualInstalada()) {
		dialogos.informar(this, u"Cámara virtual"_s, SIN_CAMARA);
		return;
	}
	auto *menu = new QMenu(this);
	menu->setObjectName(u"menuCamara"_s);
	connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
	for (const Salida &s : proyecto_->salidas()) {
		QAction *a = menu->addAction(u"Enseñar %1"_s.arg(s.nombre));
		a->setCheckable(true);
		a->setChecked(motor_.camaraVirtual() && motor_.salidaCamaraVirtual() == s.id);
		connect(
			a, &QAction::triggered, this,
			[this, id = s.id] {
				const QString motivo = motor_.iniciarCamaraVirtual(id);
				if (!motivo.isEmpty()) {
					dialogos.informar(this, u"Cámara virtual"_s, motivo);
				} else {
					Configuracion c = config_;
					c.camaraSalida = id.toString(QUuid::WithoutBraces);
					aplicarConfiguracion(c, std::nullopt);
				}
				actualizar();
			},
			Qt::QueuedConnection);
	}
	menu->addSeparator();
	QAction *apagar = menu->addAction(u"Apagar la cámara virtual"_s);
	apagar->setEnabled(motor_.camaraVirtual());
	connect(
		apagar, &QAction::triggered, this,
		[this] {
			motor_.detenerCamaraVirtual();
			actualizar();
		},
		Qt::QueuedConnection);
	menu->popup(mas_->mapToGlobal(QPoint(0, mas_->height())));
}
