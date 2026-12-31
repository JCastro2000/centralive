// El audio con números: el mezclador, a dónde va cada cosa, la vigilancia de la mesa y
// las entradas y salidas suaves. No se abre ningún micrófono ni ninguna salida de verdad:
// la entrada de la mesa es una fuente inventada y las salidas, unas que solo anotan.

#include "tipos_comun.h"

#include "mezclador.h"
#include "sonido.h"

#include <util/platform.h>

#include <QBoxLayout>
#include <QMutex>
#include <QSet>
#include <QTimer>

#include <cmath>
#include <deque>
#include <thread>

namespace {

constexpr double PI = 3.14159265358979;
const QString ENTRADA = u"mesa-sim"_s;  // El dispositivo de entrada de la consola.
const QString HACIA = u"mesa-usb"_s;    // La salida hacia la consola.
const QString FONOS = u"fonos-sim"_s;

// ---------------------------------------------------------------- lo simulado

enum class Modo { Tono, Ruido, CasiNada, Ceros, Muda };

struct Aparatos {
	QMutex mutex;
	QSet<QString> presentes{ENTRADA, HACIA, FONOS};
	Modo modo = Modo::Tono;
	int creadas = 0; // Cuántas veces se ha abierto la entrada.
	QHash<QString, std::deque<float>> salidas; // Lo que llegó a cada una (izquierda, derecha…).
	QStringList abiertas;                      // Todos los intentos de abrir una salida.
	QString predeterminado = u"fonos-sim"_s;   // La salida predeterminada de Windows.
	std::atomic<int> abrirMs = 0, cerrarMs = 0; // Un controlador lento.

	void poner(Modo m)
	{
		QMutexLocker b(&mutex);
		modo = m;
	}
	void presente(const QString &id, bool si)
	{
		QMutexLocker b(&mutex);
		if (si)
			presentes.insert(id);
		else
			presentes.remove(id);
	}
	bool hay(const QString &id)
	{
		QMutexLocker b(&mutex);
		return presentes.contains(id);
	}
} aparatos;

// La entrada de la consola: 1000 Hz, ruido de fondo, ceros o nada.
struct Falsa {
	obs_source_t *source;
	QString dispositivo;
	std::atomic<bool> parar = false;
	std::thread hilo;

	void correr()
	{
		float izquierda[480], derecha[480];
		uint64_t n = 0, cuando = os_gettime_ns();
		uint32_t semilla = 1;
		while (!parar) {
			Modo modo;
			bool enchufada;
			{
				QMutexLocker b(&aparatos.mutex);
				modo = aparatos.modo;
				enchufada = aparatos.presentes.contains(dispositivo);
			}
			for (int i = 0; i < 480; ++i, ++n) {
				semilla = semilla * 1103515245u + 12345u;
				const float azar = float(int32_t(semilla)) / float(INT32_MAX);
				float v = 0;
				if (modo == Modo::Tono)
					v = 0.2f * float(std::sin(2 * PI * 1000 * double(n) / 48000));
				else if (modo == Modo::Ruido)
					v = 0.001f * azar; // Unos -60 dB: una sala en silencio.
				else if (modo == Modo::CasiNada)
					v = 0.00002f * azar; // Unos -94 dB.
				izquierda[i] = derecha[i] = v;
			}
			if (modo != Modo::Muda && enchufada) {
				obs_source_audio audio = {};
				audio.data[0] = reinterpret_cast<const uint8_t *>(izquierda);
				audio.data[1] = reinterpret_cast<const uint8_t *>(derecha);
				audio.frames = 480;
				audio.speakers = SPEAKERS_STEREO;
				audio.format = AUDIO_FORMAT_FLOAT_PLANAR;
				audio.samples_per_sec = 48000;
				audio.timestamp = cuando;
				obs_source_output_audio(source, &audio);
			}
			cuando += 10000000;
			os_sleepto_ns(cuando);
		}
	}
};

void registrarFalsa()
{
	static obs_source_info info = {};
	info.id = "prueba_entrada";
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_AUDIO;
	info.get_name = [](void *) { return "Entrada de prueba"; };
	info.create = [](obs_data_t *ajustes, obs_source_t *source) -> void * {
		auto *falsa = new Falsa{source, QString::fromUtf8(obs_data_get_string(ajustes, "device_id"))};
		{
			QMutexLocker b(&aparatos.mutex);
			++aparatos.creadas;
		}
		falsa->hilo = std::thread([falsa] { falsa->correr(); });
		return falsa;
	};
	info.destroy = [](void *datos) {
		auto *falsa = static_cast<Falsa *>(datos);
		falsa->parar = true;
		falsa->hilo.join();
		delete falsa;
	};
	obs_register_source(&info);
}

// Un aparato de salida que solo anota lo que le llega.
struct AparatoFalso : Aparato {
	QString id;
	uint64_t cuando = 0;

	~AparatoFalso() override { std::this_thread::sleep_for(std::chrono::milliseconds(aparatos.cerrarMs)); }
	bool abrir(const QString &pedido) override
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(aparatos.abrirMs));
		QMutexLocker b(&aparatos.mutex);
		id = pedido;
		aparatos.abiertas.append(id);
		cuando = os_gettime_ns();
		return aparatos.presentes.contains(id);
	}
	bool vuelta(const Rellenar &rellenar) override
	{
		float bufer[960];
		rellenar(bufer, 480);
		{
			QMutexLocker b(&aparatos.mutex);
			if (!aparatos.presentes.contains(id))
				return false;
			auto &cola = aparatos.salidas[id];
			cola.insert(cola.end(), bufer, bufer + 960);
			while (cola.size() > 48000 * 2 * 4)
				cola.pop_front();
		}
		cuando += 10000000;
		os_sleepto_ns(cuando);
		return true;
	}
};

// ---------------------------------------------------------------- medir

// Las muestras de un canal.
using Canal = std::vector<float>;

double amplitud(const Canal &m, double frecuencia)
{
	if (m.empty())
		return 0;
	const double k = 2.0 * std::cos(2.0 * PI * frecuencia / 48000.0);
	double s1 = 0, s2 = 0;
	for (const float v : m) {
		const double s = v + k * s1 - s2;
		s2 = s1;
		s1 = s;
	}
	return 2.0 * std::sqrt(std::max(0.0, s1 * s1 + s2 * s2 - k * s1 * s2)) / double(m.size());
}

// El mayor salto entre una muestra y la siguiente: un chasquido es un salto.
double salto(const Canal &m)
{
	double mayor = 0;
	for (size_t i = 1; i < m.size(); ++i)
		mayor = std::max(mayor, double(std::abs(m[i] - m[i - 1])));
	return mayor;
}

// Dónde está el mayor salto y qué hay alrededor: un corte en seco sigue en silencio; un
// hueco de la fuente vuelve a sonar.
void contarSalto(const Canal &m)
{
	size_t donde = 1;
	for (size_t i = 1; i < m.size(); ++i)
		if (std::abs(m[i] - m[i - 1]) > std::abs(m[donde] - m[donde - 1]))
			donde = i;
	size_t callado = donde, ultimo = 0;
	while (callado < m.size() && std::abs(m[callado]) < 0.001f)
		++callado;
	for (size_t i = 0; i < m.size(); ++i)
		if (std::abs(m[i]) > 0.01f)
			ultimo = i;
	std::printf("  salto a los %d ms (muestra %zu, %zu dentro del bloque); después %zu muestras en silencio; "
				"suena hasta los %d ms\n  alrededor:",
				int(donde / 48), donde, donde % 1024, callado - donde, int(ultimo / 48));
	for (size_t i = donde >= 4 ? donde - 4 : 0; i < std::min(m.size(), donde + 4); ++i)
		std::printf(" %.4f", m[i]);
	std::printf("\n");
}

// La mezcla que va a YouTube y a la grabación, los dos canales.
struct Mezcla {
	QMutex mutex;
	std::deque<float> canal[2];
	quint64 total = 0;
	// Para detener una vez el hilo de audio, como cuando el PC va cargado.
	std::atomic<int> retraso = 0;

