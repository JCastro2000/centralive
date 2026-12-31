// El asistente de primer inicio, la vista de todas las entradas, el micrófono ambiente, el
// teclado MIDI y las actualizaciones, con la ventana de verdad y todos los aparatos
// inventados. Abre ventanas: con lanzador.exe. Con una carpeta, guarda capturas.

#include "tipos_comun.h"

#include "actualizador.h"
#include "ambiente.h"
#include "asistente.h"
#include "camara_falsa.h"
#include "configurar.h"
#include "firma.h"
#include "midi.h"
#include "midi_entrada.h"
#include "vista.h"

#include <util/platform.h>

#include <bcrypt.h>

#include <QCryptographicHash>
#include <QMouseEvent>
#include <QListWidget>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QScreen>
#include <QTcpServer>
#include <QTcpSocket>

#include <cmath>
#include <mutex>

namespace {

template<class T> T *en(QWidget *w, const QString &nombre)
{
	T *t = w->findChild<T *>(nombre);
	if (!t) {
		std::printf("No hay «%s»\n", qPrintable(nombre));
		std::fflush(stdout);
		std::_Exit(1);
	}
	return t;
}

// ---------------------------------------------------------------- aparatos inventados

// Un micrófono que entrega un tono.
struct Microfono {
	obs_source_t *source;
	std::atomic<bool> parar = false;
	std::thread hilo;
};

std::atomic<int> microfonosVivos = 0;

void registrarMicrofono()
{
	static obs_source_info info = {};
	info.id = "prueba_microfono";
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_AUDIO;
	info.get_name = [](void *) { return "Micrófono de prueba"; };
	info.create = [](obs_data_t *, obs_source_t *source) -> void * {
		auto *m = new Microfono{source};
		++microfonosVivos;
		m->hilo = std::thread([m] {
			float muestras[480];
			for (int i = 0; i < 480; ++i)
				muestras[i] = 0.2f * float(std::sin(2 * 3.14159265358979 * 500 * i / 48000.0));
			uint64_t cuando = os_gettime_ns();
			while (!m->parar) {
				obs_source_audio audio = {};
				audio.data[0] = audio.data[1] = reinterpret_cast<const uint8_t *>(muestras);
				audio.frames = 480;
				audio.speakers = SPEAKERS_STEREO;
				audio.format = AUDIO_FORMAT_FLOAT_PLANAR;
				audio.samples_per_sec = 48000;
				audio.timestamp = cuando;
				obs_source_output_audio(m->source, &audio);
				cuando += 10000000;
				os_sleepto_ns(cuando);
			}
		});
		return m;
	};
	info.destroy = [](void *datos) {
		auto *m = static_cast<Microfono *>(datos);
		m->parar = true;
		m->hilo.join();
		--microfonosVivos;
		delete m;
	};
	obs_register_source(&info);
}

// Una salida de sonido que solo anota el mayor valor que le llega.
std::atomic<float> picoEnSalida = 0;

struct AparatoFalso : Aparato {
	bool sonando = false;
	bool abrir(const QString &id) override
	{
		sonando = id == u"mesa-usb"_s;
		return true;
	}
	bool vuelta(const Rellenar &rellenar) override
	{
		float bufer[960];
		rellenar(bufer, 480);
		if (sonando)
			for (const float v : bufer)
				if (std::abs(v) > picoEnSalida)
					picoEnSalida = std::abs(v);
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
		return true;
	}
};

// Un teclado MIDI inventado, que se puede enchufar y desenchufar.
struct Teclado88 {
	std::mutex mutex;
	QStringList puestos;
	QHash<QString, AparatosMidi::Recibir> abiertos;

