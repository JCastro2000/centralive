#include "seguidor.h"

#include <QCoreApplication>
#include <QFile>
#include <QProcess>
#include <QUuid>

#define NOMINMAX
#include <windows.h>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace Seguimiento {

// ---- Ayudante -----------------------------------------------------------------

Ayudante::Ayudante(const QString &programa, const QStringList &argumentos, const Tiempos &tiempos)
	: programa_(programa), argumentos_(argumentos), tiempos_(tiempos)
{
	// Si el programa muere de cualquier forma, Windows cierra lo que haya en el trabajo.
	trabajo_ = CreateJobObjectW(nullptr, nullptr);
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION limites = {};
	limites.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
	SetInformationJobObject(trabajo_, JobObjectExtendedLimitInformation, &limites, sizeof(limites));
	if (!QFile::exists(programa_))
		estado_ = Estado::NoInstalado;
}

Ayudante::Ayudante(const QString &programa, const QStringList &argumentos) : Ayudante(programa, argumentos, Tiempos()) {}

Ayudante::~Ayudante()
{
	parar();
	CloseHandle(trabajo_);
}

void Ayudante::ponerPrograma(const QString &programa)
{
	parar();
	programa_ = programa;
	estado_ = QFile::exists(programa_) ? Estado::Parado : Estado::NoInstalado;
}

void Ayudante::arrancar(qint64 ahora)
{
	if (estado_ == Estado::NoInstalado && QFile::exists(programa_))
		estado_ = Estado::Parado;
	if (estado_ != Estado::Parado)
		return;
	espera_ = tiempos_.esperaMs;
	lanzar(ahora);
}

void Ayudante::parar()
{
	matar();
	if (estado_ != Estado::NoInstalado)
		estado_ = Estado::Parado;
}

void Ayudante::matar()
{
	if (proceso_ && proceso_->state() != QProcess::NotRunning) {
		proceso_->kill();
		proceso_->waitForFinished(1000);
	}
	proceso_.reset();
	canal_.reset();
}

void Ayudante::lanzar(qint64 ahora)
{
	matar();
	const QString nombre = u"Seguimiento-%1"_s.arg(QUuid::createUuid().toString(QUuid::Id128));
	canal_ = Enlace::Canal::crear(nombre);
	if (!canal_) {
		caido(ahora);
		return;
	}
	proceso_ = std::make_unique<QProcess>();
	// Sin consola y con menos prioridad que la transmisión.
	proceso_->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *a) {
		a->flags |= CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS;
	});
	proceso_->setStandardOutputFile(QProcess::nullDevice());
	proceso_->setStandardErrorFile(QProcess::nullDevice());
	const QString sinTarjeta = u"--sin-tarjeta"_s;
	QStringList argumentos = QStringList{nombre, QString::number(QCoreApplication::applicationPid())} + argumentos_;
	if (sinTarjeta_ && !argumentos.contains(sinTarjeta))
		argumentos += sinTarjeta;
	conTarjeta_ = !argumentos.contains(sinTarjeta);
	proceso_->start(programa_, argumentos);
	if (!proceso_->waitForStarted(2000)) {
		caido(ahora);
		return;
	}
	if (const HANDLE h = OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE, FALSE, DWORD(proceso_->processId()))) {
		AssignProcessToJobObject(trabajo_, h);
		CloseHandle(h);
	}
	estado_ = Estado::Arrancando;
	lanzadoEn_ = latidoEn_ = ahora;
	latido_ = visto_ = 0;
	++generacion_;
}

void Ayudante::caido(qint64 ahora)
{
	matar();
	estado_ = Estado::Reiniciando;
	reintentarEn_ = ahora + espera_;
	espera_ = std::min(espera_ * 2, tiempos_.topeMs);
}

void Ayudante::murio(qint64 ahora)
{
	// Antes de decir «Listo» basta una vez; en marcha, dos seguidas.
	if (conTarjeta_) {
		if (estado_ == Estado::Arrancando || (caidaEn_ >= 0 && ahora - caidaEn_ < tiempos_.caidasMs))
			sinTarjeta_ = true;
		caidaEn_ = ahora;
	}
	caido(ahora);
}