	static void recibir(void *param, size_t, struct audio_data *datos)
	{
		auto *m = static_cast<Mezcla *>(param);
		QMutexLocker b(&m->mutex);
		for (int c = 0; c < 2; ++c) {
			const float *d = reinterpret_cast<const float *>(datos->data[c]);
			m->canal[c].insert(m->canal[c].end(), d, d + datos->frames);
			while (m->canal[c].size() > 48000 * 6)
				m->canal[c].pop_front();
		}
		m->total += datos->frames;
		b.unlock();
		if (const int ms = m->retraso.exchange(0))
			os_sleep_ms(uint32_t(ms));
	}
	Canal ultimo(int ms, int c = 0)
	{
		QMutexLocker b(&mutex);
		const size_t n = std::min(canal[c].size(), size_t(ms) * 48);
		return Canal(canal[c].end() - ptrdiff_t(n), canal[c].end());
	}
	quint64 ahora()
	{
		QMutexLocker b(&mutex);
		return total;
	}
	Canal desde(quint64 marca, int c = 0)
	{
		QMutexLocker b(&mutex);
		const size_t n = std::min<size_t>(canal[c].size(), size_t(total - marca));
		return Canal(canal[c].end() - ptrdiff_t(n), canal[c].end());
	}
	double tono(double hz, int c = 0) { return amplitud(ultimo(250, c), hz); }
} mezcla;

Canal salida(const QString &id, int ms, int c = 0)
{
	QMutexLocker b(&aparatos.mutex);
	const std::deque<float> &cola = aparatos.salidas[id];
	const size_t n = std::min(cola.size() / 2, size_t(ms) * 48);
	Canal canal;
	canal.reserve(n);
	for (size_t i = cola.size() / 2 - n; i < cola.size() / 2; ++i)
		canal.push_back(cola[i * 2 + size_t(c)]);
	return canal;
}
double enSalida(const QString &id, double hz, int c = 0) { return amplitud(salida(id, 250, c), hz); }

double db(double a) { return 20 * std::log10(std::max(a, 1e-6)); }

// ---------------------------------------------------------------- manejar la ventana

QFrame *tira(Programa &p, const QUuid &id)
{
	for (QFrame *f : p.ventana->findChildren<QFrame *>(u"tira"_s))
		if (f->property("entrada").toString() == id.toString() && f->isVisibleTo(p.ventana.get()))
			return f;
	std::printf("No hay tira\n");
	std::_Exit(1);
}
template<class T> T *en(QWidget *w, const char *nombre)
{
	T *t = w->findChild<T *>(QString::fromLatin1(nombre));
	if (!t) {
		std::printf("No hay «%s»\n", nombre);
		std::_Exit(1);
	}
	return t;
}

// Abre el menú de la tira, hace «con» y lo cierra.
void menuTira(Programa &p, const QUuid &id, const std::function<void(QMenu *)> &con)
{
	en<QPushButton>(tira(p, id), "menuDeTira")->click();
	QMenu *m = nullptr;
	for (QMenu *x : p.ventana->findChildren<QMenu *>(u"menuTira"_s))
		if (x->isVisible())
			m = x;
	COMPROBAR(m != nullptr);
	if (!m)
		return;
	con(m);
	m->close();
	esperar(150);
}
void elegirEnMenu(Programa &p, QMenu *m, const QString &texto) { p.accion(m, texto)->trigger(); }

void va(Programa &p, const QUuid &id, const QString &destino)
{
	menuTira(p, id, [&](QMenu *m) { elegirEnMenu(p, m, destino); });
}

bool hayAlerta(Programa &p, const QString &titulo)
{
	p.ventana->vigilar();
	return p.ventana->alertas().contains(titulo);
}

const Contenido &contenido(Programa &p, const QUuid &id) { return p.proyecto().buscar(id)->contenido; }

struct Ids {
	QUuid tono, izquierda, himno, consola, destello, camara;
};

void lanzarId(Programa &p, const QUuid &id) { p.ventana->sesion().lanzar(id, {YT}); }
void quitarTodo(Programa &p, const Ids &ids)
{
	p.ventana->sesion().vaciar(YT);
	p.ventana->sesion().detenerAudio(ids.himno);
	esperar(900);
}

// ---------------------------------------------------------------- mezclador

void probarMezclador(Motor &motor, Programa &p, const Ids &ids)
{
	std::printf("== mezclador\n");
	lanzarId(p, ids.tono);
	COMPROBAR(llega([&] { return mezcla.tono(440) > 0.2; }));
	esperar(600);
	const double lleno = mezcla.tono(440);
	COMPROBAR(std::abs(lleno - 0.25) < 0.02);

	// El medidor dice lo que suena.
	QFrame *t = tira(p, ids.tono);
	auto *medidor = static_cast<Medidor *>(en<QWidget>(t, "medidor"));
	COMPROBAR(llega([&] { return std::abs(medidor->db() - db(lleno)) < 1.5; }));
	std::printf("video: %.3f en la mezcla (%.1f dB), medidor %.1f dB\n", lleno, db(lleno), medidor->db());
	foto(p.ventana.get(), "mezclador");

	// Arrastrar: se oye mientras, y queda un solo paso para deshacer.
	auto *barra = en<QSlider>(t, "volumen");
	barra->setSliderDown(true);
	for (int v = 590; v >= 540; v -= 10)
		barra->setValue(v);
	COMPROBAR(llega([&] { return std::abs(db(mezcla.tono(440)) - db(lleno) + 6) < 0.5; }));
	COMPROBAR(contenido(p, ids.tono).volumen == 1.0);
	barra->setSliderDown(false);
	esperar(100);
	const double puesto = contenido(p, ids.tono).volumen;
	COMPROBAR(std::abs(db(puesto) + 6) < 0.1);
	esperar(600);
	std::printf("volumen a -6 dB: la mezcla baja %.1f dB\n", db(lleno) - db(mezcla.tono(440)));
	p.deshacer();
	COMPROBAR(contenido(p, ids.tono).volumen == 1.0);
	COMPROBAR(llega([&] { return std::abs(mezcla.tono(440) - lleno) < 0.02; }));

	// Silencio, con deshacer.
	en<QPushButton>(tira(p, ids.tono), "silencio")->click();
	COMPROBAR(!contenido(p, ids.tono).audio);
	COMPROBAR(llega([&] { return mezcla.tono(440) < 0.002; }));
	p.deshacer();
	COMPROBAR(llega([&] { return mezcla.tono(440) > 0.2; }));

	// La tira de la transmisión.
	en<QSlider>(tira(p, QUuid()), "volumen")->setValue(480); // -12 dB
	COMPROBAR(llega([&] { return std::abs(db(mezcla.tono(440)) - db(lleno) + 12) < 0.6; }));
	std::printf("transmisión a -12 dB: baja %.1f dB\n", db(lleno) - db(mezcla.tono(440)));
	p.deshacer();
	en<QPushButton>(tira(p, QUuid()), "silencio")->click();
	COMPROBAR(llega([&] { return mezcla.tono(440) < 0.002; }));
	p.deshacer();
	COMPROBAR(llega([&] { return mezcla.tono(440) > 0.2; }));

	// Audífonos: solo se oye en ellos lo pedido, sin cambiar la transmisión.
	esperar(600);
	const double antes = mezcla.tono(440);
	en<QPushButton>(tira(p, ids.tono), "audifonos")->click();
	COMPROBAR(llega([&] { return enSalida(FONOS, 440) > 0.2; }));
	COMPROBAR(enSalida(HACIA, 440) < 0.002);
	COMPROBAR(std::abs(mezcla.tono(440) - antes) < 0.01);
	en<QPushButton>(tira(p, ids.tono), "audifonos")->click();
	COMPROBAR(llega([&] { return enSalida(FONOS, 440) < 0.002; }));
	quitarTodo(p, ids);

	// Balance y mono, con un archivo que solo trae el canal izquierdo.
	lanzarId(p, ids.izquierda);
	COMPROBAR(llega([&] { return mezcla.tono(550, 0) > 0.2; }));
	esperar(300);
	std::printf("solo izquierda: %.3f / %.3f\n", mezcla.tono(550, 0), mezcla.tono(550, 1));
	COMPROBAR(mezcla.tono(550, 1) < 0.002);
	menuTira(p, ids.izquierda, [&](QMenu *m) { elegirEnMenu(p, m, u"Mono"_s); });
	COMPROBAR(contenido(p, ids.izquierda).mono);
	COMPROBAR(llega([&] { return mezcla.tono(550, 1) > 0.1; }));
	esperar(400);
	std::printf("en mono: %.3f / %.3f\n", mezcla.tono(550, 0), mezcla.tono(550, 1));
	COMPROBAR(std::abs(mezcla.tono(550, 0) - mezcla.tono(550, 1)) < 0.005);
	COMPROBAR(std::abs(mezcla.tono(550, 0) - 0.125) < 0.02);
	p.deshacer();
	COMPROBAR(!contenido(p, ids.izquierda).mono);
	quitarTodo(p, ids);
	lanzarId(p, ids.tono);
	COMPROBAR(llega([&] { return mezcla.tono(440, 0) > 0.2; }));
	menuTira(p, ids.tono, [&](QMenu *m) { en<QSlider>(m, "balance")->setValue(0); });
	COMPROBAR(llega([&] { return mezcla.tono(440, 1) < 0.002 && mezcla.tono(440, 0) > 0.2; }));
	std::printf("balance a la izquierda: %.3f / %.3f\n", mezcla.tono(440, 0), mezcla.tono(440, 1));
	p.deshacer();
	COMPROBAR(contenido(p, ids.tono).balance == 0.5);
	COMPROBAR(llega([&] { return mezcla.tono(440, 1) > 0.2; }));
	quitarTodo(p, ids);

	// Saturación: el aviso queda unos segundos.
	motor.nivelGeneral();
	COMPROBAR(!motor.nivelGeneral().saturado);
}