	void enchufar(const QString &nombre)
	{
		const std::lock_guard b(mutex);
		puestos.append(nombre);
	}
	void desenchufar(const QString &nombre)
	{
		const std::lock_guard b(mutex);
		puestos.removeAll(nombre);
	}
	bool abierto(const QString &nombre)
	{
		const std::lock_guard b(mutex);
		return abiertos.contains(nombre);
	}
	void tocar(int estado, int numero, int valor)
	{
		AparatosMidi::Recibir recibir;
		{
			const std::lock_guard b(mutex);
			if (abiertos.isEmpty())
				return;
			recibir = *abiertos.begin();
		}
		recibir(quint32(estado) | quint32(numero) << 8 | quint32(valor) << 16);
		esperar(40);
	}
} teclado;

struct MidiFalso : AparatosMidi {
	QStringList lista() override
	{
		const std::lock_guard b(teclado.mutex);
		return teclado.puestos;
	}
	bool abrir(const QString &nombre, Recibir recibir) override
	{
		const std::lock_guard b(teclado.mutex);
		teclado.abiertos.insert(nombre, recibir);
		return true;
	}
	void cerrar(const QString &nombre) override
	{
		const std::lock_guard b(teclado.mutex);
		teclado.abiertos.remove(nombre);
	}
};

// ---------------------------------------------------------------- cuentas

void probarCuentas()
{
	// Micrófono ambiente.
	Ambiente a;
	AjustesAmbiente x;
	x.himnoDb = 0;
	x.subidaMs = 1000;
	x.bajadaMs = 2000;
	x.retrasoBajadaMs = 500;
	a.ponerAjustes(x);
	const auto cerca = [](double v, double quiero) { return std::abs(v - quiero) < 0.02; };
	COMPROBAR(a.mirar(0, 0) == 0);
	COMPROBAR(a.mirar(100, 1) == 0 && cerca(a.mirar(600, 1), 0.5) && a.mirar(1100, 1) == 1);
	// Al quitarlo espera, y luego baja en dos segundos.
	COMPROBAR(a.mirar(2000, 0) == 1 && a.mirar(2400, 0) == 1);
	a.mirar(2500, 0);
	COMPROBAR(cerca(a.mirar(3500, 0), 0.5) && a.mirar(4600, 0) == 0);
	// Si vuelve antes del retraso, no llega a bajar.
	a.mirar(5000, 2);
	a.mirar(6100, 2);
	a.mirar(6200, 0);
	COMPROBAR(a.mirar(6500, 2) == 1 && a.mirar(8000, 2) == 1);
	// Manda el operador hasta el siguiente himno.
	a.manda();
	COMPROBAR(a.mirar(8100, 2) < 0 && a.mirar(8200, 0) < 0 && a.mirar(9000, 0) < 0);
	COMPROBAR(a.mirar(9100, 3) >= 0 && !a.manual());
	// Forzado.
	a.ponerModo(Ambiente::Modo::Apagado);
	a.mirar(10000, 3);
	COMPROBAR(a.mirar(13000, 3) == 0);
	a.ponerModo(Ambiente::Modo::Encendido);
	a.mirar(14000, 0);
	COMPROBAR(a.mirar(16000, 0) == 1);
	// El operador lo dejó en 0,8 y empieza otro himno: la rampa parte de ahí, sin saltos.
	Ambiente b;
	x.reposoDb = -40;
	b.ponerAjustes(x);
	b.mirar(0, 1, 0.3);
	b.manda();
	COMPROBAR(b.mirar(100, 1, 0.8) < 0);
	double antes = 0.8;
	bool seguido = true;
	for (int t = 150; t <= 2500; t += 50) {
		const double v = b.mirar(t, 2, 0.8);
		seguido &= v >= 0 && std::abs(v - antes) <= 50.0 / x.subidaMs + 1e-9;
		antes = v;
	}
	COMPROBAR(seguido && antes == 1.0);
	x.reposoDb = -60;
	x.automatico = false;
	a.ponerAjustes(x);
	a.ponerModo(Ambiente::Modo::Automatico);
	COMPROBAR(a.mirar(17000, 3) < 0);
	COMPROBAR(AjustesAmbiente::deJson(x.aJson()) == x);
	COMPROBAR(AjustesAmbiente::deJson({{u"himnoDb"_s, 40}}).himnoDb == 0);

	// MIDI.
	COMPROBAR(MensajeMidi::de(0x007F3C90)->clave() == u"nota:1:60"_s);
	COMPROBAR(MensajeMidi::de(0x00403C81)->valor == 0);
	COMPROBAR(!MensajeMidi::de(0x0000F8));
	QJsonObject mapa;
	asignarMidi(mapa, u"nota:1:60"_s, u"lanzar"_s);
	asignarMidi(mapa, u"mando:1:7"_s, u"volumen:general"_s);
	asignarMidi(mapa, u"mando:1:64"_s, u"corte"_s);
	// Una acción, una sola tecla.
	asignarMidi(mapa, u"nota:1:62"_s, u"lanzar"_s);
	COMPROBAR(claveMidiDe(mapa, u"lanzar"_s) == u"nota:1:62"_s && mapa.size() == 3);
	LectorMidi lector;
	COMPROBAR(lector.leer(mapa, {MensajeMidi::Tipo::Nota, 1, 62, 90})->accion == u"lanzar"_s);
	COMPROBAR(!lector.leer(mapa, {MensajeMidi::Tipo::Nota, 1, 62, 0}));
	COMPROBAR(!lector.leer(mapa, {MensajeMidi::Tipo::Nota, 1, 61, 90}));
	// Un pedal actúa al pasar de la mitad, no en cada valor.
	COMPROBAR(lector.leer(mapa, {MensajeMidi::Tipo::Mando, 1, 64, 127}).has_value());
	COMPROBAR(!lector.leer(mapa, {MensajeMidi::Tipo::Mando, 1, 64, 120}));
	lector.leer(mapa, {MensajeMidi::Tipo::Mando, 1, 64, 0});
	COMPROBAR(lector.leer(mapa, {MensajeMidi::Tipo::Mando, 1, 64, 127}).has_value());
	COMPROBAR(lector.leer(mapa, {MensajeMidi::Tipo::Mando, 1, 7, 127})->volumen == 1.0);

	// Versiones y manifiesto.
	COMPROBAR(compararVersiones(u"1.2.10"_s, u"1.2.9"_s) > 0 && compararVersiones(u"1.2"_s, u"1.2.0"_s) == 0);
	COMPROBAR(!versionValida(u"1.2-b"_s) && !versionValida(u"..\\1"_s));
	COMPROBAR(!direccionPermitida(QUrl(u"http://ejemplo.invalid/v.json"_s)));
	COMPROBAR(!direccionPermitida(QUrl(u"file:///c:/v.json"_s)));
	QString motivo;
	const QUrl base(u"https://ejemplo.invalid/d/version.json"_s);
	const QByteArray sha(64, 'a');
	const auto manifiesto = [&](const QByteArray &url, const QByteArray &version = "2.0.0") {
		return Manifiesto::leer("{\"version\":\"" + version + "\",\"url\":\"" + url + "\",\"sha256\":\"" + sha +
									"\",\"tamano\":10}",
								base, &motivo);
	};
	COMPROBAR(manifiesto("a.exe")->url == QUrl(u"https://ejemplo.invalid/d/a.exe"_s));
	COMPROBAR(!manifiesto("http://ejemplo.invalid/a.exe") && !motivo.isEmpty());
	COMPROBAR(!manifiesto("a.exe", "dos") && !manifiesto(""));
}

// ---------------------------------------------------------------- actualizaciones

// Un par de claves que solo dura lo que la prueba.
struct Firmante {
	BCRYPT_ALG_HANDLE algoritmo = nullptr;
	BCRYPT_KEY_HANDLE llave = nullptr;
	QByteArray publica;