void Ayudante::atender(qint64 ahora)
{
	if (estado_ == Estado::Reiniciando) {
		if (ahora >= reintentarEn_)
			lanzar(ahora);
		return;
	}
	if (estado_ != Estado::Arrancando && estado_ != Estado::Listo)
		return;
	// Para enterarse de que ha terminado sin depender de un bucle de eventos.
	proceso_->waitForFinished(0);
	const Enlace::Estado suyo = canal_->estado();
	if (suyo == Enlace::Estado::SinModelo) {
		matar();
		estado_ = Estado::NoInstalado;
		return;
	}
	if (proceso_->state() == QProcess::NotRunning || suyo == Enlace::Estado::Fallo) {
		murio(ahora);
		return;
	}
	if (const quint32 l = canal_->latido(); l != latido_) {
		latido_ = l;
		latidoEn_ = ahora;
	}
	if (estado_ == Estado::Arrancando) {
		if (suyo == Enlace::Estado::Listo) {
			estado_ = Estado::Listo;
			latidoEn_ = ahora;
		} else if (ahora - lanzadoEn_ > tiempos_.arranqueMs) {
			murio(ahora);
		}
		return;
	}
	if (ahora - latidoEn_ > tiempos_.colgadoMs) {
		murio(ahora);
		return;
	}
	if (ahora - lanzadoEn_ > tiempos_.sanoMs)
		espera_ = tiempos_.esperaMs;
}

bool Ayudante::usaTarjeta() const
{
	return canal_ && canal_->usaTarjeta();
}

bool Ayudante::ponerCuadro(const uchar *bgra, int ancho, int alto, int paso, qint64 marca)
{
	return estado_ == Estado::Listo && canal_->poner(bgra, ancho, alto, paso, marca);
}

bool Ayudante::leer(Enlace::Resultado &resultado)
{
	if (estado_ != Estado::Listo || !canal_->leer(resultado, visto_))
		return false;
	visto_ = resultado.numero;
	return true;
}

qint64 Ayudante::proceso() const
{
	return proceso_ ? proceso_->processId() : 0;
}

// ---- Seguidor -----------------------------------------------------------------

QString textoDe(Situacion situacion)
{
	switch (situacion) {
	case Situacion::NoInstalado: return u"El seguimiento no está instalado."_s;
	case Situacion::Pausado: return u"Pausado: la cámara no se mueve sola."_s;
	case Situacion::Preparando: return u"Preparando el análisis de imagen…"_s;
	case Situacion::SinAnalisis: return u"El análisis falló; la cámara está detenida y se reinicia."_s;
	case Situacion::SinVideo: return u"Sin imagen de la cámara: detenida."_s;
	case Situacion::SinCamara: return u"La cámara no responde."_s;
	case Situacion::ElegirPersona: return u"Haz clic en una persona para seguirla."_s;
	case Situacion::Siguiendo: return u"Siguiendo."_s;
	case Situacion::Buscando: return u"Sin verla un momento…"_s;
	case Situacion::Perdida: return u"Se perdió a la persona: cámara quieta."_s;
	}
	return {};
}

Seguidor::Seguidor(const QString &programa, const QStringList &argumentos, const Ayudante::Tiempos &tiempos)
	: ayudante_(programa, argumentos, tiempos)
{
}

Seguidor::Seguidor(const QString &programa, const QStringList &argumentos)
	: Seguidor(programa, argumentos, Ayudante::Tiempos())
{
}

Seguidor::~Seguidor()
{
	ordenar({});
}

void Seguidor::ponerAjustes(const Ajustes &ajustes)
{
	ajustes_ = ajustes;
	publicar();
}

void Seguidor::seguir(bool si)
{
	if (si == siguiendo_)
		return;
	siguiendo_ = si;
	conductor_.detener();
	if (!si)
		ordenar({});
	encender();
	situacion_ = ayudante_.estado() == Ayudante::Estado::NoInstalado ? Situacion::NoInstalado
				 : si ? Situacion::Preparando
					  : Situacion::Pausado;
	publicar();
}

void Seguidor::encender()
{
	if (siguiendo_ || mirando_) {
		ayudante_.arrancar(ahora_);
	} else {
		ayudante_.parar();
		personas_.clear();
		ultima_.reset();
		analizado_ = -1;
	}
}

void Seguidor::mirar(bool si)
{
	mirando_ = si;
	encender();
	publicar();
}