// ---------------------------------------------------------------- retraso

// Cuánto tarda en salir en la mezcla lo que la consola empieza a enviar.
int tardaEnSonar()
{
	aparatos.poner(Modo::Ceros);
	esperar(800);
	const quint64 marca = mezcla.ahora();
	aparatos.poner(Modo::Tono);
	esperar(1500);
	const Canal m = mezcla.desde(marca);
	for (size_t i = 0; i < m.size(); ++i)
		if (std::abs(m[i]) > 0.05f)
			return int(i / 48);
	return -1;
}

void probarRetraso(Programa &p, const Ids &ids)
{
	std::printf("== retraso\n");
	const int sin = tardaEnSonar();
	menuTira(p, ids.consola, [&](QMenu *m) { en<QSpinBox>(m, "retraso")->setValue(500); });
	COMPROBAR(contenido(p, ids.consola).retrasoAudioMs == 500);
	const int con = tardaEnSonar();
	std::printf("retraso de 500 ms: medido %d ms (%d contra %d)\n", con - sin, con, sin);
	COMPROBAR(sin >= 0 && std::abs(con - sin - 500) < 40);
	p.deshacer();
	COMPROBAR(contenido(p, ids.consola).retrasoAudioMs == 0);
}

// ---------------------------------------------------------------- recorridos

// Las muestras de la grabación, por canal.
Canal decodificar(const QString &archivo, int canal)
{
	QProcess f;
	sinVentana(f);
	f.start(QString::fromUtf8(FFMPEG), {u"-v"_s, u"error"_s, u"-i"_s, archivo, u"-map"_s, u"0:a:0"_s, u"-ac"_s,
										  u"2"_s, u"-ar"_s, u"48000"_s, u"-f"_s, u"f32le"_s, u"-"_s});
	COMPROBAR(f.waitForFinished(20000) && f.exitCode() == 0);
	const QByteArray datos = f.readAllStandardOutput();
	const float *m = reinterpret_cast<const float *>(datos.constData());
	Canal c;
	for (qsizetype i = 0; i < datos.size() / 8; ++i)
		c.push_back(m[i * 2 + canal]);
	return c;
}

void probarRecorridos(Motor &motor, Programa &p, const Ids &ids, const QString &base)
{
	std::printf("== recorridos\n");
	aparatos.poner(Modo::Tono);
	esperar(1300);
	{
		// Lo que sonó antes en los audífonos, que ya se cerraron.
		QMutexLocker b(&aparatos.mutex);
		aparatos.salidas.clear();
	}
	// Lo que ya estaba en el proyecto sigue igual: a la transmisión.
	COMPROBAR(contenido(p, ids.tono).recorrido == Recorrido::Transmision);
	va(p, ids.tono, u"La mesa"_s);
	COMPROBAR(contenido(p, ids.tono).recorrido == Recorrido::Mesa);
	p.deshacer();
	COMPROBAR(contenido(p, ids.tono).recorrido == Recorrido::Transmision);
	va(p, ids.tono, u"La mesa"_s);

	// Solo a la mesa: en la salida hacia la mesa sí; en la mezcla y la grabación, no.
	const QString motivo = motor.grabar(base + u"/grabado"_s);
	COMPROBAR(motivo.isEmpty());
	lanzarId(p, ids.tono);
	COMPROBAR(llega([&] { return enSalida(HACIA, 440) > 0.2; }));
	esperar(1500);
	std::printf("solo a la mesa: salida %.3f, mezcla %.5f, audífonos %.5f\n", enSalida(HACIA, 440),
				mezcla.tono(440), enSalida(FONOS, 440));
	COMPROBAR(mezcla.tono(440) < 0.001);
	COMPROBAR(enSalida(FONOS, 440) < 0.001);
	const QString archivo = motor.archivoGrabacion();
	motor.detenerGrabacion();
	COMPROBAR(llega([&] { return !motor.grabando(); }, 8000));
	Canal grabado = decodificar(archivo, 0);
	std::printf("en la grabación: el video %.5f, la consola %.3f\n", amplitud(grabado, 440), amplitud(grabado, 1000));
	COMPROBAR(amplitud(grabado, 440) < 0.001);
	COMPROBAR(amplitud(grabado, 1000) > 0.1);
	quitarTodo(p, ids);

	// A las dos: el volumen elegido vale en las dos.
	va(p, ids.tono, u"La mesa y la transmisión"_s);
	en<QSlider>(tira(p, ids.tono), "volumen")->setValue(540);
	COMPROBAR(motor.grabar(base + u"/grabado2"_s).isEmpty());
	lanzarId(p, ids.tono);
	COMPROBAR(llega([&] { return enSalida(HACIA, 440) > 0.1; }));
	esperar(1500);
	const double enMezcla = mezcla.tono(440), enMesa = enSalida(HACIA, 440);
	const QString otro = motor.archivoGrabacion();
	motor.detenerGrabacion();
	COMPROBAR(llega([&] { return !motor.grabando(); }, 8000));
	grabado = decodificar(otro, 0);
	// La grabación incluye el arranque: se mide el último segundo antes del final.
	const Canal medio(grabado.end() - std::min<ptrdiff_t>(48000, ptrdiff_t(grabado.size())), grabado.end());
	std::printf("a las dos, a -6 dB: mezcla %.3f, mesa %.3f, grabación %.3f\n", enMezcla, enMesa,
				amplitud(medio, 440));
	COMPROBAR(std::abs(enMezcla - 0.125) < 0.012);
	COMPROBAR(std::abs(enMesa - 0.125) < 0.012);
	COMPROBAR(std::abs(amplitud(medio, 440) - 0.125) < 0.015);
	quitarTodo(p, ids);
	va(p, ids.tono, u"La mesa"_s);

	// Avisos: va a la mesa y la mesa no lo devolvería.
	lanzarId(p, ids.tono);
	esperar(300);
	const QString sinSonido = u"Lo que va a la mesa puede salir sin sonido"_s;
	COMPROBAR(!hayAlerta(p, sinSonido));
	en<QPushButton>(tira(p, ids.consola), "silencio")->click();
	esperar(150);
	COMPROBAR(hayAlerta(p, sinSonido));
	p.deshacer();
	esperar(150);
	COMPROBAR(!hayAlerta(p, sinSonido));
	quitarTodo(p, ids);
	COMPROBAR(!hayAlerta(p, sinSonido));

	// La mesa enviada a la mesa: acople.
	const QString acople = u"Riesgo de acople: la mesa se envía a la mesa"_s;
	va(p, ids.consola, u"La mesa"_s);
	COMPROBAR(hayAlerta(p, acople));
	p.deshacer();
	COMPROBAR(!hayAlerta(p, acople));

	// La salida hacia la mesa se desenchufa: aviso, sin pasar a otra, y vuelve sola.
	lanzarId(p, ids.tono);
	COMPROBAR(llega([&] { return enSalida(HACIA, 440) > 0.1; }));
	aparatos.presente(HACIA, false);
	const QString falta = u"Falta una salida de sonido"_s;
	COMPROBAR(llega([&] { return hayAlerta(p, falta); }));
	{
		QMutexLocker b(&aparatos.mutex);
		aparatos.abiertas.clear();
		aparatos.salidas.clear();
	}
	esperar(2500);
	{
		QMutexLocker b(&aparatos.mutex);
		COMPROBAR(!aparatos.abiertas.isEmpty());
		for (const QString &id : std::as_const(aparatos.abiertas))
			COMPROBAR(id == HACIA);
		COMPROBAR(aparatos.salidas.value(FONOS).empty());
	}
	aparatos.presente(HACIA, true);
	COMPROBAR(llega([&] { return enSalida(HACIA, 440) > 0.1; }, 4000));
	COMPROBAR(llega([&] { return !hayAlerta(p, falta); }));
	quitarTodo(p, ids);

	// Un video nuevo va a la mesa si está configurada; si no, a la transmisión.
	const QString nuevo = base + u"/nuevo.mp4"_s;
	COMPROBAR(QFile::copy(base + u"/tono.mp4"_s, nuevo));
	p.soltar({QUrl::fromLocalFile(nuevo)});
	const Entrada *e = p.entrada(u"nuevo"_s);
	COMPROBAR(e && e->contenido.recorrido == Recorrido::Mesa);
	p.deshacer();
	Configuracion c = p.ventana->configuracion();
	c.salidaMesa.clear();
	COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
	p.soltar({QUrl::fromLocalFile(nuevo)});
	e = p.entrada(u"nuevo"_s);
	COMPROBAR(e && e->contenido.recorrido == Recorrido::Transmision);
	p.deshacer();
	// Sin salida hacia la mesa, lo que está al aire se oye en el equipo, como antes.
	va(p, ids.tono, u"La transmisión"_s);
	lanzarId(p, ids.tono);
	COMPROBAR(llega([&] { return motor.escuchando(ids.tono) && enSalida(FONOS, 440) > 0.05; }));
	quitarTodo(p, ids);
	c.salidaMesa = HACIA;
	COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
}

