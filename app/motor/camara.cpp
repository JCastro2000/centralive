#include "camara.h"

#include "enlace_ptz.h"
#include "guardian_ptz.h"

#define NOMINMAX
#include <windows.h>

#include <QCoreApplication>
#include <QDebug>
#include <QElapsedTimer>
#include <QHash>
#include <QHostAddress>
#include <QMap>
#include <QMutex>
#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QTcpSocket>
#include <QThread>
#include <QUdpSocket>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <optional>
#include <thread>

using namespace Qt::StringLiterals;

namespace {

qint64 ahoraMs()
{
	using namespace std::chrono;
	return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

constexpr int reintentoTcpMs = 2000;
constexpr int consultaMs = 500; // Posición y zoom por turnos.
// En movimiento, posición y zoom por turnos: cada uno unas tres veces por segundo. Tras
// estas sin contestar, no se le vuelve a preguntar mientras se mueve.
constexpr int consultaMovimientoMs = 165;
constexpr int sinContestarTope = 8;
constexpr int silencioMs = 3500;
constexpr int primeraRespuestaMs = 2500;
constexpr int reenvioMs = 300;
constexpr int envios = 3;
// Tras la última orden de movimiento, antes de llamar a una posición: así no la corta ni se
// confunde su respuesta con la de la anterior.
constexpr int reposoMs = 150;

// El lado del programa de «guardian_ptz.exe»: lo arranca y le cuenta a qué cámara mandar
// la parada y si hace falta, por memoria compartida. Solo se usa desde el hilo de red.
class Guardian {
public:
	Guardian(const QString &ruta, const std::function<void(const QString &)> &registrar)
		: ruta_(ruta), registrar_(registrar)
	{
	}
	~Guardian()
	{
		// Se le pide que se vaya y se espera: no queda ninguno suelto.
		if (proceso_) {
			SetEvent(cierre_);
			WaitForSingleObject(proceso_, 2000);
			CloseHandle(proceso_);
		}
		if (datos_)
			UnmapViewOfFile(datos_);
		if (memoria_)
			CloseHandle(memoria_);
		if (cierre_)
			CloseHandle(cierre_);
	}

	void vigilar(const DestinoPtz &destino)
	{
		if (!preparar())
			return;
		const int otra = 1 - datos_->vigente.load();
		MemoriaGuardian::Ranura &r = datos_->ranuras[otra];
		const QByteArray ip = destino.ip.toLatin1();
		qstrncpy(r.ip, ip.constData(), sizeof(r.ip));
		r.puerto = destino.puerto;
		r.tipo = int(destino.tipo);
		datos_->peligro = 0;
		datos_->vigente = otra;
		intentos_ = 0;
		if (!vivo())
			arrancar();
	}

	void peligro(bool si)
	{
		if (datos_)
			datos_->peligro = si;
	}

	// Si se ha muerto, se arranca otro (unas pocas veces).
	void revisar()
	{
		if (proceso_ && !vivo() && intentos_ < 3) {
			registrar_(u"El guardián de la cámara se cerró: se vuelve a arrancar."_s);
			arrancar();
		}
	}

	qint64 pid() const { return vivo() ? pid_ : 0; }

private:
	bool vivo() const { return proceso_ && WaitForSingleObject(proceso_, 0) == WAIT_TIMEOUT; }

	bool preparar()
	{
		if (datos_)
			return true;
		SECURITY_ATTRIBUTES heredable{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
		if (!memoria_)
			memoria_ = CreateFileMappingW(INVALID_HANDLE_VALUE, &heredable, PAGE_READWRITE, 0,
										  sizeof(MemoriaGuardian), nullptr);
		if (!cierre_)
			cierre_ = CreateEventW(&heredable, TRUE, FALSE, nullptr);
		void *vista = memoria_ && cierre_ ? MapViewOfFile(memoria_, FILE_MAP_WRITE, 0, 0, 0) : nullptr;
		if (!vista) {
			registrar_(u"No se pudo preparar el guardián de la cámara."_s);
			return false;
		}
		datos_ = new (vista) MemoriaGuardian;
		return true;
	}

	void arrancar()
	{
		++intentos_;
		if (proceso_)
			CloseHandle(proceso_);
		proceso_ = nullptr;
		// Solo hereda la memoria y el aviso de cierre: ni puertos ni archivos del programa.
		HANDLE heredados[] = {memoria_, cierre_};
		SIZE_T largo = 0;
		InitializeProcThreadAttributeList(nullptr, 1, 0, &largo);
		QByteArray sitio(qsizetype(largo), '\0');
		STARTUPINFOEXW inicio = {};
		inicio.StartupInfo.cb = sizeof(inicio);
		inicio.StartupInfo.dwFlags = STARTF_FORCEOFFFEEDBACK;
		inicio.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(sitio.data());
		bool bien = InitializeProcThreadAttributeList(inicio.lpAttributeList, 1, 0, &largo) &&
					UpdateProcThreadAttribute(inicio.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
											  heredados, sizeof(heredados), nullptr, nullptr);
		std::wstring orden = u"\"%1\" %2 %3 %4"_s.arg(ruta_)
								 .arg(GetCurrentProcessId())
								 .arg(quintptr(memoria_))
								 .arg(quintptr(cierre_))
								 .toStdWString();
		PROCESS_INFORMATION p = {};
		bien = bien && CreateProcessW(ruta_.toStdWString().c_str(), orden.data(), nullptr, nullptr, TRUE,
									  CREATE_NO_WINDOW | NORMAL_PRIORITY_CLASS | EXTENDED_STARTUPINFO_PRESENT,
									  nullptr, nullptr, &inicio.StartupInfo, &p);
		const DWORD error = GetLastError();
		if (!bien) {
			registrar_(u"No se pudo arrancar el guardián de la cámara (error %1): si el programa se cierra "
					   "de golpe mientras la mueve, puede seguir girando."_s.arg(error));
			return;
		}
		CloseHandle(p.hThread);
		proceso_ = p.hProcess;
		pid_ = p.dwProcessId;
	}

	const QString ruta_;
	const std::function<void(const QString &)> &registrar_;
	HANDLE memoria_ = nullptr;
	HANDLE cierre_ = nullptr;
	HANDLE proceso_ = nullptr;
	MemoriaGuardian *datos_ = nullptr;
	qint64 pid_ = 0;
	int intentos_ = 0;
};

} // namespace

bool DestinoPtz::valido() const
{
	const QHostAddress a(ip);
	return puerto && ip.count(u'.') == 3 && a.protocol() == QAbstractSocket::IPv4Protocol && a.toIPv4Address() &&
		   !a.isMulticast() && !a.isBroadcast();
}

QString nombreDeEnlace(EnlacePtz tipo)
{
	return tipo == EnlacePtz::ViscaIp ? u"visca-ip"_s : tipo == EnlacePtz::Tcp ? u"tcp"_s : u"udp"_s;
}

EnlacePtz enlaceDe(const QString &nombre)
{
	return nombre == u"visca-ip"_s ? EnlacePtz::ViscaIp : nombre == u"tcp"_s ? EnlacePtz::Tcp : EnlacePtz::Udp;
}

quint16 puertoDeFabrica(EnlacePtz tipo)
{
	return tipo == EnlacePtz::ViscaIp ? 52381 : 5678;
}

struct ConexionPtz::Compartido {
	struct Peticion {
		int numero = 0;
		bool guardar = false;
		int memoria = 0;
		int esperaMs = 0;
		int retrasoMs = 0;
		qint64 pedida = 0;
	};

	mutable QMutex mutex;
	DestinoPtz destino;
	int version = 0; // Cambia con el destino.
	Visca::Ordenes ordenes;
	std::optional<Peticion> peticion; // La que todavía no ha recogido el hilo.
	bool detenida = false;            // Se ha pedido parar: cancela lo que haya en viaje.
	bool salir = false;
	int ultimo = 0;
	QMap<int, ResultadoPtz> resultados;
	ConexionEstado estado = ConexionEstado::SinConfigurar;
	std::optional<QPoint> posicion;
	std::optional<int> zoom;
	std::optional<int> zoomPedido; // Todavía sin enviar.
	qint64 guardian = 0; // Su identificador de proceso.
	// No cambian después de arrancar el hilo.
	QString rutaGuardian;
	std::function<void(const QString &)> registrar;
	std::thread hilo;

	// Con el candado puesto.
	void terminar(int numero, ResultadoPtz r)
	{
		resultados.insert(numero, r);
		while (resultados.size() > 32)
			resultados.erase(resultados.begin());
	}
	void cancelarPendiente()
	{
		if (peticion)
			terminar(peticion->numero, ResultadoPtz::Cancelado);
		peticion.reset();
	}
};

class ConexionPtz::Hilo {
public:
	explicit Hilo(Compartido &c) : c_(c), guardian_(c.rutaGuardian, c.registrar) {}

	void correr()
	{
		while (vuelta())
			;
		parar();
	}

private:
	struct Llamada {
		Compartido::Peticion p;
		int enviada = 0;
		qint64 primera = 0;
		qint64 ultima = 0;
		bool confirmada = false;
		int socket = -1;
		QList<quint32> secuencias;
	};

	// La parada de despedida: varias veces, por si se pierde un paquete.
	void parar()
	{
		if (!enlace_)
			return;
		// Con TCP cortado hace poco de moverse, se intenta una vez más para parar.
		if (!enlace_->abierto() && (ahoraMs() - movida_ > 10000 || !enlace_->conectar()))
			return;
		Visca::Ordenes ordenes;
		ordenes.detener();
		bool enviada = true;
		while (ordenes.parando()) {
			if (const auto m = ordenes.siguiente(ahoraMs()))
				enviada = enlace_->enviar(*m).has_value() && enviada;
			else
				QThread::msleep(5);
		}
		enlace_->terminarDeEnviar();
		// Todo parado: si ahora muere el programa, el guardián no tiene que hacer nada.
		if (enviada)
			guardian_.peligro(false);
	}

	void acabar(ResultadoPtz r)
	{
		if (!llamada_)
			return;
		QMutexLocker bloqueo(&c_.mutex);
		c_.terminar(llamada_->p.numero, r);
		llamada_.reset();
	}

	bool vuelta()
	{
		DestinoPtz destino;
		int version;
		{
			QMutexLocker bloqueo(&c_.mutex);
			if (c_.salir)
				return false;
			destino = c_.destino;
			version = c_.version;
		}
		if (version != version_) {
			// Antes de soltar la anterior, que no se quede moviéndose.
			parar();
			acabar(ResultadoPtz::Cancelado);
			enlace_.reset();
			version_ = version;
			abierto_ = ahoraMs();
			respuesta_ = consulta_ = -100000;
			sinContestar_[0] = sinContestar_[1] = 0;
			intento_ = -100000;
			intentado_ = false;
			fallo_ = false;
			if (destino.valido()) {
				enlace_ = std::make_unique<Enlace>(destino);
				// Antes de la primera orden de movimiento, ya vigilado.
				guardian_.vigilar(destino);
			}
		}
		if (!enlace_) {
			QMutexLocker bloqueo(&c_.mutex);
			if (c_.peticion)
				c_.terminar(c_.peticion->numero, ResultadoPtz::Error);
			c_.peticion.reset();
			c_.detenida = false;
			c_.zoomPedido.reset();
			c_.ordenes = {};
			c_.estado = ConexionEstado::SinConfigurar;
			c_.guardian = guardian_.pid();
			bloqueo.unlock();
			QThread::msleep(10);
			return true;
		}
		if (enlace_->esTcp() && !enlace_->abierto() && ahoraMs() - intento_ >= reintentoTcpMs) {
			const bool conectada = enlace_->conectar();
			intento_ = ahoraMs();
			intentado_ = true;
			if (conectada) {
				// Pudo quedarse moviendo al cortarse: lo primero, parar.
				QMutexLocker bloqueo(&c_.mutex);
				c_.ordenes.detener();
				abierto_ = ahoraMs();
			}
		}

		for (const Enlace::Recibido &r : enlace_->recibir(5))
			atender(r);

		const qint64 ahora = ahoraMs();
		std::optional<QByteArray> orden;
		std::optional<Compartido::Peticion> nueva;
		std::optional<int> zoom;
		bool detenida = false;
		bool libre = false;
		bool moviendo = false;
		{
			QMutexLocker bloqueo(&c_.mutex);
			detenida = std::exchange(c_.detenida, false);
			nueva = std::exchange(c_.peticion, std::nullopt);
			// Sin conexión no se gastan las órdenes: la parada saldrá al volver.
			if (enlace_->abierto())
				orden = c_.ordenes.siguiente(ahora);
			libre = !c_.ordenes.parando() && !c_.ordenes.moviendo() && c_.ordenes.puede(ahora);
			moviendo = c_.ordenes.moviendo() && !c_.ordenes.parando() && c_.ordenes.puede(ahora);
			// Después de las paradas, que si no le cortarían el recorrido.
			if (libre && !orden && enlace_->abierto())
				zoom = std::exchange(c_.zoomPedido, std::nullopt);
		}
		if (detenida || nueva)
			acabar(ResultadoPtz::Cancelado);
		if (nueva)
			llamada_ = Llamada{*nueva};
		if (orden) {
			if (*orden != Visca::detener() && *orden != Visca::zoom(0))
				guardian_.peligro(true);
			enviar(*orden);
			movida_ = ahora;
		}
		if (zoom) {
			enviar(Visca::fijarZoom(*zoom));
			movida_ = ahora;
			libre = false;
		}
		llamar(ahora, libre && !orden);

		// De vez en cuando se pregunta algo, para saber si sigue ahí. No durante un viaje:
		// no se sabría de quién es la respuesta.
		if (!llamada_ && !orden && libre && ahora - consulta_ >= consultaMs) {
			consulta_ = ahora;
			guardian_.revisar();
			enviar(tocaZoom_ ? Visca::leerZoom() : Visca::leerPosicion());
			tocaZoom_ = !tocaZoom_;
		} else if (!llamada_ && !orden && moviendo && enlace_->abierto() &&
				   ahora - consulta_ >= consultaMovimientoMs) {
			// Sin anotarlo como enviado: no retrasa ninguna orden ni parada.
			consulta_ = ahora;
			int &sin = sinContestar_[tocaZoom_];
			if (sin < sinContestarTope) {
				++sin;
				enlace_->enviar(tocaZoom_ ? Visca::leerZoom() : Visca::leerPosicion());
			}
			tocaZoom_ = !tocaZoom_;
		}
		publicar(ahora);
		return true;
	}

	std::optional<quint32> enviar(const QByteArray &m)
	{
		if (!enlace_->abierto())
			return {};
		const std::optional<quint32> secuencia = enlace_->enviar(m);
		fallo_ = !secuencia;
		QMutexLocker bloqueo(&c_.mutex);
		c_.ordenes.enviado(ahoraMs());
		return secuencia;
	}

	void llamar(qint64 ahora, bool libre)
	{
		if (!llamada_)
			return;
		Llamada &l = *llamada_;
		// Sin conexión no hay viaje que esperar.
		if (!l.enviada && !enlace_->abierto()) {
			if (intentado_)
				acabar(ResultadoPtz::Error);
			return;
		}
		const bool toca = !l.enviada ? ahora - l.p.pedida >= l.p.retrasoMs && ahora - movida_ >= reposoMs
									 : !l.confirmada && l.enviada < envios && ahora - l.ultima >= reenvioMs;
		if (libre && toca) {
			if (!l.enviada) {
				enlace_->vaciar();
				l.primera = ahora;
			}
			if (!l.p.guardar)
				guardian_.peligro(true);
			const auto secuencia = enviar(l.p.guardar ? Visca::guardarMemoria(l.p.memoria)
													  : Visca::recordarMemoria(l.p.memoria));
			if (secuencia)
				l.secuencias.append(*secuencia);
			++l.enviada;
			l.ultima = ahora;
		}
		if (!l.enviada)
			return;
		if (l.p.guardar) {
			if (!l.confirmada && l.enviada >= envios && ahora - l.ultima >= reenvioMs)
				acabar(ResultadoPtz::SinRespuesta);
			else if (l.confirmada && ahora - l.ultima >= 2000)
				acabar(ResultadoPtz::PorRespuesta);
			return;
		}
		// Si ha confirmado, se le da más tiempo a que avise de que llegó.
		const int tope = l.confirmada ? std::max(2 * l.p.esperaMs, l.p.esperaMs + 5000) : l.p.esperaMs;
		if (ahora - l.primera >= tope)
			acabar(ResultadoPtz::PorTiempo);
	}

	void atender(const Enlace::Recibido &recibido)
	{
		const auto r = Visca::leer(recibido.mensaje);
		if (!r)
			return;
		respuesta_ = ahoraMs();
		if (r->tipo == Visca::Tipo::Datos) {
			QMutexLocker bloqueo(&c_.mutex);
			if (version_ == c_.version) {
				if (const auto p = Visca::posicionDe(*r)) {
					c_.posicion = p;
					sinContestar_[0] = 0;
				}
				if (const auto z = Visca::zoomDe(*r)) {
					c_.zoom = z;
					sinContestar_[1] = 0;
				}
			}
		}
		if (!llamada_ || !llamada_->enviada)
			return;
		Llamada &l = *llamada_;
		// Con cabecera se sabe de quién es la respuesta.
		if (enlace_->conSecuencia() && !l.secuencias.contains(recibido.secuencia))
			return;
		switch (r->tipo) {
		case Visca::Tipo::Confirmacion:
			l.confirmada = true;
			l.socket = r->socket;
			break;
		case Visca::Tipo::Fin:
			if (l.socket < 0 || r->socket == l.socket)
				acabar(ResultadoPtz::PorRespuesta);
			break;
		case Visca::Tipo::Error:
			// 03: no le caben más órdenes; se reenvía. Sin socket y tras confirmar, es de otra.
			if (r->error != 0x03 && (!l.confirmada || r->socket == l.socket))
				acabar(ResultadoPtz::Error);
			break;
		case Visca::Tipo::Datos:
			break;
		}
	}

	void publicar(qint64 ahora)
	{
		ConexionEstado estado;
		const bool contestado = respuesta_ >= abierto_;
		if (!enlace_->abierto())
			estado = intentado_ ? ConexionEstado::NoResponde : ConexionEstado::Conectando;
		else if (fallo_)
			estado = ConexionEstado::NoResponde;
		else if (contestado)
			estado = ahora - respuesta_ < silencioMs || llamada_ ? ConexionEstado::Conectada
																 : ConexionEstado::NoResponde;
		else
			estado = ahora - abierto_ < primeraRespuestaMs ? ConexionEstado::Conectando
														   : ConexionEstado::SinContestar;
		QMutexLocker bloqueo(&c_.mutex);
		// Si la dirección acaba de cambiar, esto es de la anterior.
		if (version_ == c_.version) {
			c_.estado = estado;
			c_.guardian = guardian_.pid();
			if (!c_.ordenes.moviendo() && !c_.ordenes.parando() && !(llamada_ && !llamada_->p.guardar))
				guardian_.peligro(false);
			if (estado != ConexionEstado::Conectada) {
				c_.posicion.reset();
				c_.zoom.reset();
			}
		}
	}

	Compartido &c_;
	Guardian guardian_;
	std::unique_ptr<Enlace> enlace_;
	std::optional<Llamada> llamada_;
	int version_ = 0;
	qint64 abierto_ = 0;
	qint64 respuesta_ = -100000;
	qint64 consulta_ = -100000;
	qint64 movida_ = -100000;
	qint64 intento_ = -100000;
	bool intentado_ = false;
	bool fallo_ = false;
	bool tocaZoom_ = false;
	int sinContestar_[2] = {}; // Posición y zoom.
};

ConexionPtz::ConexionPtz(std::function<void(const QString &)> registrar, const QString &guardian)
	: c_(std::make_unique<Compartido>())
{
	c_->registrar = registrar ? std::move(registrar)
							  : [](const QString &texto) { qWarning().noquote() << texto; };
	c_->rutaGuardian = !guardian.isEmpty()
						   ? guardian
						   : QCoreApplication::applicationDirPath() + u"/guardian_ptz.exe"_s;
	c_->hilo = std::thread([c = c_.get()] { Hilo(*c).correr(); });
}

ConexionPtz::~ConexionPtz()
{
	{
		QMutexLocker bloqueo(&c_->mutex);
		c_->salir = true;
	}
	c_->hilo.join();
}

void ConexionPtz::configurar(const DestinoPtz &destino)
{
	QMutexLocker bloqueo(&c_->mutex);
	if (destino == c_->destino)
		return;
	c_->destino = destino;
	++c_->version;
	// Lo pedido era para la anterior: el hilo la para y empieza de cero.
	c_->ordenes = {};
	c_->cancelarPendiente();
	c_->posicion.reset();
	c_->zoom.reset();
	c_->zoomPedido.reset();
	c_->estado = destino.valido() ? ConexionEstado::Conectando : ConexionEstado::SinConfigurar;
}

DestinoPtz ConexionPtz::destino() const
{
	QMutexLocker bloqueo(&c_->mutex);
	return c_->destino;
}

void ConexionPtz::mover(const Visca::Movimiento &movimiento)
{
	QMutexLocker bloqueo(&c_->mutex);
	if (!c_->destino.valido())
		return;
	// Manejar a mano deja sin efecto el viaje a una posición.
	if (!movimiento.quieto()) {
		c_->cancelarPendiente();
		c_->detenida = true;
		c_->zoomPedido.reset();
	}
	c_->ordenes.mover(movimiento, ahoraMs());
}

bool ConexionPtz::renovar()
{
	QMutexLocker bloqueo(&c_->mutex);
	return c_->ordenes.renovar(ahoraMs());
}

void ConexionPtz::detener()
{
	QMutexLocker bloqueo(&c_->mutex);
	c_->cancelarPendiente();
	c_->detenida = true;
	c_->zoomPedido.reset();
	c_->ordenes.detener();
}

int ConexionPtz::ir(int memoria, int esperaMs, int retrasoMs)
{
	QMutexLocker bloqueo(&c_->mutex);
	// Lo que se estuviera moviendo a mano se para antes.
	c_->ordenes.mover({}, ahoraMs());
	c_->cancelarPendiente();
	c_->zoomPedido.reset();
	const int numero = ++c_->ultimo;
	c_->peticion = Compartido::Peticion{numero, false, memoria, esperaMs, retrasoMs, ahoraMs()};
	return numero;
}

int ConexionPtz::guardar(int memoria)
{
	QMutexLocker bloqueo(&c_->mutex);
	c_->cancelarPendiente();
	const int numero = ++c_->ultimo;
	c_->peticion = Compartido::Peticion{numero, true, memoria, 0, 0, ahoraMs()};
	return numero;
}

ResultadoPtz ConexionPtz::resultado(int numero) const
{
	QMutexLocker bloqueo(&c_->mutex);
	return c_->resultados.value(numero, ResultadoPtz::Pendiente);
}

ConexionEstado ConexionPtz::estado() const
{
	QMutexLocker bloqueo(&c_->mutex);
	return c_->estado;
}

std::optional<QPoint> ConexionPtz::posicion() const
{
	QMutexLocker bloqueo(&c_->mutex);
	return c_->posicion;
}

std::optional<int> ConexionPtz::zoom() const
{
	QMutexLocker bloqueo(&c_->mutex);
	return c_->zoom;
}

void ConexionPtz::fijarZoom(int posicion)
{
	QMutexLocker bloqueo(&c_->mutex);
	if (!c_->destino.valido())
		return;
	c_->ordenes.mover({}, ahoraMs());
	c_->cancelarPendiente();
	c_->detenida = true;
	c_->zoomPedido = posicion;
}

qint64 ConexionPtz::guardianPid() const
{
	QMutexLocker bloqueo(&c_->mutex);
	return c_->guardian;
}

struct BuscadorPtz::Compartido {
	mutable QMutex mutex;
	QList<DestinoPtz> encontradas;
	std::atomic<bool> terminado = false;
	std::atomic<bool> salir = false;
	std::thread hilo;
};

BuscadorPtz::BuscadorPtz(const QList<DestinoPtz> &direcciones) : c_(std::make_unique<Compartido>())
{
	c_->hilo = std::thread([c = c_.get(), direcciones] {
		QUdpSocket socket;
		const bool local = std::ranges::all_of(
			direcciones, [](const DestinoPtz &d) { return QHostAddress(d.ip).isLoopback(); });
		socket.bind(local ? QHostAddress(QHostAddress::LocalHost) : QHostAddress(QHostAddress::AnyIPv4), 0);
		seguirEscuchando(socket.socketDescriptor());
		QElapsedTimer reloj;
		reloj.start();
		const auto recibir = [&](int ms) {
			if (!socket.hasPendingDatagrams() && !socket.waitForReadyRead(ms) &&
				socket.error() != QAbstractSocket::SocketTimeoutError)
				QThread::msleep(ms);
			while (socket.hasPendingDatagrams()) {
				const QNetworkDatagram d = socket.receiveDatagram(512);
				if (!d.isValid())
					break;
				for (const DestinoPtz &destino : direcciones) {
					if (d.senderPort() != destino.puerto ||
						d.senderAddress().toIPv4Address() != QHostAddress(destino.ip).toIPv4Address())
						continue;
					QByteArray mensaje = d.data();
					if (destino.tipo == EnlacePtz::ViscaIp) {
						const auto p = Visca::sinCabecera(mensaje);
						mensaje = p ? p->datos : QByteArray();
					}
					QMutexLocker bloqueo(&c->mutex);
					if (Visca::leer(mensaje) && !c->encontradas.contains(destino))
						c->encontradas.append(destino);
				}
			}
		};
		int enviadas = 0;
		for (const DestinoPtz &d : direcciones) {
			if (c->salir)
				return;
			if (!d.valido() || d.tipo == EnlacePtz::Tcp)
				continue;
			QByteArray m = Visca::leerPosicion();
			if (d.tipo == EnlacePtz::ViscaIp)
				m = Visca::conCabecera(Visca::tipoConsulta, 1, m);
			socket.writeDatagram(m, QHostAddress(d.ip), d.puerto);
			// De a poco, para no inundar la red.
			if (++enviadas % 32 == 0)
				recibir(10);
		}
		const qint64 fin = reloj.elapsed() + esperaMs;
		while (!c->salir && reloj.elapsed() < fin)
			recibir(20);
		c->terminado = true;
	});
}

BuscadorPtz::~BuscadorPtz()
{
	c_->salir = true;
	c_->hilo.join();
}

bool BuscadorPtz::terminado() const
{
	return c_->terminado;
}

QList<DestinoPtz> BuscadorPtz::encontradas() const
{
	QMutexLocker bloqueo(&c_->mutex);
	return c_->encontradas;
}

QList<DestinoPtz> direccionesDeLaRedLocal()
{
	const QList<std::pair<QHostAddress, int>> privadas{
		QHostAddress::parseSubnet(u"10.0.0.0/8"_s), QHostAddress::parseSubnet(u"172.16.0.0/12"_s),
		QHostAddress::parseSubnet(u"192.168.0.0/16"_s), QHostAddress::parseSubnet(u"169.254.0.0/16"_s)};
	QList<quint32> redes;
	QList<DestinoPtz> lista;
	for (const QNetworkInterface &i : QNetworkInterface::allInterfaces()) {
		const auto f = i.flags();
		if (!(f & QNetworkInterface::IsUp) || !(f & QNetworkInterface::IsRunning) ||
			(f & QNetworkInterface::IsLoopBack))
			continue;
		for (const QNetworkAddressEntry &e : i.addressEntries()) {
			const QHostAddress a = e.ip();
			if (a.protocol() != QAbstractSocket::IPv4Protocol ||
				std::ranges::none_of(privadas, [&a](const auto &r) { return a.isInSubnet(r); }))
				continue;
			// Como mucho las 254 de su alrededor, aunque la red sea mayor.
			const int bits = std::clamp(e.prefixLength(), 24, 30);
			const quint32 mascara = ~quint32(0) << (32 - bits);
			const quint32 red = a.toIPv4Address() & mascara;
			if (redes.contains(red))
				continue;
			redes.append(red);
			for (quint32 n = red + 1; n < (red | ~mascara); ++n) {
				if (n == a.toIPv4Address())
					continue;
				const QString ip = QHostAddress(n).toString();
				lista.append({ip, puertoDeFabrica(EnlacePtz::Udp), EnlacePtz::Udp});
				lista.append({ip, puertoDeFabrica(EnlacePtz::ViscaIp), EnlacePtz::ViscaIp});
			}
		}
	}
	return lista;
}