bool Seguidor::elegir(const QPointF &punto)
{
	if (!objetivo_.elegir(punto, personas_, ahora_))
		return false;
	ultima_ = objetivo_.actualizar(personas_, ahora_);
	conductor_.detener();
	ordenar({});
	seguir(true);
	publicar();
	return true;
}

bool Seguidor::quiereCuadro(qint64 ahora) const
{
	return ayudante_.estado() == Ayudante::Estado::Listo && (cuadroEn_ < 0 || ahora - cuadroEn_ >= cuadroCadaMs);
}

void Seguidor::cuadro(const uchar *bgra, int ancho, int alto, int paso, qint64 ahora)
{
	cuadroEn_ = ahora;
	// Una cámara real nunca repite un cuadro exacto: si se repite, la imagen está congelada.
	quint64 huella = 1469598103934665603ull;
	for (int y = 0; y < alto; y += 3) {
		const uchar *fila = bgra + qsizetype(y) * paso;
		for (int x = 0; x < ancho * 4; x += 20)
			huella = (huella ^ fila[x]) * 1099511628211ull;
	}
	if (huella != huella_ || cambioEn_ < 0) {
		huella_ = huella;
		cambioEn_ = ahora;
	}
	ayudante_.ponerCuadro(bgra, ancho, alto, paso, ahora);
}

void Seguidor::atender(qint64 ahora)
{
	ahora_ = ahora;
	ayudante_.atender(ahora);
	if (ayudante_.generacion() != generacion_) {
		generacion_ = ayudante_.generacion();
		objetivo_.idsReiniciados();
		personas_.clear();
		ultima_.reset();
		analizado_ = -1;
	}
	Enlace::Resultado r;
	if (ayudante_.leer(r)) {
		personas_ = r.personas;
		analizado_ = r.marca;
		msAnalisis_ = r.msAnalisis;
		++analisis_;
		ultima_ = objetivo_.actualizar(personas_, ahora);
	}
	const bool viejo = analizado_ < 0 || ahora - analizado_ > analisisViejoMs;
	const bool sinVideo = cuadroEn_ < 0 || ahora - cuadroEn_ > sinCuadrosMs || ahora - cambioEn_ > videoViejoMs;
	if (viejo) {
		personas_.clear();
		ultima_.reset();
	}

	const Camara estado = camara ? camara() : Camara();
	using E = Ayudante::Estado;
	std::optional<Situacion> parada;
	if (ayudante_.estado() == E::NoInstalado)
		parada = Situacion::NoInstalado;
	else if (!siguiendo_)
		parada = Situacion::Pausado;
	else if (ayudante_.estado() == E::Reiniciando)
		parada = Situacion::SinAnalisis;
	else if (ayudante_.estado() != E::Listo || analizado_ < 0)
		parada = Situacion::Preparando; // Todavía sin el primer análisis.
	else if (sinVideo)
		parada = Situacion::SinVideo;
	else if (viejo)
		parada = Situacion::SinAnalisis;
	else if (!estado.responde)
		parada = Situacion::SinCamara;
	if (parada) {
		situacion_ = *parada;
		conductor_.detener();
		ordenar({});
		publicar();
		return;
	}

	if (!objetivo_.hay() && objetivo_.elegirSola(personas_, ajustes_.limiteCaptacion, ahora))
		ultima_ = objetivo_.actualizar(personas_, ahora);
	const Mando orden = conductor_.avanzar(ultima_, ajustes_, estado, ahora);
	situacion_ = !objetivo_.hay()     ? Situacion::ElegirPersona
				 : ultima_            ? Situacion::Siguiendo
				 : conductor_.perdida() ? Situacion::Perdida
									  : Situacion::Buscando;
	ordenar(orden);
	publicar();
}

void Seguidor::ordenar(const Mando &orden)
{
	const bool mueve = !orden.quieta();
	if ((mueve || mandando_ || orden.volverA >= 0) && alOrdenar)
		alOrdenar(orden);
	mandando_ = mueve;
}

void Seguidor::publicar()
{
	QMutexLocker bloqueo(&mutex_);
	vista_ = {personas_, ultima_ ? ultima_->id : 0, ajustes_.mediaZona(), siguiendo_};
}

Vista Seguidor::vista() const
{
	QMutexLocker bloqueo(&mutex_);
	return vista_;
}

} // namespace Seguimiento