// ---------------------------------------------------------------- vigilancia

// Con los tiempos del programa (5 s, 4 s y 10 s), con un reloj inventado.
void probarTiemposDeVigilancia()
{
	const auto correr = [](Modo modo, bool presente) {
		Vigilancia v;
		v.reiniciar(0);
		QList<qint64> reinicios;
		qint64 aviso = -1;
		for (qint64 t = 20; t <= 40000; t += 20) {
			Vigilancia::Muestra m;
			m.presente = presente;
			m.llego = modo != Modo::Muda && presente;
			m.pico = modo == Modo::Tono ? 0.2 : modo == Modo::Ruido ? 0.001 : modo == Modo::CasiNada ? 0.00002 : 0;
			if (v.mirar(t, m))
				reinicios.append(t);
			if (aviso < 0 && v.avisar())
				aviso = t;
		}
		return std::tuple(reinicios, aviso, v.motivo());
	};
	for (const Modo bueno : {Modo::Tono, Modo::Ruido}) {
		const auto [reinicios, aviso, motivo] = correr(bueno, true);
		COMPROBAR(reinicios.isEmpty() && aviso < 0 && motivo == Vigilancia::Motivo::Bien);
	}
	const std::pair<Modo, Vigilancia::Motivo> malos[] = {{Modo::Muda, Vigilancia::Motivo::Muda},
														 {Modo::Ceros, Vigilancia::Motivo::Ceros},
														 {Modo::CasiNada, Vigilancia::Motivo::Baja}};
	for (const auto &[modo, quiero] : malos) {
		const auto [reinicios, aviso, motivo] = correr(modo, true);
		COMPROBAR(reinicios.value(0) == 5000 && aviso == 9000 && motivo == quiero);
		// Con el aviso puesto sigue reintentando; si el audio llega, solo que muy bajo,
		// reabrir no ayuda y puede cortar el comienzo de una frase.
		if (modo == Modo::CasiNada)
			COMPROBAR(reinicios.size() == 1);
		else
			COMPROBAR(reinicios.value(1) == 15000 && reinicios.value(2) == 25000);
	}
	const auto [reinicios, aviso, motivo] = correr(Modo::Tono, false);
	COMPROBAR(aviso == 9000 && motivo == Vigilancia::Motivo::Ausente);

	// Hasta la primera señal buena no se da nada por bueno.
	Vigilancia v;
	v.reiniciar(0);
	v.mirar(20, {true, false, 0});
	COMPROBAR(v.comprobando());
	v.mirar(40, {true, true, 0.2});
	COMPROBAR(!v.comprobando());
	v.mirar(60, {true, false, 0});
	COMPROBAR(!v.comprobando() && v.motivo() == Vigilancia::Motivo::Bien);
}

int creadas()
{
	QMutexLocker b(&aparatos.mutex);
	return aparatos.creadas;
}

// Abre «Antes de transmitir», hace «con» si se pide y devuelve lo que dice.
QString antesDe(Programa &p, const char *captura = nullptr)
{
	QStringList textos;
	p.alDialogo([&](QDialog *d) {
		for (QLabel *l : d->findChildren<QLabel *>())
			textos.append(l->text());
		if (captura)
			foto(d, captura);
		d->reject();
	});
	en<QPushButton>(p.ventana.get(), "transmitir")->click();
	esperar(100);
	return textos.join(u'\n');
}