	Firmante()
	{
		BCryptOpenAlgorithmProvider(&algoritmo, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0);
		BCryptGenerateKeyPair(algoritmo, &llave, 256, 0);
		BCryptFinalizeKeyPair(llave, 0);
		QByteArray blob(sizeof(BCRYPT_ECCKEY_BLOB) + 64, 0);
		ULONG escritos = 0;
		BCryptExportKey(llave, nullptr, BCRYPT_ECCPUBLIC_BLOB, reinterpret_cast<PUCHAR>(blob.data()),
						ULONG(blob.size()), &escritos, 0);
		publica = blob.mid(sizeof(BCRYPT_ECCKEY_BLOB)).toBase64();
	}
	~Firmante()
	{
		BCryptDestroyKey(llave);
		BCryptCloseAlgorithmProvider(algoritmo, 0);
	}
	QByteArray firmar(const QByteArray &datos) const
	{
		QByteArray huella = QCryptographicHash::hash(datos, QCryptographicHash::Sha256), firma(64, 0);
		ULONG escritos = 0;
		BCryptSignHash(llave, nullptr, reinterpret_cast<PUCHAR>(huella.data()), ULONG(huella.size()),
					   reinterpret_cast<PUCHAR>(firma.data()), ULONG(firma.size()), &escritos, 0);
		return firma.toBase64();
	}
};

// El script que usará quien publique: crea las claves y firma, y el programa lo acepta.
void probarScriptDeFirma(const QString &base)
{
	const QString script = QString::fromUtf8(PROYECTO) + u"/scripts/firmar-actualizacion.ps1"_s;
	const QString privada = base + u"/claves/prueba.clave-privada"_s;
	const QString manifiesto = base + u"/claves/version.json"_s;
	QDir().mkpath(base + u"/claves"_s);
	escribir(manifiesto, "{\"version\":\"9.9.9\"}");
	const auto correr = [&script](const QStringList &mas, QByteArray *salida = nullptr) {
		QProcess p;
		p.start(u"powershell.exe"_s,
				QStringList{u"-NoProfile"_s, u"-NonInteractive"_s, u"-ExecutionPolicy"_s, u"Bypass"_s, u"-File"_s, script} +
					mas);
		if (!p.waitForFinished(30000))
			return false;
		if (salida)
			*salida = p.readAllStandardOutput();
		return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
	};
	// Dentro del proyecto no se deja crear la clave privada.
	COMPROBAR(!correr({u"-CrearClaves"_s, u"-ClavePrivada"_s, QString::fromUtf8(PROYECTO) + u"/no.clave-privada"_s}));
	COMPROBAR(!QFile::exists(QString::fromUtf8(PROYECTO) + u"/no.clave-privada"_s));
	QByteArray dicho;
	COMPROBAR(correr({u"-CrearClaves"_s, u"-ClavePrivada"_s, privada, u"-Firmar"_s, manifiesto}, &dicho));
	QByteArray publica;
	for (const QByteArray &linea : dicho.split('\n'))
		if (linea.startsWith("PUBLICA="))
			publica = linea.mid(8).trimmed();
	QFile datos(manifiesto), firma(manifiesto + u".firma"_s);
	COMPROBAR(datos.open(QIODevice::ReadOnly) && firma.open(QIODevice::ReadOnly));
	const QByteArray d = datos.readAll(), f = firma.readAll();
	COMPROBAR(firmaValida(d, f, publica));
	COMPROBAR(!firmaValida(d + " ", f, publica) && !firmaValida(d, f, {}) && !firmaValida(d, {}, publica));
}

// Un servidor de archivos mínimo, solo en 127.0.0.1.
struct Servidor {
	QTcpServer tcp;
	QHash<QByteArray, QByteArray> archivos;
	QByteArray cortar; // Este se corta a la mitad.
	int pedidos = 0;
	Firmante firmante;