// Dentro del programa, con los plazos acortados: 1 s, 0,8 s y 1,5 s.
void probarVigilancia(Motor &motor, Programa &p, const Ids &ids)
{
	std::printf("== vigilancia\n");
	aparatos.poner(Modo::Tono);
	auto *estado = en<QLabel>(p.ventana.get(), "estadoMesa");
	COMPROBAR(llega([&] {
		p.ventana->vigilar();
		return motor.mesa().estado == EstadoMesa::Bien && estado->text().contains(u"bien");
	}, 4000));
	const QString titulo = u"No llega audio de la mesa"_s;

	// Una oración en silencio, con el ruido de la sala, no avisa ni reinicia.
	aparatos.poner(Modo::Ruido);
	int antes = creadas();
	esperar(2000);
	COMPROBAR(creadas() == antes && !motor.mesa().alerta && motor.mesa().estado == EstadoMesa::Bien);

	const struct {
		const char *nombre;
		Modo modo;
		bool presente;
		Vigilancia::Motivo motivo;
	} casos[] = {{"muda", Modo::Muda, true, Vigilancia::Motivo::Muda},
				 {"ceros", Modo::Ceros, true, Vigilancia::Motivo::Ceros},
				 {"casi nada", Modo::CasiNada, true, Vigilancia::Motivo::Baja},
				 {"desenchufada", Modo::Tono, false, Vigilancia::Motivo::Ausente}};
	for (const auto &caso : casos) {
		antes = creadas();
		QElapsedTimer t;
		t.start();
		aparatos.poner(caso.modo);
		aparatos.presente(ENTRADA, caso.presente);
		COMPROBAR(llega([&] { return creadas() > antes; }, 4000));
		const qint64 reinicio = t.elapsed();
		COMPROBAR(!motor.mesa().alerta);
		COMPROBAR(llega([&] { return motor.mesa().alerta; }, 4000));
		const qint64 aviso = t.elapsed();
		std::printf("%s: reinicio a los %lld ms, aviso a los %lld ms\n", caso.nombre, reinicio, aviso);
		COMPROBAR(aviso > 1600 && aviso < 3200);
		COMPROBAR(motor.mesa().motivo == caso.motivo);
		COMPROBAR(hayAlerta(p, titulo));
		COMPROBAR(estado->text().contains(u"sin señal"));
		if (!caso.presente)
			foto(p.ventana.get(), "alerta-audio");
		const int alAvisar = creadas();
		if (caso.motivo == Vigilancia::Motivo::Baja) {
			// Llega audio: no se vuelve a abrir.
			esperar(1800);
			COMPROBAR(creadas() == alAvisar);
		} else {
			COMPROBAR(llega([&] { return creadas() > alAvisar; }, 3000));
		}
		aparatos.presente(ENTRADA, true);
		aparatos.poner(Modo::Tono);
		COMPROBAR(llega([&] { return !motor.mesa().alerta && !hayAlerta(p, titulo); }, 4000));
		COMPROBAR(llega([&] { return mezcla.tono(1000) > 0.1; }, 4000));
	}

	// Recién puesta, sin que haya llegado nada: comprobando, no «bien».
	aparatos.poner(Modo::Muda);
	p.ventana->ponerMesa(QUuid());
	esperar(100);
	p.ventana->ponerMesa(ids.consola);
	esperar(200);
	p.ventana->vigilar();
	COMPROBAR(motor.mesa().estado == EstadoMesa::Comprobando);
	COMPROBAR(estado->text().contains(u"comprobando"));
	const QString dice = antesDe(p);
	COMPROBAR(dice.contains(u"se está comprobando") && !dice.contains(u"Llega señal de"));

	// El botón reinicia al momento.
	aparatos.poner(Modo::Muda);
	COMPROBAR(llega([&] { return hayAlerta(p, titulo); }, 4000));
	antes = creadas();
	en<QPushButton>(p.ventana.get(), "reintentarMesa")->click();
	COMPROBAR(llega([&] { return creadas() > antes; }, 500));
	// Reiniciada a mano, sigue sin señal hasta que llegue.
	esperar(300);
	COMPROBAR(motor.mesa().estado == EstadoMesa::SinSenal);

	// Sin transmitir ni grabar, el aviso se puede quitar hasta que se transmita.
	const auto verdadero = p.ventana->estadoTransmision;
	const auto enDirecto = [] {
		EstadoTransmision e;
		e.activa = e.conectada = true;
		return e;
	};
	const auto botonOcultar = [&]() -> QPushButton * {
		p.ventana->vigilar();
		for (QFrame *f : p.ventana->findChildren<QFrame *>(u"alerta"_s))
			if (f->property("clave").toString() == u"mesa"_s)
				return en<QPushButton>(f, "ocultarAviso");
		return nullptr;
	};
	QPushButton *ocultar = botonOcultar();
	COMPROBAR(ocultar && ocultar->text() == u"Ocultar hasta transmitir"_s);
	if (ocultar)
		ocultar->click();
	esperar(100);
	COMPROBAR(!hayAlerta(p, titulo) && estado->text().contains(u"sin señal"));
	p.ventana->estadoTransmision = enDirecto;
	ocultar = botonOcultar();
	COMPROBAR(ocultar && ocultar->text() == u"Ocultar 1 minuto"_s);
	p.ventana->estadoTransmision = verdadero;
	// Si vuelve y se pierde otra vez, también vuelve el aviso.
	if (QPushButton *otra = botonOcultar())
		otra->click();
	esperar(100);
	COMPROBAR(!hayAlerta(p, titulo));
	aparatos.poner(Modo::Tono);
	COMPROBAR(llega([&] { p.ventana->vigilar(); return motor.mesa().estado == EstadoMesa::Bien; }, 4000));
	aparatos.poner(Modo::Muda);
	COMPROBAR(llega([&] { return hayAlerta(p, titulo); }, 4000));
	aparatos.poner(Modo::Tono);
	COMPROBAR(llega([&] { return !hayAlerta(p, titulo); }, 4000));

	// Silenciada mientras se transmite: aviso con botón, sin reiniciar nada.
	p.ventana->estadoTransmision = enDirecto;
	const QString silenciada = u"La mesa está silenciada"_s;
	antes = creadas();
	en<QPushButton>(tira(p, ids.consola), "silencio")->click();
	COMPROBAR(llega([&] { return hayAlerta(p, silenciada); }));
	COMPROBAR(estado->text().contains(u"silenciado"));
	esperar(200);
	en<QPushButton>(p.ventana.get(), "activarMesa")->click();
	COMPROBAR(llega([&] { return !hayAlerta(p, silenciada) && contenido(p, ids.consola).audio; }));
	en<QSlider>(tira(p, ids.consola), "volumen")->setValue(0);
	COMPROBAR(llega([&] { return hayAlerta(p, silenciada); }));
	esperar(200);
	en<QPushButton>(p.ventana.get(), "activarMesa")->click();
	COMPROBAR(llega([&] { return contenido(p, ids.consola).volumen == 1.0; }));
	COMPROBAR(creadas() == antes);
	p.ventana->estadoTransmision = verdadero;
}

// ---------------------------------------------------------------- correcciones

void probarGeneralSilenciado(Programa &p, const Ids &ids)
{
	std::printf("== general silenciado\n");
	quitarTodo(p, ids);
	lanzarId(p, ids.tono);
	COMPROBAR(llega([&] { return mezcla.tono(440) > 0.1; }));
	en<QPushButton>(tira(p, QUuid()), "silencio")->click();
	COMPROBAR(llega([&] { return mezcla.tono(440) < 0.002; }));
	auto *barra = en<QSlider>(tira(p, QUuid()), "volumen");
	const quint64 marca = mezcla.ahora();
	barra->setSliderDown(true);
	for (int v = 590; v >= 540; v -= 10) {
		barra->setValue(v);
		esperar(60);
	}
	esperar(200);
	const double sale = amplitud(mezcla.desde(marca), 440);
	std::printf("arrastrando el general silenciado: %.5f\n", sale);
	COMPROBAR(sale < 0.002);
	barra->setSliderDown(false);
	p.deshacer();
	p.deshacer();
	quitarTodo(p, ids);
}

// La tira de una cámara se queda aunque se silencie, al final.
void probarTiraDeCamara(Programa &p, const Ids &ids)
{
	std::printf("== tira de cámara\n");
	const auto ultima = [&] {
		auto *filas = tira(p, QUuid())->parentWidget()->layout();
		for (int i = filas->count() - 1; i >= 0; --i)
			if (QWidget *w = filas->itemAt(i)->widget())
				return w->property("entrada").toString() == ids.camara.toString();
		return false;
	};
	COMPROBAR(!contenido(p, ids.camara).audio && ultima());
	en<QPushButton>(tira(p, ids.camara), "silencio")->click();
	esperar(100);
	COMPROBAR(contenido(p, ids.camara).audio);
	en<QPushButton>(tira(p, ids.camara), "silencio")->click();
	esperar(100);
	COMPROBAR(!contenido(p, ids.camara).audio && ultima());
	p.deshacer();
	p.deshacer();
}

int intentos(const QString &id)
{
	QMutexLocker b(&aparatos.mutex);
	return int(aparatos.abiertas.count(id));
}

void vaciarSalidas()
{
	QMutexLocker b(&aparatos.mutex);
	aparatos.salidas.clear();
}

// Los audífonos en «predeterminado», y el predeterminado de Windows es la propia mesa.
void probarAcople(Motor &motor, Programa &p, const Ids &ids)
{
	std::printf("== acople\n");
	quitarTodo(p, ids);
	const QString titulo = u"Riesgo de acople: los audífonos son la mesa"_s;
	const auto predeterminado = [](const QString &id) {
		QMutexLocker b(&aparatos.mutex);
		aparatos.predeterminado = id;
	};
	esperar(200);
	predeterminado(HACIA);
	Configuracion c = p.ventana->configuracion();
	c.escucha = u"default"_s;
	COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
	esperar(700);
	lanzarId(p, ids.tono);
	const int antes = intentos(HACIA);
	en<QPushButton>(tira(p, ids.tono), "audifonos")->click();
	esperar(600);
	COMPROBAR(intentos(HACIA) == antes);
	COMPROBAR(motor.acopleAudifonos() && hayAlerta(p, titulo));
	// Cambia el predeterminado con el programa abierto: se abren.
	vaciarSalidas();
	predeterminado(FONOS);
	// En trozos cortos: recién abierta, el colchón aún se está ajustando.
	COMPROBAR(llega([&] { return amplitud(salida(FONOS, 50), 440) > 0.1; }, 3000));
	COMPROBAR(!motor.acopleAudifonos() && !hayAlerta(p, titulo));
	// Y vuelve a ser la mesa: se cierran.
	predeterminado(HACIA);
	COMPROBAR(llega([&] { return motor.acopleAudifonos(); }, 3000));
	esperar(200);
	vaciarSalidas();
	esperar(300);
	COMPROBAR(salida(FONOS, 100).empty() && intentos(HACIA) == antes);
	en<QPushButton>(tira(p, ids.tono), "audifonos")->click();
	predeterminado(FONOS);
	c.escucha = FONOS;
	COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
	quitarTodo(p, ids);
}

// Un controlador que tarda 3 s en abrir y en cerrar no detiene el programa.
void probarLento(Motor &motor, Programa &p, const Ids &ids)
{
	std::printf("== salida lenta\n");
	quitarTodo(p, ids);
	esperar(200);
	aparatos.abrirMs = 3000;
	aparatos.cerrarMs = 3000;
	motor.pulsoMasLargoMs();
	lanzarId(p, ids.tono);
	en<QPushButton>(tira(p, ids.tono), "audifonos")->click();
	esperar(3400); // Abre.
	en<QPushButton>(tira(p, ids.tono), "audifonos")->click();
	esperar(1600); // Se cierra un segundo después.
	const qint64 pulso = motor.pulsoMasLargoMs();
	std::printf("pulso más largo con la salida lenta: %lld ms\n", pulso);
	COMPROBAR(pulso <= 50);
	aparatos.abrirMs = 0;
	aparatos.cerrarMs = 0;
	quitarTodo(p, ids);
}

// Sin salida hacia la mesa configurada, «La mesa» no deja nada mudo.
void probarSinSalida(Programa &p, const Ids &ids)
{
	std::printf("== sin salida hacia la mesa\n");
	quitarTodo(p, ids);
	va(p, ids.tono, u"La mesa"_s);
	Configuracion c = p.ventana->configuracion();
	c.salidaMesa.clear();
	COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
	lanzarId(p, ids.tono);
	COMPROBAR(llega([&] { return mezcla.tono(440) > 0.1; }));
	COMPROBAR(llega([&] { return enSalida(FONOS, 440) > 0.1; }));
	p.ventana->vigilar();
	bool dice = false;
	for (QLabel *l : tira(p, ids.tono)->findChildren<QLabel *>())
		dice |= l->text() == u"A la transm."_s;
	COMPROBAR(dice);
	COMPROBAR(contenido(p, ids.tono).recorrido == Recorrido::Mesa);
	c.salidaMesa = HACIA;
	COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
	COMPROBAR(llega([&] { return mezcla.tono(440) < 0.002; }));
	p.deshacer();
	quitarTodo(p, ids);
}

// El selector de la mesa y la salida, por la pantalla de Configuración, y el menú.
void probarSelectores(Programa &p, const Ids &ids)
{
	std::printf("== selectores\n");
	const auto abrir = [&] {
		p.ventana->abrirConfiguracion(u"audio"_s);
		esperar(100);
		return en<QWidget>(p.ventana.get(), "configuracion");
	};
	const auto elegir = [](QWidget *w, const char *nombre, const QString &dato) {
		auto *c = en<QComboBox>(w, nombre);
		const int i = c->findData(dato);
		COMPROBAR(i >= 0);
		c->setCurrentIndex(i);
	};
	QWidget *w = abrir();
	elegir(w, "entradaMesa", QString());
	elegir(w, "salidaMesa", QString());
	COMPROBAR(p.proyecto().mesa() == ids.consola);
	en<QPushButton>(w, "cancelar")->click();
	esperar(100);
	COMPROBAR(p.proyecto().mesa() == ids.consola && p.ventana->configuracion().salidaMesa == HACIA);
	COMPROBAR(en<QComboBox>(w, "entradaMesa")->currentData().toString() == ids.consola.toString());
	elegir(w, "entradaMesa", QString());
	elegir(w, "salidaMesa", FONOS);
	en<QPushButton>(w, "aplicar")->click();
	esperar(100);
	COMPROBAR(p.proyecto().mesa().isNull() && p.ventana->configuracion().salidaMesa == FONOS);
	elegir(w, "entradaMesa", ids.consola.toString());
	elegir(w, "salidaMesa", HACIA);
	en<QPushButton>(w, "aplicar")->click();
	esperar(100);
	COMPROBAR(p.proyecto().mesa() == ids.consola && p.ventana->configuracion().salidaMesa == HACIA);
	p.ventana->cerrarConfiguracion();
	esperar(100);
	va(p, ids.consola, u"Es la mesa de sonido"_s);
	COMPROBAR(p.proyecto().mesa().isNull());
	va(p, ids.consola, u"Es la mesa de sonido"_s);
	COMPROBAR(p.proyecto().mesa() == ids.consola);
	// Con Mono no hay balance, y se dice.
	menuTira(p, ids.izquierda, [](QMenu *m) { COMPROBAR(en<QSlider>(m, "balance")->isEnabled()); });
	menuTira(p, ids.izquierda, [&](QMenu *m) { elegirEnMenu(p, m, u"Mono"_s); });
	menuTira(p, ids.izquierda, [](QMenu *m) {
		COMPROBAR(!en<QSlider>(m, "balance")->isEnabled());
		COMPROBAR(m->findChild<QAction *>(u"sinBalance"_s) != nullptr);
	});
	p.deshacer();
}

// ---------------------------------------------------------------- suaves

void probarSuaves(Motor &motor, Programa &p, const Ids &ids)
{
	std::printf("== entradas y salidas suaves\n");
	aparatos.poner(Modo::Ceros);
	quitarTodo(p, ids);
	// La pendiente propia de un tono de 700 Hz a 0,25 es 0,023 por muestra.
	const double limite = 0.04;
	const auto medir = [&](const char *que, double tope, const std::function<void()> &hacer) {
		const quint64 marca = mezcla.ahora();
		hacer();
		esperar(1100);
		const Canal oido = mezcla.desde(marca);
		const double s = salto(oido);
		std::printf("%s: mayor salto %.4f\n", que, s);
		if (s >= tope)
			contarSalto(oido);
		COMPROBAR(s < tope);
	};
	// Al entrar, el archivo arranca con un trozo, un hueco y lo demás: la subida lo deja en
	// poco, pero no en nada (con un corte es más corta).
	const double entrando = 0.09;
	for (const Transicion tipo : {Transicion::Fundido, Transicion::Corte}) {
		motor.ponerTransicion(YT, tipo);
		const bool fundido = tipo == Transicion::Fundido;
		medir(fundido ? "audio entra, fundido" : "audio entra, corte", entrando, [&] { lanzarId(p, ids.himno); });
		COMPROBAR(mezcla.tono(700) > 0.2);
		medir(fundido ? "audio sale, fundido" : "audio sale, corte", limite,
			  [&] { p.ventana->sesion().detenerAudio(ids.himno); });
		COMPROBAR(mezcla.tono(700) < 0.002);
		medir(fundido ? "video entra, fundido" : "video entra, corte", entrando, [&] { lanzarId(p, ids.tono); });
		medir(fundido ? "video sale, fundido" : "video sale, corte", limite,
			  [&] { p.ventana->sesion().vaciar(YT); });
	}
	// Con el PC cargado, la mezcla va por detrás del reloj. Se la detiene a propósito (el
	// hilo de audio, o el de gráficos) justo al sacar algo: ni así puede haber un salto, ni
	// oírse después de lo que tarda la transición.
	motor.ponerTransicion(YT, Transicion::Corte);
	for (const bool graficos : {false, true})
		for (const bool video : {true, false}) {
			lanzarId(p, video ? ids.tono : ids.himno);
			esperar(1200);
			const quint64 marca = mezcla.ahora();
			constexpr int paradaMs = 500, atrasoMs = 300;
			if (graficos) {
				obs_queue_task(OBS_TASK_GRAPHICS, [](void *) { os_sleep_ms(paradaMs); }, nullptr, false);
			} else {
				mezcla.retraso = paradaMs;
				COMPROBAR(llega([&] { return mezcla.retraso == 0; }, 2000));
				// Se pide con la mezcla ya atrasada respecto del reloj.
				esperar(atrasoMs);
			}
			if (video)
				p.ventana->sesion().vaciar(YT);
			else
				p.ventana->sesion().detenerAudio(ids.himno);
			esperar(1500);
			const Canal oido = mezcla.desde(marca);
			const double s = salto(oido);
			size_t ultimo = 0;
			for (size_t i = 0; i < oido.size(); ++i)
				if (std::abs(oido[i]) > 0.01f)
					ultimo = i;
			std::printf("sale con %s detenido, %s: mayor salto %.4f, sonó %d ms más\n",
						graficos ? "los gráficos" : "el audio", video ? "video" : "audio",
						s, int(ultimo / 48));
			if (s >= limite) {
				contarSalto(oido);
				// El pico de cada bloque desde 200 ms antes: si ya sonaba al pedirlo.
				const Canal antes = mezcla.desde(marca - 9600);
				std::printf("  picos (ms desde la marca):");
				for (size_t i = 0; i + 1024 <= antes.size() && i < 1024 * 20; i += 1024)
					std::printf(" %d:%.3f", int((ptrdiff_t(i) - 9600) / 48), amplitud(Canal(antes.begin() + ptrdiff_t(i), antes.begin() + ptrdiff_t(i + 1024)), video ? 440 : 700));
				std::printf("\n");
			}
			COMPROBAR(s < limite);
			// Lo que aún no se había mezclado al pedirlo, más la transición (o la subida
			// de un audio) y un margen.
			COMPROBAR(ultimo / 48 < atrasoMs + 60 + 400);
		}
	// Lo que de verdad lo provocó: el sonido del corte termina antes que su imagen (gráficos
	// atrasados) y OBS saca entonces la fuente que se va sin fundir. No puede depender de que
	// el programa llegue a tiempo a callarla, así que se lo detiene también.
	for (int vuelta = 0; vuelta < 3; ++vuelta) {
		lanzarId(p, ids.tono);
		COMPROBAR(llega([&] { return mezcla.tono(440) > 0.1; }));
		esperar(300);
		const quint64 marca = mezcla.ahora();
		obs_queue_task(OBS_TASK_GRAPHICS, [](void *) { os_sleep_ms(400); }, nullptr, false);
		os_sleep_ms(60);
		p.ventana->sesion().vaciar(YT);
		os_sleep_ms(300);
		esperar(1000);
		const Canal oido = mezcla.desde(marca);
		const double s = salto(oido);
		// Una vez callado el fundido, no vuelve a sonar (la altura del salto depende de la fase).
		double despues = 0;
		bool callado = false;
		for (size_t i = 0; i + 96 <= oido.size(); i += 96) {
			float pico = 0;
			for (size_t k = i; k < i + 96; ++k)
				pico = std::max(pico, std::abs(oido[k]));
			if (callado)
				despues = std::max(despues, double(pico));
			callado |= pico < 0.008f;
		}
		std::printf("sale con los gráficos y el programa detenidos: mayor salto %.4f, vuelve a sonar con %.4f\n", s,
					despues);
		if (s >= limite || despues >= 0.02)
			contarSalto(oido);
		COMPROBAR(s < limite);
		COMPROBAR(callado && despues < 0.02);
	}
	motor.ponerTransicion(YT, Transicion::Fundido);

	// El fundido del sonido dura lo que la transición: a la mitad, va por la mitad.
	motor.ponerTransicion(YT, Transicion::Fundido);
	lanzarId(p, ids.himno);
	esperar(1200);
	const quint64 marca = mezcla.ahora();
	p.ventana->sesion().detenerAudio(ids.himno);
	esperar(1200);
	const Canal m = mezcla.desde(marca);
	int desde = -1, hasta = -1;
	for (size_t i = 0; i + 480 <= m.size(); i += 480) {
		const double a = amplitud(Canal(m.begin() + ptrdiff_t(i), m.begin() + ptrdiff_t(i + 480)), 700);
		if (desde < 0 && a < 0.23)
			desde = int(i / 48);
		if (hasta < 0 && a < 0.02)
			hasta = int(i / 48);
	}
	const Canal entero = mezcla.desde(marca);
	std::printf("el fundido de salida dura unos %d ms\n", hasta - desde);
	COMPROBAR(desde >= 0 && hasta - desde > 250 && hasta - desde < 700);
	// En la salida hacia la mesa tampoco hay saltos.
	va(p, ids.himno, u"La mesa"_s);
	{
		QMutexLocker b(&aparatos.mutex);
		aparatos.salidas[HACIA].clear();
	}
	lanzarId(p, ids.himno);
	esperar(1200);
	const double suena = enSalida(HACIA, 700);
	p.ventana->sesion().detenerAudio(ids.himno);
	esperar(1200);
	const double enMesa = salto(salida(HACIA, 2500));
	std::printf("hacia la mesa: mayor salto %.4f\n", enMesa);
	COMPROBAR(enMesa < limite && suena > 0.2);
	p.deshacer();
	motor.ponerTransicion(YT, Transicion::Corte);
	quitarTodo(p, ids);
}