	Servidor()
	{
		COMPROBAR(tcp.listen(QHostAddress::LocalHost));
		QObject::connect(&tcp, &QTcpServer::newConnection, &tcp, [this] {
			while (QTcpSocket *s = tcp.nextPendingConnection()) {
				QObject::connect(s, &QTcpSocket::readyRead, s, [this, s] {
					const QByteArray ruta = s->readAll().split(' ').value(1);
					++pedidos;
					if (!archivos.contains(ruta)) {
						s->write("HTTP/1.1 404 No\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
					} else {
						const QByteArray datos = archivos.value(ruta);
						s->write("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(datos.size()) +
								 "\r\nConnection: close\r\n\r\n");
						s->write(ruta == cortar ? datos.left(datos.size() / 2) : datos);
					}
					s->disconnectFromHost();
				});
				QObject::connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
			}
		});
	}
	QString direccion() const { return u"http://127.0.0.1:%1/version.json"_s.arg(tcp.serverPort()); }
	void publicar(const QString &version, const QByteArray &instalador, const QByteArray &servido = {})
	{
		archivos["/version.json"] =
			QJsonDocument(QJsonObject{{u"version"_s, version},
									  {u"url"_s, u"instalador.exe"_s},
									  {u"sha256"_s, QString::fromLatin1(QCryptographicHash::hash(
														instalador, QCryptographicHash::Sha256).toHex())},
									  {u"tamano"_s, instalador.size()}})
				.toJson();
		archivos["/version.json.firma"] = firmante.firmar(archivos["/version.json"]);
		archivos["/instalador.exe"] = servido.isEmpty() ? instalador : servido;
	}
};

void probarActualizaciones(const QString &base)
{
	using Estado = Actualizador::Estado;
	const QString carpeta = base + u"/datos"_s;
	Servidor servidor;
	const QByteArray nuevo(300000, 'N');
	bool ocupado = false;
	QStringList lanzados;

	Actualizador a(carpeta, u"1.0.0"_s);
	// El programa viene sin clave: no pide nada.
	COMPROBAR(a.clavePublica.isEmpty());
	a.ponerDireccion(servidor.direccion());
	a.buscar();
	esperar(100);
	COMPROBAR(a.estado() == Estado::Error && servidor.pedidos == 0 && !a.volverAAnterior().isEmpty());
	a.ponerDireccion({});
	a.clavePublica = servidor.firmante.publica;
	a.esperaMs = 1500;
	a.ocupado = [&] { return ocupado; };
	a.lanzar = [&](const QString &programa, const QStringList &args) {
		lanzados.append(programa);
		COMPROBAR(args.contains(u"/SILENT"_s));
		return true;
	};
	const auto termina = [&] {
		return llega([&] { return a.estado() != Estado::Buscando && a.estado() != Estado::Descargando; }, 5000);
	};
	const auto descargados = [&] { return QDir(a.carpetaInstaladores()).entryList({u"*.exe"_s}, QDir::Files); };

	// Sin dirección no se conecta a nada.
	a.buscar();
	a.ponerDireccion(u"http://ejemplo.invalid/version.json"_s);
	a.buscar();
	esperar(100);
	COMPROBAR(a.estado() == Estado::Error && servidor.pedidos == 0);
	a.ponerDireccion({});
	COMPROBAR(a.estado() == Estado::SinDireccion);
	a.ponerDireccion(servidor.direccion());

	// Más vieja o igual: no se ofrece.
	for (const char *v : {"0.9.0", "1.0.0"}) {
		servidor.publicar(QString::fromLatin1(v), nuevo);
		a.buscar();
		COMPROBAR(termina() && a.estado() == Estado::AlDia);
		a.descargar();
		COMPROBAR(a.estado() == Estado::AlDia && descargados().isEmpty());
	}

	servidor.publicar(u"1.1.0"_s, nuevo);
	a.buscar();
	COMPROBAR(termina() && a.estado() == Estado::Disponible);
	// Sin firma, con la de otra clave o con el manifiesto cambiado después: no se ofrece.
	const QByteArray buena = servidor.archivos.value("/version.json.firma");
	const Firmante otro;
	for (const QByteArray &firma : {QByteArray(), otro.firmar(servidor.archivos.value("/version.json")),
									servidor.firmante.firmar("otra cosa")}) {
		servidor.archivos["/version.json.firma"] = firma;
		a.buscar();
		COMPROBAR(termina() && a.estado() == Estado::Error && a.disponible().version.isEmpty());
		a.descargar();
		COMPROBAR(descargados().isEmpty());
	}
	servidor.archivos.remove("/version.json.firma");
	a.buscar();
	COMPROBAR(termina() && a.estado() == Estado::Error);
	servidor.archivos["/version.json.firma"] = buena;
	a.buscar();
	COMPROBAR(termina() && a.estado() == Estado::Disponible);
	// Nunca al aire o grabando.
	ocupado = true;
	const int antes = servidor.pedidos;
	a.descargar();
	a.buscar();
	esperar(100);
	COMPROBAR(servidor.pedidos == antes && descargados().isEmpty());
	ocupado = false;

	// Alterado: se borra.
	servidor.publicar(u"1.1.0"_s, nuevo, QByteArray(300000, 'X'));
	a.buscar();
	termina();
	a.descargar();
	COMPROBAR(termina() && a.estado() == Estado::Error && descargados().isEmpty() && a.pendiente().isEmpty());
	// Cortado.
	servidor.publicar(u"1.1.0"_s, nuevo);
	servidor.cortar = "/instalador.exe";
	a.buscar();
	termina();
	a.descargar();
	COMPROBAR(termina() && a.estado() == Estado::Error && descargados().isEmpty());
	servidor.cortar.clear();

	// La buena queda para instalar al cerrar.
	a.buscar();
	termina();
	a.descargar();
	COMPROBAR(termina() && a.estado() == Estado::Lista && a.pendiente() == u"1.1.0"_s);
	ocupado = true;
	COMPROBAR(!a.instalarPendiente() && lanzados.isEmpty());
	ocupado = false;
	COMPROBAR(a.instalarPendiente() && lanzados.size() == 1);
	// Si alguien cambia el archivo después de descargarlo, no se ejecuta.
	a.buscar();
	termina();
	a.descargar();
	termina();
	escribir(a.carpetaInstaladores() + u'/' + nombreDeInstalador(u"1.1.0"_s), "otra cosa");
	COMPROBAR(!a.instalarPendiente() && lanzados.size() == 1);

	// Volver a la anterior: el instalador que se quedó guardado.
	COMPROBAR(a.anterior().isEmpty() && !a.volverAAnterior().isEmpty());
	const QString viejo = a.carpetaInstaladores() + u'/' + nombreDeInstalador(u"0.9.0"_s);
	escribir(viejo, "el de antes");
	// Sin huella anotada no se ofrece; alterado, no se usa.
	COMPROBAR(a.anterior().isEmpty());
	escribir(viejo + u".sha256"_s, QCryptographicHash::hash("el de antes", QCryptographicHash::Sha256).toHex());
	escribir(viejo, "cambiado");
	COMPROBAR(a.anterior() == u"0.9.0"_s && !a.volverAAnterior().isEmpty() && a.pendiente().isEmpty());
	escribir(viejo, "el de antes");
	COMPROBAR(a.anterior() == u"0.9.0"_s && a.volverAAnterior().isEmpty() && a.pendiente() == u"0.9.0"_s);
	COMPROBAR(a.instalarPendiente() && lanzados.size() == 2 && lanzados.last().contains(u"0.9.0"_s));
}

// ---------------------------------------------------------------- asistente

void probarAsistente(Motor &motor, Programa &p)
{
	Ventana &v = *p.ventana;
	auto camarasPedidas = std::make_shared<int>(0);
	v.dialogos.abrirCamara = [camarasPedidas](const QString &id) -> obs_source_t * {
		++*camarasPedidas;
		if (id != u"prueba-a"_s)
			return nullptr;
		obs_data_t *datos = obs_data_create();
		obs_data_set_int(datos, "color", 0xFF2060A0);
		obs_data_set_int(datos, "width", 1280);
		obs_data_set_int(datos, "height", 720);
		obs_source_t *s = obs_source_create_private("color_source", "camara", datos);
		obs_data_release(datos);
		return s;
	};
	v.dialogos.abrirMicrofono = [](const QString &tipo, const QString &id) {
		obs_data_t *datos = obs_data_create();
		obs_data_set_string(datos, "device_id", id.toUtf8().constData());
		obs_source_t *s = obs_source_create_private(tipo.toUtf8().constData(), "mic", datos);
		obs_data_release(datos);
		return s;
	};
	v.dialogos.monitores = [] {
		return QList<MonitorDelPc>{{u"monitor-operador"_s, u"Operador"_s, true}, {u"monitor-sala"_s, u"Proyector"_s}};
	};

	COMPROBAR(*camarasPedidas == 0 && microfonosVivos == 0);
	v.asistenteSiPrimeraVez();
	Asistente *a = v.asistente();
	COMPROBAR(a != nullptr);
	if (!a)
		return;
	// Las cámaras se abren en su paso; la que no da, lo dice.
	COMPROBAR(*camarasPedidas == 2 && a->camarasAbiertas() == 1 && microfonosVivos == 0);
	COMPROBAR(llega([&] {
		for (QLabel *l : a->findChildren<QLabel *>(u"estadoCamara"_s))
			if (l->text() == u"Da imagen: 1280x720"_s)
				return true;
		return false;
	}));
	// La que no se pudo abrir lo dice, no se queda en «Abriendo…».
	COMPROBAR(llega([&] {
		return std::ranges::any_of(a->findChildren<QLabel *>(u"estadoCamara"_s),
								   [](QLabel *l) { return l->text().contains(u"otro programa"_s); });
	}));
	const auto marcas = a->findChildren<QCheckBox *>(u"usarCamara"_s);
	COMPROBAR(marcas.size() == 2);
	a->findChildren<QLineEdit *>(u"nombreCamara"_s).at(0)->setText(u"Cámara PTZ"_s);
	a->findChildren<QLineEdit *>(u"nombreCamara"_s).at(1)->setText(u"Webcam"_s);
	// Elegir su papel la marca.
	const auto elegir = [a](const QString &combo, const QString &clave) {
		auto *c = en<QComboBox>(a, combo);
		const int i = c->findData(clave);
		COMPROBAR(i > 0);
		c->setCurrentIndex(i);
		emit c->activated(i);
	};
	elegir(u"asistentePtz"_s, u"prueba-a"_s);
	elegir(u"asistenteGeneral"_s, u"prueba-b"_s);
	COMPROBAR(marcas.at(0)->isChecked() && marcas.at(1)->isChecked());
	// La búsqueda pregunta solo a la cámara inventada de este PC.
	CamaraFalsa falsa(CamaraFalsa::Modo::Udp);
	v.dialogos.direccionesCamara = [&falsa] {
		return QList<DestinoPtz>{{u"127.0.0.1"_s, falsa.puerto(), EnlacePtz::Udp}};
	};
	p.alDialogo([](QDialog *d) {
		auto *lista = en<QListWidget>(d, u"ptzEncontradas"_s);
		COMPROBAR(llega([lista] { return lista->count() == 1; }, 5000));
		en<QPushButton>(d, u"ptzUsar"_s)->click();
	});
	en<QPushButton>(a, u"asistenteBuscarPtz"_s)->click();
	esperar(100);
	COMPROBAR(en<QLineEdit>(a, u"asistentePtzIp"_s)->text() == u"127.0.0.1"_s);
	v.dialogos.direccionesCamara = [] { return QList<DestinoPtz>(); };
	for (const QSize &t : {QSize(1440, 900), QSize(1366, 768)}) {
		v.resize(t);
		foto(&v, qPrintable(u"asistente-camaras-%1"_s.arg(t.width())));
	}
	const auto siguiente = [&] {
		en<QPushButton>(a, u"siguientePaso"_s)->click();
		esperar(60);
	};
	siguiente();
	COMPROBAR(a->paso() == Asistente::Sala && a->camarasAbiertas() == 0 && microfonosVivos == 0);
	const auto monitores = a->findChildren<QRadioButton *>(u"monitorSala"_s);
	COMPROBAR(monitores.size() == 2 && !monitores.at(0)->isEnabled() && monitores.at(1)->isChecked());
	COMPROBAR(!a->findChild<QLabel *>(u"sinOtraPantalla"_s));
	siguiente();
	COMPROBAR(a->paso() == Asistente::Mesa && microfonosVivos == 0);
	auto *entradaMesa = en<QComboBox>(a, u"asistenteEntrada"_s);
	entradaMesa->setCurrentIndex(1);
	COMPROBAR(llega([&] { return en<QLabel>(a, u"llegaSonido"_s)->text().contains(u"Llega sonido"_s); }));
	COMPROBAR(microfonosVivos == 1);
	auto *salida = en<QComboBox>(a, u"asistenteSalida"_s);
	salida->setCurrentIndex(salida->findData(u"mesa-usb"_s));
	auto *fonos = en<QComboBox>(a, u"asistenteAudifonos"_s);
	fonos->setCurrentIndex(fonos->findData(u"mesa-usb"_s));
	COMPROBAR(en<QLabel>(a, u"acople"_s)->text().startsWith(u"No puede ser"_s));
	fonos->setCurrentIndex(fonos->findData(u"fonos-sim"_s));
	// El tono suena solo al pedirlo, y bajo.
	COMPROBAR(picoEnSalida == 0);
	en<QPushButton>(a, u"tono"_s)->click();
	COMPROBAR(llega([] { return picoEnSalida > 0.01f; }));
	esperar(1800);
	COMPROBAR(picoEnSalida < 0.05f);
	for (const QSize &t : {QSize(1440, 900), QSize(1366, 768)}) {
		v.resize(t);
		foto(&v, qPrintable(u"asistente-mesa-%1"_s.arg(t.width())));
	}
	siguiente();
	COMPROBAR(a->paso() == Asistente::YouTube && microfonosVivos == 0);
	en<QLineEdit>(a, u"asistenteClave"_s)->setText(u"clave-inventada-123"_s);
	siguiente();
	COMPROBAR(a->paso() == Asistente::Listo);
	const QString resumen = en<QLabel>(a, u"resumen"_s)->text();
	COMPROBAR(resumen.contains(u"Cámara PTZ"_s) && resumen.contains(u"Proyector"_s) &&
			  resumen.contains(u"Consola por USB"_s) && !resumen.contains(u"clave-inventada"_s));
	COMPROBAR(a->faltan().isEmpty());
	COMPROBAR(resumen.contains(u"La cámara PTZ será «Cámara PTZ»"_s) && resumen.contains(u"general será «Webcam»"_s));
	// Todavía no ha cambiado nada.
	COMPROBAR(p.proyecto().entradas().isEmpty() && v.clave().isEmpty() && v.configuracion().salidaMesa.isEmpty());
	for (const QSize &t : {QSize(1440, 900), QSize(1366, 768)}) {
		v.resize(t);
		foto(&v, qPrintable(u"asistente-listo-%1"_s.arg(t.width())));
	}
	en<QPushButton>(a, u"siguientePaso"_s)->click();
	COMPROBAR(llega([&] { return !v.asistente(); }));
	COMPROBAR(p.proyecto().entradas().size() == 3);
	const Entrada *webcam = p.entrada(u"Webcam"_s);
	COMPROBAR(webcam && p.proyecto().camaraGeneral() == webcam->id);
	COMPROBAR(v.configuracion().ptzIp == u"127.0.0.1"_s && v.configuracion().ptzPuerto == falsa.puerto());
	const Entrada *camara = p.entrada(u"Cámara PTZ"_s);
	COMPROBAR(camara && p.proyecto().camaraPtz() == camara->id);
	COMPROBAR(camara && camara->contenido.dato == u"prueba-a"_s && !camara->contenido.audio);
	const Entrada *mesa = p.proyecto().buscar(p.proyecto().mesa());
	COMPROBAR(mesa && mesa->contenido.dato.contains(u"no-existe"_s));
	COMPROBAR(v.configuracion().salidaMesa == u"mesa-usb"_s && v.configuracion().escucha == u"fonos-sim"_s);
	COMPROBAR(v.clave() == u"clave-inventada-123"_s);
	COMPROBAR(v.sala().monitorRecordado() == u"monitor-sala"_s);
	// Ya no vuelve solo, ni siquiera con un proyecto vacío.
	v.asistenteSiPrimeraVez();
	COMPROBAR(!v.asistente());

	// Repetido: lo que hay se enseña como está y nada se pisa sin decirlo.
	v.abrirAsistente();
	a = v.asistente();
	a->ir(Asistente::Listo);
	COMPROBAR(a->cambios().isEmpty());
	a->ir(Asistente::Mesa);
	auto *otra = en<QComboBox>(a, u"asistenteSalida"_s);
	otra->setCurrentIndex(0);
	a->ir(Asistente::Listo);
	COMPROBAR(a->cambios().size() == 1 && a->cambios().first().contains(u"antes: Consola por USB"_s));
	// Salir no cambia nada.
	en<QPushButton>(a, u"salirAsistente"_s)->click();
	COMPROBAR(llega([&] { return !v.asistente(); }));
	// La mesa ya es una entrada del proyecto: su micrófono sigue abierto, el del asistente no.
	COMPROBAR(v.configuracion().salidaMesa == u"mesa-usb"_s && microfonosVivos <= 1);
	// Omitir un paso lo deja fuera.
	v.abrirAsistente();
	a = v.asistente();
	a->ir(Asistente::Mesa);
	en<QComboBox>(a, u"asistenteSalida"_s)->setCurrentIndex(0);
	en<QPushButton>(a, u"omitirPaso"_s)->click();
	a->ir(Asistente::Listo);
	COMPROBAR(a->cambios().isEmpty());
	v.cerrarAsistente();
	Q_UNUSED(motor);
}

// ---------------------------------------------------------------- ambiente

void probarAmbiente(Motor &motor, Programa &p)
{
	Ventana &v = *p.ventana;
	Proyecto proyecto;
	Entrada mesa = nuevaEntrada(TipoContenido::EntradaAudio, u"Mesa"_s, u"mic-mesa"_s);
	Entrada ambiente = nuevaEntrada(TipoContenido::EntradaAudio, u"Ambiente"_s, u"mic-ambiente"_s);
	const QUuid idMesa = proyecto.agregar(mesa), id = proyecto.agregar(ambiente);
	proyecto.ponerMesa(idMesa);
	proyecto.ponerAmbiente(id);
	v.usarSinGuardar(proyecto, u"Ambiente"_s);
	Configuracion c = v.configuracion();
	AjustesAmbiente a;
	a.himnoDb = -6;
	a.subidaMs = 300;
	a.bajadaMs = 300;
	a.retrasoBajadaMs = 200;
	c.ambiente = a.aJson();
	COMPROBAR(v.aplicarConfiguracion(c, std::nullopt).isEmpty());
	const double alto = volumenDeAmbiente(-6);
	const auto vale = [&](double quiero) {
		return llega([&] { return std::abs(motor.volumenPuesto(id) - quiero) < 0.01; }, 2000);
	};
	COMPROBAR(vale(0));
	// Un versículo no lo sube.
	motor.ponerLetra({u"Texto inventado."_s, u"Cita 1:1"_s}, {SALA});
	esperar(500);
	COMPROBAR(motor.volumenPuesto(id) == 0 && !motor.himnoPuesto());
	motor.ponerLetra({u"Línea inventada."_s, u"Himno 7 · 1 de 2"_s, 7}, {SALA});
	COMPROBAR(motor.himnoPuesto() && vale(alto));
	// El proyecto no cambia ni se ensucia deshacer.
	COMPROBAR(p.proyecto().buscar(id)->contenido.volumen == 1.0);
	// El negro de la sala lo baja, igual que quitar el himno.
	v.sesion().ponerNegro(SALA, true);
	COMPROBAR(vale(0));
	v.sesion().ponerNegro(SALA, false);
	COMPROBAR(vale(alto));
	motor.quitarLetra();
	COMPROBAR(vale(0));

	// La mezcla nunca lo duplica: a la mesa no va, aunque se pida.
	Entrada editada = *p.proyecto().buscar(id);
	editada.contenido.recorrido = Recorrido::Mesa;
	v.cambiarDesdeAsistente([&](Proyecto &x) { x.actualizar(editada); });

	// Si el operador mueve el volumen, manda él hasta el siguiente himno.
	motor.ponerLetra({u"Línea."_s, u"Himno 7"_s, 7}, {SALA});
	vale(alto);
	auto *tira = [&]() -> QFrame * {
		for (QFrame *f : v.findChildren<QFrame *>(u"tira"_s))
			if (f->property("entrada").toString() == id.toString())
				return f;
		return nullptr;
	}();
	COMPROBAR(tira != nullptr);
	auto *boton = en<QPushButton>(tira, u"modoAmbiente"_s);
	auto *barra = en<QSlider>(tira, u"volumen"_s);
	COMPROBAR(boton->text() == u"Auto"_s);
	barra->setValue(300);
	const double suyo = p.proyecto().buscar(id)->contenido.volumen;
	COMPROBAR(suyo < 0.99 && vale(suyo) && !motor.volumenAutomatico(id));
	// Otra estrofa del mismo himno no le quita el mando.
	motor.ponerLetra({u"Otra línea."_s, u"Himno 7"_s, 7}, {SALA});
	esperar(400);
	COMPROBAR(std::abs(motor.volumenPuesto(id) - suyo) < 0.01);
	motor.ponerLetra({u"Línea."_s, u"Himno 8"_s, 8}, {SALA});
	COMPROBAR(vale(alto));
	// A mano: apagado, encendido y otra vez automático.
	boton->click();
	COMPROBAR(motor.modoAmbiente() == Ambiente::Modo::Encendido && llega([&] { return boton->text() == u"Encendido"_s; }));
	motor.quitarLetra();
	esperar(700);
	COMPROBAR(vale(alto));
	boton->click();
	COMPROBAR(vale(0) && motor.modoAmbiente() == Ambiente::Modo::Apagado);
	boton->click();

	// Si es el mismo aparato que la mesa, se calla y se avisa.
	v.cambiarDesdeAsistente([&](Proyecto &x) {
		Entrada e = *x.buscar(id);
		e.contenido.dato = u"mic-mesa"_s;
		x.actualizar(e);
	});
	motor.ponerLetra({u"Línea."_s, u"Himno 9"_s, 9}, {SALA});
	esperar(400);
	COMPROBAR(motor.ambienteDuplicado() && motor.volumenPuesto(id) == 0);
	v.vigilar();
	COMPROBAR(std::ranges::any_of(v.alertas(), [](const QString &t) { return t.contains(u"ambiente"_s); }));
	motor.quitarLetra();

	// Al marcarlo deja de estar silenciado, pero con el volumen a cero.
	Proyecto otro;
	Entrada callada = nuevaEntrada(TipoContenido::EntradaAudio, u"Sala"_s, u"mic-ambiente"_s);
	callada.contenido.audio = false;
	const QUuid marcada = otro.agregar(callada);
	otro.marcarAmbiente(marcada);
	COMPROBAR(otro.buscar(marcada)->contenido.audio && otro.buscar(marcada)->contenido.volumen == 0);

	// Se guarda con el proyecto.
	const QString ruta = p.configuracion + u"/ambiente.json"_s;
	COMPROBAR(Almacen::guardar(p.proyecto(), ruta).correcto);
	COMPROBAR(Almacen::cargar(ruta).proyecto.ambiente() == id);
}

// ---------------------------------------------------------------- MIDI

void probarMidi(Motor &motor, Programa &p)
{
	Ventana &v = *p.ventana;
	v.iniciarMidi(std::make_unique<MidiFalso>(), 30);
	COMPROBAR(v.aparatosMidi().isEmpty());
	teclado.enchufar(u"Botonera inventada"_s);
	COMPROBAR(llega([&] { return v.aparatosMidi() == QStringList{u"Botonera inventada"_s}; }));
	teclado.desenchufar(u"Botonera inventada"_s);
	COMPROBAR(llega([&] { return v.aparatosMidi().isEmpty() && !teclado.abierto(u"Botonera inventada"_s); }));
	teclado.enchufar(u"Botonera inventada"_s);
	COMPROBAR(llega([&] { return v.aparatosMidi().size() == 1; }));

	Proyecto proyecto;
	const QUuid fondo = proyecto.agregar(entrada(u"Uno"_s, TipoContenido::Color));
	const QUuid mesa = proyecto.agregar(nuevaEntrada(TipoContenido::EntradaAudio, u"Mesa"_s, u"mic-mesa"_s));
	proyecto.ponerMesa(mesa);
	v.usarSinGuardar(proyecto, u"Midi"_s);

	// «Aprender» en Configuración: la siguiente tecla queda asignada.
	v.abrirConfiguracion(u"midi"_s);
	auto *pantalla = en<QWidget>(&v, u"pagina_midi"_s);
	const auto aprender = [&](const QString &accion) {
		en<QPushButton>(en<QWidget>(pantalla, u"midi_"_s + accion), u"aprender"_s)->click();
	};
	aprender(u"lanzar:1"_s);
	teclado.tocar(0x80, 60, 0); // Soltar no enseña.
	teclado.tocar(0x90, 60, 100);
	// Un volumen no admite una tecla.
	aprender(u"volumen:mesa"_s);
	teclado.tocar(0x90, 61, 100);
	aprender(u"volumen:mesa"_s);
	teclado.tocar(0xB0, 7, 10);
	aprender(u"silencio:general"_s);
	teclado.tocar(0x90, 62, 100);
	for (const QSize &t : {QSize(1440, 900), QSize(1366, 768)}) {
		v.resize(t);
		foto(&v, qPrintable(u"configuracion-midi-%1"_s.arg(t.width())));
	}
	// En Configuración no actúa.
	teclado.tocar(0x90, 62, 100);
	COMPROBAR(!p.proyecto().generalSilenciado());
	auto *aplicar = v.findChild<QPushButton *>(u"aplicar"_s);
	COMPROBAR(aplicar != nullptr);
	aplicar->click();
	COMPROBAR(v.configuracion().midi.size() == 3);
	v.cerrarConfiguracion();
	esperar(100);

	teclado.tocar(0x90, 60, 100);
	COMPROBAR(v.sesion().alAire(YT) == fondo);
	teclado.tocar(0x90, 62, 100);
	COMPROBAR(p.proyecto().generalSilenciado());
	teclado.tocar(0x80, 62, 0);
	COMPROBAR(p.proyecto().generalSilenciado());
	// El control deslizante: se oye al momento y entra en la bóveda al parar.
	teclado.tocar(0xB0, 7, 100);
	teclado.tocar(0xB0, 7, 64);
	COMPROBAR(p.proyecto().buscar(mesa)->contenido.volumen == 1.0);
	COMPROBAR(llega([&] { return std::abs(p.proyecto().buscar(mesa)->contenido.volumen - 64 / 127.0) < 0.001; }));
	p.deshacer();
	COMPROBAR(p.proyecto().buscar(mesa)->contenido.volumen == 1.0);
	Q_UNUSED(motor);
}

// ---------------------------------------------------------------- vista de entradas

void probarVista(Motor &motor, Programa &p, const QString &base)
{
	Ventana &v = *p.ventana;
	Proyecto proyecto;
	QList<QUuid> ids;
	const QString foto1 = pintar(base + u"/foto.png"_s, verde);
	const QString pelicula = base + u"/vista.mp4"_s;
	COMPROBAR(hecho(QString::fromUtf8(FFMPEG),
					{u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s, u"testsrc2=s=1280x720:r=30:d=20"_s,
					 u"-pix_fmt"_s, u"yuv420p"_s, pelicula}));
	// Dieciséis: cuatro videos, ocho imágenes y cuatro textos.
	for (int i = 0; i < 16; ++i) {
		const TipoContenido t = i % 4 == 1   ? TipoContenido::Video
								: i % 4 == 3 ? TipoContenido::Texto
											 : TipoContenido::Imagen;
		const QString dato = t == TipoContenido::Video ? pelicula
							 : t == TipoContenido::Texto ? u"Texto inventado"_s
														 : foto1;
		Entrada e = entrada(u"Entrada %1"_s.arg(i + 1), t, dato);
		e.contenido.audio = false;
		e.contenido.repetir = true;
		ids.append(proyecto.agregar(e));
	}
	v.usarSinGuardar(proyecto, u"Vista"_s);
	v.resize(1440, 900);
	v.sesion().lanzar(ids[1], {YT});
	v.sesion().lanzar(ids[2], {SALA});
	v.sesion().ponerEnPrevio(ids[3]);
	esperar(1200);

	// Lo que cuesta un cuadro del programa sin la vista.
	const auto cuadroMs = [] { return obs_get_average_frame_time_ns() / 1e6; };
	const double sin = cuadroMs();
	const uint32_t atrasadosAntes = obs_get_lagged_frames();
	en<QPushButton>(&v, u"verTodo"_s)->click();
	VistaEntradas *vista = v.vista();
	COMPROBAR(vista != nullptr);
	if (!vista)
		return;
	esperar(500);
	vista->medir(true);
	esperar(2500);
	const double con = cuadroMs();
	std::printf("vista con 16 entradas: dibujo %.2f ms de procesador y %.2f ms de gráfica por cuadro (%d cuadros); "
				"cuadro completo %.2f ms sin vista y %.2f con ella; atrasados %u\n",
				vista->msDeDibujo(), vista->msDeGrafica(), vista->cuadrosDibujados(), sin, con,
				obs_get_lagged_frames() - atrasadosAntes);
	// Cuántos se presentan lo decide Windows (libobs se salta los que la pantalla no pide, y
	// en el escritorio aparte varía); para medir el coste bastan unos pocos.
	COMPROBAR(vista->cuadrosDibujados() > 3 && vista->msDeDibujo() < 10 && vista->msDeGrafica() < 10);
	vista->medir(false);

	COMPROBAR(vista->visibles() == ids.mid(0, 8));
	const QColor naranja(0xff, 0x9a, 0x1f), verdeAire(0x21, 0x7a, 0x4b), azulSala(0x6c, 0xb2, 0xf0);
	COMPROBAR(vista->colorDe(3 + 1) == verdeAire && vista->colorDe(3 + 2) == azulSala &&
			  vista->colorDe(3 + 3) == naranja);
	for (const QSize &t : {QSize(1440, 900), QSize(1366, 768)}) {
		v.resize(t);
		foto(&v, qPrintable(u"vista-entradas-%1"_s.arg(t.width())));
	}

	// Un clic pone en previo; doble clic lanza.
	const auto raton = [&](int recuadro, QEvent::Type tipo) {
		QWidget *w = vista->superficie();
		const QPointF punto = vista->centroDe(recuadro);
		QMouseEvent e(tipo, punto, w->mapToGlobal(punto), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
		QApplication::sendEvent(w, &e);
	};
	raton(3 + 4, QEvent::MouseButtonPress);
	COMPROBAR(v.sesion().previo() == ids[3]);
	COMPROBAR(llega([&] { return v.sesion().previo() == ids[4]; }, 2000));
	raton(3 + 5, QEvent::MouseButtonPress);
	raton(3 + 5, QEvent::MouseButtonDblClick);
	esperar(QApplication::doubleClickInterval() + 80);
	COMPROBAR(v.sesion().alAire(YT) == ids[5]);
	// Los atajos siguen valiendo con la vista delante.
	v.sesion().ponerEnPrevio(ids[6]);
	QKeyEvent espacio(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier);
	QApplication::sendEvent(vista, &espacio);
	COMPROBAR(llega([&] { return v.sesion().alAire(YT) == ids[6]; }));

	auto *paginar = en<QPushButton>(vista, u"paginar"_s);
	COMPROBAR(paginar->text() == u"9 a 16"_s);
	paginar->click();
	COMPROBAR(vista->visibles() == ids.mid(8, 8) && paginar->text() == u"1 a 8"_s);
	vista->ponerSoloCamaras(true);
	COMPROBAR(vista->visibles().isEmpty());
	en<QPushButton>(vista, u"cerrarVista"_s)->click();
	COMPROBAR(llega([&] { return !v.vista(); }));

	// A pantalla completa, en una que no sea la de la sala. En este escritorio aparte
	// solo existe la pantalla principal.
	const QScreen *real = QGuiApplication::primaryScreen();
	const QString id = SalidaSala::identificador(real);
	v.dialogos.monitores = [id] { return QList<MonitorDelPc>{{id, u"Única"_s, true}}; };
	v.sala().recordar(id);
	COMPROBAR(v.monitoresParaVista().isEmpty());
	v.abrirVista(id);
	COMPROBAR(!v.vista());
	v.sala().recordar(u"monitor-sala"_s);
	v.abrirVista(id);
	COMPROBAR(v.vista() && v.vista()->isWindow() && v.vista()->isFullScreen());
	if (v.vista()) {
		foto(v.vista(), "vista-pantalla-completa");
		QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
		QApplication::sendEvent(v.vista(), &escape);
	}
	COMPROBAR(llega([&] { return !v.vista(); }));
	Q_UNUSED(motor);
}

// Las otras pantallas nuevas, para mirarlas.
void retratar(Programa &p)
{
	if (qEnvironmentVariable("CAPTURAS").isEmpty())
		return;
	Ventana &v = *p.ventana;
	Proyecto proyecto;
	const QUuid id = proyecto.agregar(nuevaEntrada(TipoContenido::EntradaAudio, u"Ambiente"_s, u"mic-ambiente"_s));
	proyecto.ponerAmbiente(id);
	v.usarSinGuardar(proyecto, u"Capturas"_s);
	for (const QSize &t : {QSize(1440, 900), QSize(1366, 768)}) {
		v.resize(t);
		foto(&v, qPrintable(u"principal-%1"_s.arg(t.width())));
		for (const char *seccion : {"audio", "actualizaciones", "general"}) {
			v.abrirConfiguracion(QString::fromLatin1(seccion));
			if (seccion == std::string_view("audio"))
				if (auto *area = qobject_cast<QScrollArea *>(
						en<QWidget>(&v, u"pagina_audio"_s)->parentWidget()->parentWidget()->parentWidget()))
					area->verticalScrollBar()->setValue(area->verticalScrollBar()->maximum());
			foto(&v, qPrintable(u"configuracion-%1-%2"_s.arg(QString::fromLatin1(seccion)).arg(t.width())));
			v.cerrarConfiguracion();
		}
	}
}

} // namespace

int main(int argc, char *argv[])
{
	if (enEscritorioVisible()) {
		std::fputs("Abre ventanas: ejecútala con lanzador.exe.\n", stderr);
		return 3;
	}
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	QApplication aplicacion(argc, argv);
	aplicacion.setQuitOnLastWindowClosed(false);
	SinFoco sinFoco;
	aplicacion.installEventFilter(&sinFoco);
	aplicacion.setStyle(u"Fusion"_s);
	aplicacion.setPalette(Estilo::paleta());
	aplicacion.setStyleSheet(Estilo::hoja());
	if (argc > 1)
		qputenv("CAPTURAS", QString::fromLocal8Bit(argv[1]).toUtf8());

	std::thread([] {
		std::this_thread::sleep_for(std::chrono::seconds(150));
		std::printf("La prueba no termina; la última comprobación fue la de la línea %d\n", ultimaLinea.load());
		std::_Exit(4);
	}).detach();

	probarCuentas();
	QTemporaryDir temporal;
	const QString base = temporal.path();
	probarActualizaciones(base);
	probarScriptDeFirma(base);

	QString motivo;
	OpcionesMotor opciones{base + u"/motor"_s, false};
	opciones.crearAparato = [] { return std::make_unique<AparatoFalso>(); };
	opciones.idRealDeSalida = [](const QString &id) { return id; };
	opciones.tipoEntrada = u"prueba_microfono"_s;
	opciones.entradasPresentes = [] { return QStringList{u"mic-mesa"_s, u"mic-ambiente"_s}; };
	std::unique_ptr<Motor> motor = Motor::iniciar(opciones, &motivo);
	if (!motor) {
		std::printf("No arranca el motor: %s\n", qPrintable(motivo));
		return 1;
	}
	registrarMicrofono();
	{
		Programa p(*motor, base + u"/configuracion"_s);
		probarAsistente(*motor, p);
		probarAmbiente(*motor, p);
		probarMidi(*motor, p);
		probarVista(*motor, p, base);
		retratar(p);
	}
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