// ---------------------------------------------------------------- sincronía

// Un video que de golpe pasa a blanco y a sonar, a la vez: en la grabación deben seguir juntos.
void probarSincronia(Motor &motor, Programa &p, const Ids &ids, const QString &base)
{
	std::printf("== sincronía\n");
	lanzarId(p, ids.destello);
	p.ventana->sesion().vaciar(YT);
	esperar(900);
	COMPROBAR(motor.grabar(base + u"/sincronia"_s).isEmpty());
	esperar(800);
	lanzarId(p, ids.destello);
	esperar(3000);
	const QString archivo = motor.archivoGrabacion();
	motor.detenerGrabacion();
	COMPROBAR(llega([&] { return !motor.grabando(); }, 8000));

	const Canal sonido = decodificar(archivo, 0);
	int suena = -1;
	for (size_t i = 0; i < sonido.size() && suena < 0; ++i)
		if (std::abs(sonido[i]) > 0.05f)
			suena = int(i / 48);
	QProcess f;
	sinVentana(f);
	f.start(QString::fromUtf8(FFMPEG), {u"-v"_s, u"error"_s, u"-i"_s, archivo, u"-vf"_s, u"fps=30,scale=1:1"_s,
										  u"-pix_fmt"_s, u"gray"_s, u"-f"_s, u"rawvideo"_s, u"-"_s});
	COMPROBAR(f.waitForFinished(20000) && f.exitCode() == 0);
	const QByteArray cuadros = f.readAllStandardOutput();
	int blanco = -1;
	for (qsizetype i = 0; i < cuadros.size() && blanco < 0; ++i)
		if (uchar(cuadros[i]) > 128)
			blanco = int(i * 1000 / 30);
	std::printf("destello: imagen a %d ms, sonido a %d ms (diferencia %d ms)\n", blanco, suena, suena - blanco);
	COMPROBAR(blanco > 0 && suena > 0 && std::abs(suena - blanco) < 80);
	quitarTodo(p, ids);
}

// ---------------------------------------------------------------- antes de transmitir

void probarAntes(Programa &p, const Ids &ids)
{
	std::printf("== antes de transmitir\n");
	aparatos.poner(Modo::Tono);
	COMPROBAR(llega([&] { return mezcla.tono(1000) > 0.1; }, 4000));
	esperar(1000);
	QString dice = antesDe(p, "antes-de-transmitir");
	COMPROBAR(dice.contains(u"Llega señal de «Consola»"));
	COMPROBAR(dice.contains(u"Suena: pico de -14 dB"));
	en<QPushButton>(tira(p, ids.consola), "silencio")->click();
	esperar(3600);
	dice = antesDe(p);
	COMPROBAR(dice.contains(u"«Consola» está silenciada"));
	COMPROBAR(dice.contains(u"Casi no suena nada"));
	// «Revisar» lleva al mezclador, aunque estuviera plegado.
	en<QPushButton>(p.ventana.get(), "plegarMezclador")->click();
	COMPROBAR(en<QFrame>(p.ventana.get(), "mezclador")->width() < 50);
	p.alDialogo([](QDialog *d) {
		auto *revisar = d->findChild<QPushButton *>(u"Sonido de la transmisión"_s);
		COMPROBAR(revisar && revisar->isVisibleTo(d));
		if (revisar)
			revisar->click();
		else
			d->reject();
	});
	en<QPushButton>(p.ventana.get(), "transmitir")->click();
	esperar(100);
	COMPROBAR(en<QFrame>(p.ventana.get(), "mezclador")->width() > 200);
	p.deshacer();
}

// ---------------------------------------------------------------- el reloj del dispositivo

// El aparato va a 48 000 exactos y la fuente, un 0,2 % más rápida o más lenta.
void probarDeriva()
{
	for (const double error : {1.002, 0.998}) {
		Bus bus;
		int fuente = 0;
		bus.poner(&fuente, 1.0f, 0, 0);
		float tono[480], destino[960];
		double debidas = 0;
		uint64_t n = 0;
		int cortes = 0;
		Canal salida;
		// Cinco minutos de audio.
		for (int bloque = 0; bloque < 30000; ++bloque) {
			debidas += 480 * error;
			while (debidas >= 480) {
				for (int i = 0; i < 480; ++i, ++n)
					tono[i] = 0.2f * float(std::sin(2 * PI * 440 * double(n) / 48000));
				bus.entregar(&fuente, tono, tono, 480, 48000);
				debidas -= 480;
			}
			bus.sacar(destino, 480);
			bool vacio = true;
			for (int i = 0; i < 480; ++i) {
				salida.push_back(destino[i * 2]);
				vacio &= destino[i * 2] == 0;
			}
			cortes += bloque > 20 && vacio;
			if (salida.size() > 480000)
				salida.erase(salida.begin(), salida.begin() + 240000);
		}
		std::printf("reloj %+.1f %%: %d cortes, mayor salto %.4f\n", (error - 1) * 100, cortes, salto(salida));
		COMPROBAR(cortes == 0 && salto(salida) < 0.02);
	}
}

void tonoEn(const QString &ruta, const QString &expresion, const QString &color)
{
	COMPROBAR(hecho(QString::fromUtf8(FFMPEG),
					{u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s, u"color=%1:s=320x180:r=30:d=30"_s.arg(color),
					 u"-f"_s, u"lavfi"_s, u"-i"_s, u"aevalsrc=%1:s=48000:d=30"_s.arg(expresion), u"-pix_fmt"_s,
					 u"yuv420p"_s, u"-c:a"_s, u"aac"_s, u"-b:a"_s, u"192k"_s, ruta}));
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
		std::this_thread::sleep_for(std::chrono::seconds(170));
		std::printf("La prueba no termina; la última comprobación fue la de la línea %d\n", ultimaLinea.load());
		std::_Exit(4);
	}).detach();

	probarTiemposDeVigilancia();
	probarDeriva();

	QTemporaryDir temporal;
	const QString base = temporal.path();
	tonoEn(base + u"/tono.mp4"_s, u"0.25*sin(440*2*PI*t)|0.25*sin(440*2*PI*t)"_s, u"0x00c800"_s);
	tonoEn(base + u"/izquierda.mp4"_s, u"0.25*sin(550*2*PI*t)|0"_s, u"0x0000dc"_s);
	tonoEn(base + u"/himno.wav.mp4"_s, u"0.25*sin(700*2*PI*t)|0.25*sin(700*2*PI*t)"_s, u"black"_s);
	COMPROBAR(hecho(QString::fromUtf8(FFMPEG),
					{u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s,
					 u"aevalsrc=0.25*sin(700*2*PI*t)|0.25*sin(700*2*PI*t):s=48000:d=30"_s, base + u"/himno.wav"_s}));
	// Negro y callado el primer segundo; después, blanco y sonando.
	COMPROBAR(hecho(QString::fromUtf8(FFMPEG),
					{u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s,
					 u"color=black:s=320x180:r=30:d=6,drawbox=c=white:t=fill:enable='gte(t,1)'"_s, u"-f"_s, u"lavfi"_s,
					 u"-i"_s, u"aevalsrc='0.25*sin(900*2*PI*t)*gte(t,1)':s=48000:d=6"_s, u"-pix_fmt"_s, u"yuv420p"_s,
					 u"-c:a"_s, u"aac"_s, base + u"/destello.mp4"_s}));

	Ids ids;
	{
		Proyecto proyecto;
		const auto poner = [&](const QString &nombre, TipoContenido tipo, const QString &dato) {
			Entrada e = entrada(nombre, tipo, dato);
			e.contenido.audio = true;
			return proyecto.agregar(e);
		};
		ids.tono = poner(u"Video"_s, TipoContenido::Video, base + u"/tono.mp4"_s);
		ids.izquierda = poner(u"Video izquierdo"_s, TipoContenido::Video, base + u"/izquierda.mp4"_s);
		ids.himno = poner(u"Himno"_s, TipoContenido::Audio, base + u"/himno.wav"_s);
		ids.consola = poner(u"Consola"_s, TipoContenido::EntradaAudio, ENTRADA);
		ids.destello = poner(u"Destello"_s, TipoContenido::Video, base + u"/destello.mp4"_s);
		proyecto.ponerMesa(ids.consola);
		// Sin elegir dispositivo: no se abre ninguna cámara.
		Entrada camara = entrada(u"Cámara"_s, TipoContenido::Camara, QString());
		camara.contenido.audio = false;
		ids.camara = proyecto.agregar(camara);
		COMPROBAR(Almacen::guardar(proyecto, base + u"/audio.proyecto"_s).correcto);
	}

	QString motivo;
	OpcionesMotor opciones{base + u"/motor"_s, false};
	opciones.crearAparato = [] { return std::make_unique<AparatoFalso>(); };
	opciones.idRealDeSalida = [](const QString &id) {
		QMutexLocker b(&aparatos.mutex);
		return id == u"default"_s ? aparatos.predeterminado : id;
	};
	opciones.tipoEntrada = u"prueba_entrada"_s;
	opciones.entradasPresentes = [] {
		QMutexLocker b(&aparatos.mutex);
		return QStringList(aparatos.presentes.begin(), aparatos.presentes.end());
	};
	opciones.vigilancia = {1000, 800, 1500};
	std::unique_ptr<Motor> motor = Motor::iniciar(opciones, &motivo);
	if (!motor) {
		std::printf("No arranca el motor: %s\n", qPrintable(motivo));
		return 1;
	}
	registrarFalsa();
	obs_add_raw_audio_callback(0, nullptr, Mezcla::recibir, &mezcla);
	{
		Programa p(*motor, base + u"/configuracion"_s);
		p.ventana->resize(1440, 900);
		p.ventana->abrirRuta(base + u"/audio.proyecto"_s);
		Configuracion c = p.ventana->configuracion();
		c.salidaMesa = HACIA;
		c.escucha = FONOS;
		COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
		esperar(500);
		COMPROBAR(p.proyecto().entradas().size() == 6);

		// La consola calla mientras se miden las demás cosas.
		aparatos.poner(Modo::Ruido);
		probarMezclador(*motor, p, ids);
		probarRetraso(p, ids);
		probarRecorridos(*motor, p, ids, base);
		probarVigilancia(*motor, p, ids);
		probarAntes(p, ids);
		probarSuaves(*motor, p, ids);
		probarSincronia(*motor, p, ids, base);
		probarGeneralSilenciado(p, ids);
		probarTiraDeCamara(p, ids);
		probarSelectores(p, ids);
		probarSinSalida(p, ids);
		probarAcople(*motor, p, ids);
		probarLento(*motor, p, ids);

		// El pie del mezclador, solo si sobra sitio.
		auto *pie = en<QLabel>(p.ventana.get(), "pieMezclador");
		// Más alta que la pantalla, que es lo único que deja sitio con tantas tiras.
		p.ventana->setFixedSize(1440, 1300);
		esperar(200);
		COMPROBAR(pie->isVisibleTo(p.ventana.get()));
		p.ventana->setMinimumSize(0, 0);
		p.ventana->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
		p.ventana->resize(1366, 768);
		lanzarId(p, ids.tono);
		p.ventana->sesion().lanzar(ids.himno);
		aparatos.poner(Modo::Tono);
		esperar(1500);
		foto(p.ventana.get(), "mezclador-1366x768");
		COMPROBAR(!pie->isVisibleTo(p.ventana.get()));
		// Una fila entera de recuadros, con sus dos filas de botones, a la vista.
		auto *recuadro = p.recuadro(u"Video"_s);
		QWidget *vista = recuadro->parentWidget()->parentWidget();
		const int fondo = recuadro->mapTo(vista, QPoint(0, recuadro->height())).y();
		std::printf("a 1366x768 el recuadro acaba en %d de %d\n", fondo, vista->height());
		COMPROBAR(fondo <= vista->height());
		// Y tres tiras completas.
		int enteras = 0;
		for (QFrame *f : p.ventana->findChildren<QFrame *>(u"tira"_s)) {
			QWidget *zona = f->parentWidget()->parentWidget();
			enteras += f->isVisibleTo(p.ventana.get()) && f->mapTo(zona, QPoint(0, f->height())).y() <= zona->height();
		}
		std::printf("a 1366x768 caben %d tiras enteras\n", enteras);
		COMPROBAR(enteras >= 3);
		COMPROBAR(p.ventana->width() == 1366 && p.ventana->height() == 768);
		en<QPushButton>(p.ventana.get(), "plegarMezclador")->click();
		foto(p.ventana.get(), "mezclador-plegado");
		COMPROBAR(en<QFrame>(p.ventana.get(), "mezclador")->width() < 50);
		p.abrir();
		COMPROBAR(en<QFrame>(p.ventana.get(), "mezclador")->width() < 50);
	}
	obs_remove_raw_audio_callback(0, Mezcla::recibir, &mezcla);
	// Un controlador colgado al cerrar tampoco detiene la salida del programa.
	aparatos.cerrarMs = 6000;
	QElapsedTimer cierre;
	cierre.start();
	motor.reset();
	std::printf("el motor se cierra en %lld ms\n", cierre.elapsed());
	COMPROBAR(cierre.elapsed() < 4000);
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
