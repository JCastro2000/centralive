// Parte del manejo de libobs sigue el de OBS (frontend/, GPLv2 o posterior).

#include "motor.h"
#include "tipos.h"
#include "clave.h"
#include "pantallas.h"
#include "rotulo.h"

#include "internos.h"

#include <cstring>
#include <share.h>
#define NOMINMAX
#include <windows.h>
#include <graphics/graphics.h>
#include <util/base.h>
#include <util/platform.h>

#include <QColor>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QUrl>
#include <QUuid>

#include <algorithm>
#include <cstdio>

using namespace Qt::StringLiterals;

namespace {

// Resolución de base: las escenas y las composiciones se arman a este tamaño.
uint32_t ancho = 1920;
uint32_t alto = 1080;
// Solo los módulos necesarios: ninguno de interfaz ni que descargue nada.
constexpr const char *modulos[] = {"image-source", "obs-text",    "obs-ffmpeg", "win-dshow",
								   "win-wasapi",   "obs-filters", "obs-transitions", "obs-x264",
								   "obs-nvenc",    "obs-outputs"};

FILE *registro = nullptr;
QMutex mutexRegistro;
QList<QByteArray> secretosRegistro;

// El módulo del navegador solo cuenta en el registro que el proceso de una página se
// cerró, con el nombre de su fuente. Llega por un hilo de Chromium.
QMutex mutexCaidas;
QStringList paginasCaidas;

void anotar(int nivel, const char *formato, va_list args, void *)
{
	if (std::strstr(formato, "Webpage has crashed")) {
		va_list copia;
		va_copy(copia, args);
		const char *nombre = va_arg(copia, const char *);
		const QMutexLocker bloqueo(&mutexCaidas);
		paginasCaidas.append(QString::fromUtf8(nombre));
		va_end(copia);
	}
	if (nivel > LOG_INFO)
		return;
	QMutexLocker bloqueo(&mutexRegistro);
	if (!registro)
		return;
	va_list copia;
	va_copy(copia, args);
	const int largo = std::vsnprintf(nullptr, 0, formato, copia);
	va_end(copia);
	if (largo < 0)
		return;
	QByteArray linea(largo, '\0');
	std::vsnprintf(linea.data(), size_t(largo) + 1, formato, args);
	for (const QByteArray &secreto : secretosRegistro)
		linea.replace(secreto, "****");
	if (linea.contains("://") || linea.contains('=')) {
		static const QRegularExpression usuario(u"://[^/\\s'\"]*@"_s);
		static const QRegularExpression parametro(
			u"((?<=[?&/;])(token|password|passphrase|pass|pwd|key|auth|secret)|passphrase)=[^&\\s'\"]+"_s,
			QRegularExpression::CaseInsensitiveOption);
		linea = QString::fromUtf8(linea)
					.replace(usuario, u"://****@"_s)
					.replace(parametro, u"\\1=****"_s)
					.toUtf8();
	}
	std::fwrite(linea.constData(), 1, size_t(linea.size()), registro);
	std::fputc('\n', registro);
	std::fflush(registro);
}

obs_source_t *crear(const char *tipo, const QString &nombre, obs_data_t *datos)
{
	const char *version = obs_get_latest_input_type_id(tipo);
	obs_source_t *source = obs_source_create_private(version ? version : tipo, utf8(nombre).constData(), datos);
	obs_data_release(datos);
	return source;
}

// Colores de libobs: ABGR.
long long colorObs(const QColor &color)
{
	return 0xFF000000LL | (color.blue() << 16) | (color.green() << 8) | color.red();
}

obs_source_t *crearColor(const QString &nombre, const QColor &color)
{
	obs_data_t *datos = obs_data_create();
	obs_data_set_int(datos, "color", colorObs(color));
	obs_data_set_int(datos, "width", ancho);
	obs_data_set_int(datos, "height", alto);
	return crear("color_source", nombre, datos);
}

obs_source_t *crearTexto(const QString &nombre, const QString &texto, const QJsonObject &ajustes, int tamano)
{
	obs_data_t *datos = obs_data_create();
	obs_data_set_string(datos, "text", utf8(texto).constData());
	obs_data_t *letra = obs_data_create();
	obs_data_set_string(letra, "face", "Segoe UI");
	obs_data_set_int(letra, "size", tamano);
	obs_data_set_int(letra, "flags", 1); // Negrita.
	obs_data_set_obj(datos, "font", letra);
	obs_data_release(letra);
	obs_data_set_bool(datos, "extents", true);
	obs_data_set_bool(datos, "extents_wrap", true);
	obs_data_set_int(datos, "extents_cx", ancho);
	obs_data_set_int(datos, "extents_cy", alto);
	obs_data_set_string(datos, "align", "center");
	obs_data_set_string(datos, "valign", "center");
	obs_data_t *propios = aDatos(ajustes);
	obs_data_apply(datos, propios);
	obs_data_release(propios);
	return crear("text_gdiplus", nombre, datos);
}

} // namespace

// Lo que se oye de una fuente. Lo escribe el hilo de audio.
struct Toma {
	Bus *mesa;
	Bus *audifonos;
	const QElapsedTimer *reloj;
	std::atomic<float> picoMedidor = 0;
	std::atomic<float> picoSenal = 0; // Sin volumen: para la vigilancia.
	std::atomic<bool> llego = false;
	std::atomic<float> ganancia = 1; // La que se oye, para el medidor.
	std::atomic<qint64> saturo = -10000;

	static void maximo(std::atomic<float> &donde, float valor)
	{
		float antes = donde.load();
		while (valor > antes && !donde.compare_exchange_weak(antes, valor))
			;
	}
	static void recibir(void *param, obs_source_t *, const struct audio_data *datos, bool)
	{
		auto *toma = static_cast<Toma *>(param);
		const float *izquierda = reinterpret_cast<const float *>(datos->data[0]);
		// Con la mezcla en mono, los demás planos no valen.
		const float *derecha = audio_output_get_channels(obs_get_audio()) > 1 && datos->data[1]
								   ? reinterpret_cast<const float *>(datos->data[1])
								   : izquierda;
		if (!izquierda || !datos->frames)
			return;
		float pico = 0;
		for (uint32_t i = 0; i < datos->frames; ++i)
			pico = std::max({pico, std::abs(izquierda[i]), std::abs(derecha[i])});
		maximo(toma->picoMedidor, pico);
		maximo(toma->picoSenal, pico);
		toma->llego = true;
		if (pico * toma->ganancia >= 0.99f)
			toma->saturo = toma->reloj->elapsed();
		const int hz = int(audio_output_get_sample_rate(obs_get_audio()));
		toma->mesa->entregar(toma, izquierda, derecha, datos->frames, hz);
		toma->audifonos->entregar(toma, izquierda, derecha, datos->frames, hz);
	}
};

namespace {

bool soportado(TipoContenido tipo)
{
	switch (tipo) {
	case TipoContenido::Camara:
	case TipoContenido::Video:
	case TipoContenido::Audio:
	case TipoContenido::Imagen:
	case TipoContenido::Color:
	case TipoContenido::Texto:
	case TipoContenido::Fotos:
	case TipoContenido::Lista:
	case TipoContenido::CuentaRegresiva:
	case TipoContenido::Reloj:
	case TipoContenido::Titulo:
	case TipoContenido::Presentacion:
	case TipoContenido::Pantalla:
	case TipoContenido::Ventana:
	case TipoContenido::EntradaAudio:
	case TipoContenido::CamaraRed:
	case TipoContenido::Himnos:
	case TipoContenido::Web:
		return true;
	default:
		return false;
	}
}

bool esMedio(TipoContenido tipo)
{
	return tipo == TipoContenido::Video || tipo == TipoContenido::Audio || tipo == TipoContenido::Lista;
}

// Los elementos que se pueden enseñar: activos y con su archivo.
QList<Elemento> disponibles(const QList<Elemento> &elementos)
{
	QList<Elemento> lista = elementos;
	for (Elemento &e : lista)
		e.activo = e.activo && QFile::exists(e.ruta);
	return lista;
}

// Texto de reloj y de cuenta regresiva: grande y centrado.
QJsonObject ajustesDeTiempo(const QJsonObject &propios)
{
	QJsonObject a = propios;
	if (!a.contains(u"font"_s))
		a[u"font"_s] = QJsonObject{{u"face"_s, u"Segoe UI"_s}, {u"size"_s, 260}, {u"flags"_s, 1}};
	return a;
}

QString horaDelReloj(const QJsonObject &ajustes)
{
	return QTime::currentTime().toString(ajustes[u"conSegundos"_s].toBool() ? u"H:mm:ss"_s : u"H:mm"_s);
}

// Las piezas de un título sobre fondo transparente: franja de color, nombre y cargo.
void armarTitulo(obs_scene_t *scene, const Contenido &c)
{
	const QList<Persona> lista = personas(c.ajustes);
	const int actual = personaActual(c.ajustes);
	const Persona p = actual < 0 ? Persona() : lista.at(actual);
	const QString plantilla = c.ajustes[u"plantilla"_s].toString(u"franja"_s);
	const QColor color(c.ajustes[u"color"_s].toString(u"#1f3a5f"_s));
	const double ex = ancho / 1920.0, ey = alto / 1080.0;

	const auto poner = [&](obs_source_t *source, const QRect &r) {
		obs_sceneitem_t *item = obs_scene_add(scene, source);
		vec2 posicion = {float(r.x() * ex), float(r.y() * ey)};
		vec2 limites = {float(r.width() * ex), float(r.height() * ey)};
		obs_sceneitem_set_pos(item, &posicion);
		obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_STRETCH);
		obs_sceneitem_set_bounds(item, &limites);
		obs_source_release(source);
	};
	const auto texto = [&](const QString &que, const QRect &r, int tamano, const QString &alineado) {
		if (que.isEmpty())
			return;
		QJsonObject a{{u"extents_cx"_s, qRound(r.width() * ex)},
					  {u"extents_cy"_s, qRound(r.height() * ey)},
					  {u"align"_s, alineado},
					  {u"font"_s, QJsonObject{{u"face"_s, c.ajustes[u"letra"_s].toString(u"Segoe UI"_s)},
											  {u"size"_s, qRound(tamano * ey)},
											  {u"flags"_s, 1}}}};
		poner(crearTexto(u"titulo"_s, que, a, tamano), r);
	};
	const auto franja = [&](const QRect &r) { poner(crearColor(u"franja"_s, color), r); };

	if (plantilla == u"centrado"_s) {
		texto(p.nombre, {60, 420, 1800, 130}, 96, u"center"_s);
		texto(p.cargo, {60, 570, 1800, 90}, 56, u"center"_s);
	} else if (plantilla == u"lateral"_s) {
		franja({0, 0, 640, 1080});
		texto(p.nombre, {40, 380, 560, 180}, 64, u"left"_s);
		texto(p.cargo, {40, 580, 560, 140}, 40, u"left"_s);
	} else {
		franja({80, 810, 1100, 190});
		texto(p.nombre, {120, 816, 1040, 112}, 88, u"left"_s);
		texto(p.cargo, {120, 922, 1040, 74}, 56, u"left"_s);
	}
}

QString nombreTipo(TipoContenido tipo)
{
	switch (tipo) {
	case TipoContenido::Camara:
		return u"Cámara"_s;
	case TipoContenido::Imagen:
		return u"Imagen"_s;
	case TipoContenido::Video:
		return u"Video"_s;
	case TipoContenido::Audio:
		return u"Audio"_s;
	case TipoContenido::Himnos: return u"Himnos"_s;
	case TipoContenido::Fotos: return u"Fotos en secuencia"_s;
	case TipoContenido::Lista: return u"Lista"_s;
	case TipoContenido::Pantalla: return u"Pantalla"_s;
	case TipoContenido::Ventana: return u"Ventana"_s;
	case TipoContenido::Web: return u"Página web"_s;
	case TipoContenido::CuentaRegresiva: return u"Cuenta regresiva"_s;
	case TipoContenido::Reloj: return u"Reloj"_s;
	case TipoContenido::Titulo: return u"Título"_s;
	case TipoContenido::Presentacion: return u"Presentación"_s;
	case TipoContenido::CamaraRed: return u"Cámara por red"_s;
	case TipoContenido::EntradaAudio: return u"Entrada de audio"_s;
	default: return u"Entrada"_s;
	}
}

// Ajustes de un medio. El módulo no debe decidir cuándo reproducir ni cerrar.
obs_data_t *ajustesMedio(const Contenido &contenido)
{
	obs_data_t *datos = aDatos(contenido.ajustes);
	obs_data_set_bool(datos, "is_local_file", true);
	obs_data_set_string(datos, "local_file", utf8(contenido.dato).constData());
	obs_data_set_bool(datos, "restart_on_activate", false);
	obs_data_set_bool(datos, "close_when_inactive", false);
	obs_data_set_bool(datos, "clear_on_media_end", false);
	// Con un trozo elegido el bucle lo hace el programa.
	obs_data_set_bool(datos, "looping", contenido.repetir && !contenido.inicioMs && !contenido.finMs);
	return datos;
}

struct Puesta {
	QUuid clave;
	QRect rectangulo;
	QMargins recorte;
	bool visible;
	TipoContenido tipo;
	int giro;
	bool volteoHorizontal;
	bool volteoVertical;
	bool estirar;
};

void colocar(obs_sceneitem_t *item, const Puesta &puesta)
{
	// Por el centro, para que gire sobre sí misma.
	vec2 posicion = {puesta.rectangulo.x() + puesta.rectangulo.width() / 2.0f,
					 puesta.rectangulo.y() + puesta.rectangulo.height() / 2.0f};
	vec2 volteo = {puesta.volteoHorizontal ? -1.0f : 1.0f, puesta.volteoVertical ? -1.0f : 1.0f};
	vec2 limites = {float(puesta.rectangulo.width()), float(puesta.rectangulo.height())};
	// Todo junto, para que no se dibuje a medias.
	obs_sceneitem_defer_update_begin(item);
	obs_sceneitem_set_alignment(item, OBS_ALIGN_CENTER);
	obs_sceneitem_set_pos(item, &posicion);
	obs_sceneitem_set_rot(item, float(puesta.giro));
	obs_sceneitem_set_scale(item, &volteo);
	obs_sceneitem_set_bounds_type(item, puesta.tipo == TipoContenido::Color || puesta.estirar
											? OBS_BOUNDS_STRETCH
											: OBS_BOUNDS_SCALE_INNER);
	obs_sceneitem_set_bounds(item, &limites);
	obs_sceneitem_set_bounds_alignment(item, OBS_ALIGN_CENTER);
	obs_sceneitem_crop recorte = {puesta.recorte.left(), puesta.recorte.top(), puesta.recorte.right(),
								  puesta.recorte.bottom()};
	obs_sceneitem_set_crop(item, &recorte);
	obs_sceneitem_set_visible(item, puesta.visible);
	obs_sceneitem_defer_update_end(item);
}

// Las composiciones se guardan en coordenadas de 1920x1080.
QRect aBase(const QRect &r)
{
	const double x = ancho / 1920.0;
	const double y = alto / 1080.0;
	return {qRound(r.x() * x), qRound(r.y() * y), qRound(r.width() * x), qRound(r.height() * y)};
}

} // namespace

void tamanoBase(uint32_t nuevoAncho, uint32_t nuevoAlto)
{
	ancho = nuevoAncho;
	alto = nuevoAlto;
}

std::unique_ptr<Motor> Motor::iniciar(const OpcionesMotor &opciones, QString *motivo)
{
	std::unique_ptr<Motor> motor(new Motor);
	if (!motor->arrancar(opciones, motivo))
		return nullptr;
	return motor;
}

bool Motor::arrancar(const OpcionesMotor &opciones, QString *motivo)
{
	const auto fallo = [motivo](const QString &texto) {
		if (motivo)
			*motivo = texto;
		return false;
	};
	escuchar_ = opciones.escuchar;
	crearAparato_ = opciones.crearAparato ? opciones.crearAparato
					: opciones.escuchar   ? CrearAparato(crearWasapi)
										  : CrearAparato();
	tipoEntrada_ = opciones.tipoEntrada;
	tipoCamaraVirtual_ = opciones.tipoCamaraVirtual;
	carpetaNavegador_ = opciones.carpetaNavegador;
	segundosPorMinuto_ = opciones.segundosPorMinutoDeDivision;
	consultas_ = std::make_unique<Consultas>(
		opciones.entradasPresentes ? opciones.entradasPresentes : entradasWasapi,
		opciones.idRealDeSalida ? opciones.idRealDeSalida : idRealDeSalida);
	vigilancia_.ponerTiempos(opciones.vigilancia);
	const QString configuracion = QDir(opciones.configuracion).absolutePath();
	carpetaMotor_ = configuracion;
	if (!QDir().mkpath(configuracion + u"/modulos"_s))
		return fallo(u"No se pudo crear la carpeta de configuración."_s);
	// Se puede leer con el programa abierto, que es cuando hace falta.
	// Se guarda el de la vez anterior: si algo falló, es el que interesa.
	QFile::remove(configuracion + u"/registro.anterior.log"_s);
	QFile::rename(configuracion + u"/registro.log"_s, configuracion + u"/registro.anterior.log"_s);
	registro = _wfsopen(reinterpret_cast<const wchar_t *>((configuracion + u"/registro.log"_s).utf16()), L"w",
						_SH_DENYWR);
	base_set_log_handler(anotar, nullptr);

	// libobs busca sus datos a partir de la carpeta actual.
	const QString programa = QCoreApplication::applicationDirPath();
	QDir::setCurrent(programa);

	if (!obs_startup("es-ES", utf8(configuracion + u"/modulos"_s).constData(), nullptr))
		return fallo(u"El motor de OBS no arrancó."_s);
	iniciado_ = true;

	if (const QString error = ponerVideo(config_); !error.isEmpty())
		return fallo(error);
	if (const QString error = ponerAudio(config_); !error.isEmpty())
		return fallo(error);

	const QString core = QDir::cleanPath(programa + u"/../../core"_s);
	for (const char *nombre : modulos) {
		const QString base = core + u'/' + QLatin1StringView(nombre);
		obs_module_t *modulo = nullptr;
		const QString dll = base + u'/' + QLatin1StringView(nombre) + u".dll"_s;
		if (obs_open_module(&modulo, utf8(dll).constData(), utf8(base + u"/data"_s).constData()) !=
				MODULE_SUCCESS ||
			!obs_init_module(modulo)) {
			// Sin NVIDIA no hay NVENC, y no pasa nada.
			if (qstrcmp(nombre, "obs-nvenc") != 0)
				return fallo(u"No se pudo cargar el módulo «%1»."_s.arg(QLatin1StringView(nombre)));
		}
	}
	registrarServicio();
	registrarCapturas();
	registrarFundido();
	registrarFuenteDeImagen();
	obs_post_load_modules();

	tiempo_.start();
	obs_add_raw_audio_callback(0, nullptr, oirMezcla, this);
	reloj_.setTimerType(Qt::PreciseTimer);
	reloj_.setInterval(20);
	QObject::connect(&reloj_, &QTimer::timeout, &reloj_, [this] {
		QElapsedTimer dura;
		dura.start();
		pulso();
		pulsoMasLargo_ = std::max(pulsoMasLargo_, dura.elapsed());
	});
	reloj_.start();
	return true;
}

// Una vez, al abrir el primer proyecto, y aparte: no puede demorar el arranque.
void Motor::limpiarPdfViejos()
{
	if (limpieza_.joinable())
		return;
	QStringList usados;
	const auto anotar = [&usados](const Contenido &c) {
		if (c.tipo == TipoContenido::Presentacion)
			usados.append(c.dato);
	};
	for (const Entrada &entrada : sesion_->proyecto().entradas()) {
		anotar(entrada.contenido);
		for (const Pieza &pieza : entrada.piezas)
			anotar(pieza.contenido);
	}
	limpieza_ = std::thread([this, usados, carpeta = carpetaMotor_ + u"/pdf"_s] {
		ConversionPdf::limpiar(carpeta, usados, pararLimpieza_);
	});
}

Motor::~Motor()
{
	reloj_.stop();
	pararLimpieza_ = true;
	if (limpieza_.joinable())
		limpieza_.join();
	if (iniciado_) {
		soltarExtras();
		detenerTransmision();
		detenerGrabacion();
		if (remux_.joinable())
			remux_.join();
		usar(nullptr);
		obs_remove_raw_audio_callback(0, oirMezcla, this);
		salidaMesa_.salida.reset();
		salidaAudifonos_.salida.reset();
		obs_enter_graphics();
		avisoEnSala_.soltar();
		obs_leave_graphics();
		soltarTapas();
		for (SalidaMotor &salida : salidas_)
			soltarSalida(salida);
		salidas_.clear();
		// Destruir una fuente puede soltar otras, y las capturas terminan de liberarse en el
		// hilo de gráficos: todo eso tiene que pasar antes de apagar.
		while (obs_wait_for_destroy_queue())
			;
		obs_queue_task(OBS_TASK_GRAPHICS, [](void *) {}, nullptr, true);
		obs_shutdown();
		// El módulo del navegador ya está descargado en orden.
		if (const HMODULE guarda = GetModuleHandleW(L"salida_navegador.dll"))
			if (const auto desarmar = GetProcAddress(guarda, "desarmarSalidaNavegador"))
				reinterpret_cast<void (*)()>(desarmar)();
	}
	base_set_log_handler(nullptr, nullptr);
	QMutexLocker bloqueo(&mutexRegistro);
	if (registro)
		std::fclose(registro);
	registro = nullptr;
	secretosRegistro.clear();
}

Motor::SalidaMotor Motor::crearSalida(const QUuid &id, const QString &nombre)
{
	SalidaMotor salida;
	if (id == Salidas::youtube) {
		salida.canvas = obs_get_main_canvas();
	} else {
		obs_video_info video = {};
		obs_get_video_info(&video);
		// Sin ACTIVATE ni MIX_AUDIO: lo que se ve aquí no entra en la mezcla de YouTube.
		salida.canvas = obs_canvas_create(utf8(nombre).constData(), &video, EPHEMERAL);
	}
	ponerTipo(id, salida);
	// La letra va en su propio canal, encima de la imagen.
	salida.letra.transicion = obs_source_create_private("fade_transition", "letra", nullptr);
	obs_transition_set_size(salida.letra.transicion, ancho, alto);
	obs_canvas_set_channel(salida.canvas, 1, salida.letra.transicion);
	return salida;
}

void Motor::soltarSalida(SalidaMotor &salida)
{
	obs_canvas_set_channel(salida.canvas, 1, nullptr);
	obs_transition_clear(salida.letra.transicion);
	soltarRotulo(salida.letra);
	obs_source_release(salida.letra.transicion);
	obs_canvas_set_channel(salida.canvas, 0, nullptr);
	obs_transition_clear(salida.transicion);
	obs_source_release(salida.transicion);
	obs_source_release(salida.actual);
	if (!(obs_canvas_get_flags(salida.canvas) & MAIN))
		obs_canvas_remove(salida.canvas);
	obs_canvas_release(salida.canvas);
}

void Motor::sincronizarSalidas()
{
	const Proyecto &proyecto = sesion_->proyecto();
	QMutexLocker bloqueo(&mutex_);
	QHash<QUuid, SalidaMotor> quedan = salidas_;
	bloqueo.unlock();
	// Crear y soltar usa el hilo de gráficos, que a su vez puede pedir el mutex.
	QList<SalidaMotor> sobran;
	for (const QUuid &id : quedan.keys())
		if (!proyecto.buscarSalida(id) && id != Salidas::retorno)
			sobran.append(quedan.take(id));
	for (const Salida &salida : proyecto.salidas())
		if (!quedan.contains(salida.id))
			quedan.insert(salida.id, crearSalida(salida.id, salida.nombre));
	bloqueo.relock();
	salidas_ = quedan;
	bloqueo.unlock();
	// La cámara virtual no puede seguir mirando un lienzo que se va.
	if (camaraVirtual_ && !proyecto.buscarSalida(salidaVirtual_))
		detenerCamaraVirtual();
	for (SalidaMotor &salida : sobran)
		soltarSalida(salida);
}

void Motor::ponerTipo(const QUuid &id, SalidaMotor &salida)
{
	// El retorno cambia con la transición de la Sala.
	const QUuid deQuien = id == Salidas::retorno ? Salidas::sala : id;
	const QJsonObject elegida = config_.transiciones.value(deQuien.toString(QUuid::WithoutBraces)).toObject();
	QString tipo = elegida.value(u"tipo"_s).toString(u"fade_transition"_s);
	salida.tipo = tipo == u"cut_transition"_s ? Transicion::Corte : Transicion::Fundido;
	salida.duracionMs = std::clamp(elegida.value(u"ms"_s).toInt(duracionPredeterminadaMs), 50, 10000);
	if (salida.tipo == Transicion::Corte)
		tipo = u"fade_transition"_s;

	obs_source_t *antes = salida.transicion;
	if (antes && tipo == QString::fromUtf8(obs_source_get_unversioned_id(antes)))
		return;
	const char *version = obs_get_latest_input_type_id(utf8(tipo).constData());
	salida.transicion = obs_source_create_private(version ? version : utf8(tipo).constData(), "transición", nullptr);
	obs_transition_set_size(salida.transicion, ancho, alto);
	obs_transition_set(salida.transicion, salida.actual);
	obs_canvas_set_channel(salida.canvas, 0, salida.transicion);
	if (antes) {
		obs_transition_clear(antes);
		obs_source_release(antes);
	}
}

obs_source_t *Motor::fuenteTapa(const QUuid &salida, Tapa tapa)
{
	const QString ruta = tapa == Tapa::Logo
							 ? config_.logos.value(salida.toString(QUuid::WithoutBraces)).toString()
							 : carpetaMotor_ + u"/imagen de prueba.png"_s;
	// Una escena para que la imagen se ajuste a la salida sea cual sea su tamaño.
	const QUuid clave = QUuid::createUuidV5(salida, QString::number(int(tapa)));
	if (obs_source_t *hecha = fuentesTapa_.value(clave))
		return hecha;
	if (tapa == Tapa::Prueba)
		imagenDePrueba(ancho, alto).save(ruta);
	obs_scene_t *escena = obs_scene_create_private("tapa");
	obs_data_t *datos = obs_data_create();
	obs_data_set_string(datos, "file", utf8(ruta).constData());
	obs_source_t *imagen = crear("image_source", u"tapa"_s, datos);
	obs_sceneitem_t *item = obs_scene_add(escena, imagen);
	vec2 centro = {0, 0};
	vec2 limites = {float(ancho), float(alto)};
	obs_sceneitem_set_pos(item, &centro);
	obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_SCALE_INNER);
	obs_sceneitem_set_bounds(item, &limites);
	obs_sceneitem_set_bounds_alignment(item, OBS_ALIGN_CENTER);
	obs_source_release(imagen);
	fuentesTapa_.insert(clave, obs_scene_get_source(escena));
	return obs_scene_get_source(escena);
}

void Motor::soltarTapas()
{
	for (obs_source_t *fuente : fuentesTapa_)
		obs_source_release(fuente);
	fuentesTapa_.clear();
}

void Motor::ponerTapa(const QUuid &salida, Tapa tapa)
{
	if (this->tapa(salida) == tapa)
		return;
	tapas_[salida] = tapa;
	aplicar();
	if (alCambiar)
		alCambiar();
}

void Motor::usar(Sesion *sesion)
{
	if (sesion_) {
		sesion_->alCambiar = nullptr;
		sesion_->alReproducir = nullptr;
		sesion_->alRelanzar = nullptr;
	}
	for (const Canal &canal : std::as_const(canales_))
		obs_set_output_source(canal.canal, nullptr);
	canales_.clear();
	{
		QMutexLocker bloqueo(&mutex_);
		obs_source_t *previo = previo_;
		previo_ = nullptr;
		bloqueo.unlock();
		obs_source_release(previo);
	}
	for (SalidaMotor &salida : salidas_) {
		obs_transition_set(salida.transicion, nullptr);
		obs_source_release(salida.actual);
		salida.actual = nullptr;
		obs_transition_set(salida.letra.transicion, nullptr);
		soltarRotulo(salida.letra);
	}
	for (Escena &escena : escenas_) {
		soltarDibujo(escena.entrada.id);
		soltarEscena(escena);
	}
	escenas_.clear();
	dibujadas_.clear();
	editar(nullptr);
	soltarSobrantes();

	{
		QMutexLocker bloqueo(&mutex_);
		retornoEspejo_ = true;
		retornoSeparado_ = false;
	}
	retornoIgualEn_ = -1;

	sesion_ = sesion;
	if (!sesion_)
		return;
	sesion_->alReproducir = [this](const QUuid &id, Orden o) { orden(id, o); };
	sesion_->alRelanzar = [this](const QUuid &id) { return rebobinarSiTermino(id); };
	sesion_->alCambiar = [this] {
		aplicar();
		if (alCambiar)
			alCambiar();
	};
	sincronizar();
	if (sesion_)
		limpiarPdfViejos();
}

void Motor::sincronizar()
{
	if (!sesion_)
		return;
	sincronizarSalidas();
	const Proyecto &proyecto = sesion_->proyecto();

	for (const QUuid &id : escenas_.keys()) {
		if (!proyecto.buscar(id)) {
			soltarDibujo(id);
			soltarEscena(escenas_[id]);
			escenas_.remove(id);
		}
	}
	for (const Entrada &entrada : proyecto.entradas()) {
		Escena &escena = escenas_[entrada.id];
		if (escena.scene && escena.entrada == entrada)
			continue;
		const Entrada antes = escena.entrada;
		const QList<QUuid> clavesAntes = escena.claves;
		const bool existia = escena.scene;
		escena.entrada = entrada;
		construirEscena(escena);
		++escena.version;
		// Lo que se agrega o se vuelve a ver en una composición al aire se pone en marcha.
		if (!existia || entrada.contenido.tipo != TipoContenido::Composicion ||
			!entrada.reproduccion.empezarAlLanzar)
			continue;
		for (qsizetype i = 0; i < escena.claves.size(); ++i) {
			const QUuid clave = escena.claves.at(i);
			const bool estaba = clavesAntes.contains(clave) &&
								std::ranges::any_of(antes.piezas, [&](const Pieza &p) {
									return p.id == entrada.piezas.at(i).id && p.visible;
								});
			const auto f = fuentes_.find(clave);
			if (!estaba && entrada.piezas.at(i).visible && f != fuentes_.end() && f->seReproduce())
				f->reanudar = true;
		}
	}
	soltarSobrantes();
	aplicar();

	// Activar «repetir» en algo que ya terminó al aire lo vuelve a poner en marcha.
	for (const Escena &escena : escenas_) {
		if (!enUso(escena.entrada.id))
			continue;
		for (const QUuid &clave : escena.claves) {
			const auto f = fuentes_.find(clave);
			if (f != fuentes_.end() && f->reanudar) {
				f->reanudar = false;
				reproducirFuente(*f);
			}
		}
	}
	for (Fuente &f : fuentes_)
		f.reanudar = false;
}

QUuid Motor::prepararFuente(const QUuid &id, const Contenido &pedido, const QString &nombre, bool edicion)
{
	// Una cámara no se puede abrir dos veces: se comparte por dispositivo.
	// Una cámara, USB o por red, se abre una sola vez aunque la usen varias entradas:
	// muchas no admiten dos conexiones.
	const bool camara = (pedido.tipo == TipoContenido::Camara || pedido.tipo == TipoContenido::CamaraRed) &&
						!pedido.dato.isEmpty();
	const QUuid clave = camara    ? QUuid::createUuidV5(Salidas::youtube, pedido.dato + u'|' +
																		 pedido.ajustes[u"usuario"_s].toString() +
																		 pedido.ajustes[u"clave"_s].toString() +
																		 pedido.ajustes[u"secretos"_s].toString())
						: edicion ? QUuid::createUuidV5(Salidas::sala, id.toString())
								  : id;
	// Una cámara que está al aire no se toca desde el editor: se enseña como está.
	if (edicion && camara && fuentes_.contains(clave) && fuenteEnUso(clave))
		return clave;
	Contenido contenido = pedido;
	if (edicion && esMedio(contenido.tipo)) {
		contenido.repetir = true;
		contenido.audio = false;
	}
	bool seguia = false;
	auto it = fuentes_.find(clave);
	if (it != fuentes_.end()) {
		const Contenido &antes = it->contenido;
		const bool otraRed = contenido.tipo == TipoContenido::CamaraRed && antes.ajustes != contenido.ajustes;
		if (antes.tipo == contenido.tipo && !otraRed &&
			(antes.dato == contenido.dato || contenido.tipo == TipoContenido::Texto)) {
			if (antes != contenido)
				configurarFuente(*it, contenido);
			return clave;
		}
		// Cambió el archivo: se abre de nuevo. La escena vieja conserva la suya hasta rehacerse.
		seguia = it->quiere;
		soltarFuente(*it);
		fuentes_.erase(it);
	}

	Fuente fuente;
	fuente.contenido = contenido;
	fuente.esMedio = esMedio(contenido.tipo);
	fuente.propio = contenido.tipo == TipoContenido::Fotos || contenido.tipo == TipoContenido::CuentaRegresiva;
	fuente.preparada = fuente.propio;
	// Si lo que se cambió se estaba reproduciendo, lo nuevo también.
	fuente.deEdicion = edicion && !camara;
	fuente.quiere = (seguia || (fuente.deEdicion && fuente.esMedio)) && fuente.seReproduce();
	fuente.faltaba = esArchivo(contenido.tipo) && !QFile::exists(contenido.dato);
	fuente.creada.start();
	const bool sinElegir = contenido.dato.isEmpty() &&
						   (contenido.tipo == TipoContenido::Camara || esArchivo(contenido.tipo));
	if (!soportado(contenido.tipo) || sinElegir) {
		fuente.source = nullptr;
	} else if (contenido.tipo == TipoContenido::Lista) {
		Contenido primero = contenido;
		fuente.indice = std::max(0, siguienteElemento(disponibles(contenido.elementos), -1, 1, false));
		primero.dato = contenido.elementos.value(fuente.indice).ruta;
		primero.repetir = false;
		primero.inicioMs = primero.finMs = 0;
		fuente.puesto = primero.dato;
		fuente.source = crear("ffmpeg_source", nombre, ajustesMedio(primero));
		obs_source_inc_showing(fuente.source);
	} else if (contenido.tipo == TipoContenido::Fotos || contenido.tipo == TipoContenido::Presentacion) {
		fuente.source = crear("fade_transition", nombre, obs_data_create());
		if (fuente.source) {
			obs_transition_set_size(fuente.source, ancho, alto);
			obs_transition_set_alignment(fuente.source, OBS_ALIGN_CENTER);
			obs_transition_set_scale_type(fuente.source, OBS_TRANSITION_SCALE_ASPECT);
			if (contenido.tipo == TipoContenido::Fotos)
				ponerElemento(fuente, std::max(0, siguienteElemento(disponibles(contenido.elementos), -1, 1, false)),
							  false);
			else if (QFile::exists(contenido.dato)) {
				std::shared_ptr<ConversionPdf> &conversion = conversiones_[contenido.dato];
				// Si falló o el archivo cambió, se intenta otra vez.
				if (!conversion || conversion->terminada())
					conversion = std::make_shared<ConversionPdf>(contenido.dato, carpetaMotor_ + u"/pdf"_s);
				fuente.conversion = conversion;
			}
		}
	} else if (contenido.tipo == TipoContenido::CuentaRegresiva || contenido.tipo == TipoContenido::Reloj) {
		fuente.texto = contenido.tipo == TipoContenido::Reloj
						   ? horaDelReloj(contenido.ajustes)
						   : textoCuenta(duracionDeCuenta(contenido.ajustes));
		fuente.source = crearTexto(nombre, fuente.texto, ajustesDeTiempo(contenido.ajustes), 260);
	} else if (contenido.tipo == TipoContenido::Himnos) {
		fuente.source = obs_source_create_private("fade_transition", utf8(nombre).constData(), nullptr);
		obs_transition_set_size(fuente.source, ancho, alto);
		obs_transition_set_alignment(fuente.source, OBS_ALIGN_CENTER);
		obs_transition_set_scale_type(fuente.source, OBS_TRANSITION_SCALE_ASPECT);
		fuente.rotulo.transicion = fuente.source;
		ponerRotulo(fuente.rotulo, estiloDePieza(contenido), hayLetra(), 0);
	} else if (contenido.tipo == TipoContenido::Web) {
		QString motivo;
		if (cargarNavegador(&motivo))
			fuente.source = crear("browser_source", nombre, ajustesWeb(contenido));
		else
			avisarDespues(u"«%1»: %2"_s.arg(nombre, motivo));
	} else if (contenido.tipo == TipoContenido::Titulo) {
		obs_scene_t *titulo = obs_scene_create_private(utf8(nombre).constData());
		armarTitulo(titulo, contenido);
		fuente.source = obs_scene_get_source(titulo);
	} else if (contenido.tipo == TipoContenido::Pantalla || contenido.tipo == TipoContenido::Ventana) {
		const bool pantalla = contenido.tipo == TipoContenido::Pantalla;
		obs_data_t *datos = obs_data_create();
		obs_data_set_string(datos, pantalla ? "id" : "ventana", utf8(contenido.dato).constData());
		obs_data_set_bool(datos, "cursor", contenido.ajustes[u"cursor"_s].toBool(true));
		obs_data_set_bool(datos, "compatible", contenido.ajustes[u"compatible"_s].toBool());
		fuente.source = crear(pantalla ? tipoFuentePantalla : tipoFuenteVentana, nombre, datos);
		if (!contenido.dato.isEmpty() && !(pantalla ? hayPantalla(contenido.dato) : hayVentana(contenido.dato)))
			avisarDespues(pantalla ? u"La pantalla de «%1» no está conectada."_s.arg(nombre)
								   : u"La ventana de «%1» no está abierta."_s.arg(nombre));
	} else if (contenido.tipo == TipoContenido::EntradaAudio) {
		obs_data_t *datos = obs_data_create();
		obs_data_set_string(datos, "device_id", utf8(contenido.dato).constData());
		fuente.source = crear(utf8(tipoEntrada_).constData(), nombre, datos);
		// Se avisa al saber qué hay conectado, que se pregunta en otro hilo.
		porComprobar_.append({nombre, contenido.dato});
	} else if (contenido.tipo == TipoContenido::CamaraRed) {
		Direccion direccion{contenido.dato, contenido.ajustes[u"usuario"_s].toString(), {}, {}};
		const QString cifrada = contenido.ajustes[u"clave"_s].toString();
		const QString cifrados = contenido.ajustes[u"secretos"_s].toString();
		direccion.clave = descifrarTexto(cifrada);
		direccion.secretos = secretosDeTexto(descifrarTexto(cifrados));
		if ((!cifrada.isEmpty() && direccion.clave.isEmpty()) ||
			(!cifrados.isEmpty() && direccion.secretos.isEmpty()))
			avisarDespues(u"La clave de «%1» se guardó en otro PC o usuario: vuelve a escribirla."_s.arg(nombre));
		{
			QMutexLocker bloqueo(&mutexRegistro);
			QStringList ocultar{direccion.clave};
			for (const auto &[parametro, valor] : direccion.secretos)
				ocultar << valor << QUrl::fromPercentEncoding(valor.toUtf8());
			// Uno muy corto taparía medio registro; el filtro por nombre ya lo cubre.
			for (const QString &secreto : ocultar)
				if (secreto.size() >= 4)
					secretosRegistro.append(secreto.toUtf8());
		}
		obs_data_t *datos = obs_data_create();
		obs_data_set_bool(datos, "is_local_file", false);
		obs_data_set_string(datos, "input", utf8(conCredenciales(direccion)).constData());
		obs_data_set_int(datos, "reconnect_delay_sec", 2);
		obs_data_set_int(datos, "buffering_mb", 1);
		obs_data_set_bool(datos, "restart_on_activate", false);
		obs_data_set_bool(datos, "close_when_inactive", false);
		obs_data_set_bool(datos, "clear_on_media_end", true);
		if (contenido.dato.startsWith(u"rtsp"_s))
			obs_data_set_string(datos, "ffmpeg_options", "rtsp_transport=tcp timeout=5000000");
		fuente.source = crear("ffmpeg_source", nombre, datos);
	} else if (fuente.esMedio) {
		fuente.source = crear("ffmpeg_source", nombre, ajustesMedio(contenido));
		// Para poder reiniciar el archivo aunque no se esté viendo.
		obs_source_inc_showing(fuente.source);
	} else if (contenido.tipo == TipoContenido::Imagen) {
		obs_data_t *datos = aDatos(contenido.ajustes);
		obs_data_set_string(datos, "file", utf8(contenido.dato).constData());
		fuente.source = crear("image_source", nombre, datos);
	} else if (contenido.tipo == TipoContenido::Color) {
		const QColor color(contenido.dato);
		fuente.source = crearColor(nombre, color.isValid() ? color : QColor(Qt::black));
	} else if (contenido.tipo == TipoContenido::Texto) {
		fuente.source = crearTexto(nombre, contenido.dato, contenido.ajustes, 90);
	} else {
		obs_data_t *datos = aDatos(contenido.ajustes);
		obs_data_set_string(datos, "video_device_id", utf8(contenido.dato).constData());
		fuente.source = crear("dshow_input", nombre, datos);
	}
	if (!fuente.source) {
		// Recuadro con el nombre para lo que todavía no se sabe mostrar.
		fuente.esMedio = false;
		fuente.propio = false;
		obs_scene_t *recuadro = obs_scene_create_private(utf8(nombre).constData());
		obs_source_t *fondo = crearColor(nombre, QColor(0x2c, 0x2e, 0x34));
		const QString aviso = sinElegir ? u"falta elegir"_s : u"todavía no disponible"_s;
		obs_source_t *texto =
			crearTexto(nombre, u"%1\n%2: %3"_s.arg(nombre, nombreTipo(contenido.tipo), aviso), {}, 72);
		obs_scene_add(recuadro, fondo);
		obs_scene_add(recuadro, texto);
		obs_source_release(fondo);
		obs_source_release(texto);
		fuente.source = obs_scene_get_source(recuadro);
	}
	if (fuente.esMedio)
		fuente.fundido = ponerFundido(fuente.source);
	configurarFuente(fuente, contenido);
	fuentes_.insert(clave, fuente);
	return clave;
}

void Motor::configurarFuente(Fuente &fuente, const Contenido &contenido)
{
	const Contenido antes = fuente.contenido;
	fuente.contenido = contenido;
	if (fuente.esMedio && contenido.repetir && !antes.repetir &&
		(fuente.acabado || obs_source_media_get_state(fuente.source) == OBS_MEDIA_STATE_ENDED))
		fuente.reanudar = true;
	if (antes != contenido && (contenido.tipo == TipoContenido::Lista || contenido.tipo == TipoContenido::Fotos)) {
		// Se sigue en el mismo archivo si todavía está.
		const QList<Elemento> lista = disponibles(contenido.elementos);
		int indice = -1;
		for (int i = 0; i < lista.size(); ++i)
			if (lista.at(i).activo && lista.at(i).ruta == fuente.puesto)
				indice = i;
		if (indice >= 0)
			fuente.indice = indice;
		else
			ponerElemento(fuente, std::max(0, siguienteElemento(lista, std::min<int>(fuente.indice, lista.size()) - 1,
																1, true)), false);
		if (contenido.repetir && !antes.repetir && fuente.acabado)
			fuente.reanudar = true;
	} else if (antes != contenido && contenido.tipo == TipoContenido::Himnos) {
		ponerRotulo(fuente.rotulo, estiloDePieza(contenido), hayLetra(), 0);
	} else if (antes != contenido && contenido.tipo == TipoContenido::Titulo) {
		// La escena es la misma: quien la enseña no se entera del cambio de texto.
		obs_scene_t *titulo = obs_scene_from_source(fuente.source);
		obs_enter_graphics();
		obs_scene_atomic_update(
			titulo,
			[](void *param, obs_scene_t *scene) {
				QList<obs_sceneitem_t *> viejos;
				obs_scene_enum_items(
					scene,
					[](obs_scene_t *, obs_sceneitem_t *item, void *lista) {
						static_cast<QList<obs_sceneitem_t *> *>(lista)->append(item);
						return true;
					},
					&viejos);
				for (obs_sceneitem_t *item : viejos)
					obs_sceneitem_remove(item);
				armarTitulo(scene, *static_cast<const Contenido *>(param));
			},
			const_cast<Contenido *>(&contenido));
		obs_leave_graphics();
	} else if (antes != contenido &&
			   (contenido.tipo == TipoContenido::CuentaRegresiva || contenido.tipo == TipoContenido::Reloj)) {
		obs_data_t *datos = aDatos(ajustesDeTiempo(contenido.ajustes));
		obs_source_update(fuente.source, datos);
		obs_data_release(datos);
		fuente.texto.clear();
		if (antes.ajustes != contenido.ajustes && !fuente.quiere) {
			fuente.acumulado = 0;
			fuente.acabado = false;
		}
		ponerTiempo(fuente);
	} else if (antes != contenido && (contenido.tipo == TipoContenido::Pantalla ||
									   contenido.tipo == TipoContenido::Ventana)) {
		obs_data_t *datos = obs_source_get_settings(fuente.source);
		obs_data_set_bool(datos, "cursor", contenido.ajustes[u"cursor"_s].toBool(true));
		obs_data_set_bool(datos, "compatible", contenido.ajustes[u"compatible"_s].toBool());
		obs_source_update(fuente.source, datos);
		obs_data_release(datos);
	} else if (antes != contenido && contenido.tipo == TipoContenido::Web) {
		// Sin navegador es un recuadro: no se le ponen ajustes.
		if (navegador_) {
			obs_data_t *datos = ajustesWeb(contenido);
			obs_source_update(fuente.source, datos);
			obs_data_release(datos);
		}
	} else if (antes != contenido && (contenido.tipo == TipoContenido::CamaraRed ||
									   contenido.tipo == TipoContenido::EntradaAudio)) {
		// Sus filtros y su sonido se aplican aparte.
	} else if (antes != contenido) {
		if (fuente.esMedio) {
			obs_data_t *datos = ajustesMedio(contenido);
			obs_source_update(fuente.source, datos);
			obs_data_release(datos);
		} else if (contenido.tipo == TipoContenido::Texto) {
			obs_data_t *datos = aDatos(contenido.ajustes);
			obs_data_set_string(datos, "text", utf8(contenido.dato).constData());
			obs_source_update(fuente.source, datos);
			obs_data_release(datos);
		} else if (antes.ajustes != contenido.ajustes) {
			obs_data_t *datos = aDatos(contenido.ajustes);
			// Lo propio del programa se vuelve a poner: se quitan las opciones que ya no están.
			if (contenido.tipo == TipoContenido::Imagen)
				obs_data_set_string(datos, "file", utf8(contenido.dato).constData());
			else if (contenido.tipo == TipoContenido::Camara)
				obs_data_set_string(datos, "video_device_id", utf8(contenido.dato).constData());
			if (contenido.tipo == TipoContenido::Imagen || contenido.tipo == TipoContenido::Camara)
				obs_source_reset_settings(fuente.source, datos);
			else
				obs_source_update(fuente.source, datos);
			obs_data_release(datos);
		}
	}
	// El nanosegundo de más: libobs solo mueve el sonido al cambiar el retraso si el
	// anterior no era cero.
	obs_source_set_sync_offset(fuente.source, int64_t(contenido.retrasoAudioMs) * 1000000 + 1);
	const uint32_t banderas = obs_source_get_flags(fuente.source);
	obs_source_set_flags(fuente.source, contenido.mono ? banderas | OBS_SOURCE_FLAG_FORCE_MONO
													   : banderas & ~uint32_t(OBS_SOURCE_FLAG_FORCE_MONO));
	obs_source_set_balance_value(fuente.source, float(contenido.balance));
	tomarAudio(fuente);

	QList<obs_source_t *> puestos;
	obs_source_enum_filters(
		fuente.source,
		[](obs_source_t *, obs_source_t *filtro, void *lista) {
			// El fundido es del programa, no de la lista del operador.
			if (!esFundido(filtro))
				static_cast<QList<obs_source_t *> *>(lista)->append(obs_source_get_ref(filtro));
		},
		&puestos);
	// Con los mismos filtros en el mismo orden se cambian en su sitio, sin parpadeo.
	const bool mismos = puestos.size() == contenido.filtros.size() && antes.filtros.size() == puestos.size() &&
						std::ranges::equal(antes.filtros, contenido.filtros, [](const Filtro &a, const Filtro &b) {
							return a.id == b.id && a.tipo == b.tipo;
						});
	if (mismos) {
		for (const Filtro &filtro : contenido.filtros) {
			for (obs_source_t *puesto : puestos) {
				if (utf8(filtro.id.toString()) != obs_source_get_name(puesto))
					continue;
				obs_source_set_enabled(puesto, filtro.activo);
				obs_data_t *datos = aDatos(filtro.ajustes);
				obs_source_reset_settings(puesto, datos);
				obs_data_release(datos);
			}
		}
	} else {
		for (obs_source_t *filtro : puestos)
			obs_source_filter_remove(fuente.source, filtro);
		for (const Filtro &filtro : contenido.filtros) {
			obs_data_t *datos = aDatos(filtro.ajustes);
			const char *version = obs_get_latest_input_type_id(utf8(filtro.tipo).constData());
			// El nombre es el id: así se reconoce al cambiar sus opciones.
			obs_source_t *nuevo = obs_source_create_private(version ? version : utf8(filtro.tipo).constData(),
															utf8(filtro.id.toString()).constData(), datos);
			obs_data_release(datos);
			if (!nuevo)
				continue;
			obs_source_set_enabled(nuevo, filtro.activo);
			obs_source_filter_add(fuente.source, nuevo);
			obs_source_release(nuevo);
		}
	}
	for (obs_source_t *filtro : puestos)
		obs_source_release(filtro);
}

void Motor::construirEscena(Escena &escena, bool edicion)
{
	const Entrada &entrada = escena.entrada;
	if (!escena.scene)
		escena.scene = obs_scene_create_private(utf8(entrada.nombre).constData());

	QList<Puesta> puestas;
	if (entrada.contenido.tipo == TipoContenido::Composicion) {
		for (const Pieza &pieza : entrada.piezas)
			puestas.append({prepararFuente(pieza.id, pieza.contenido, pieza.nombre, edicion),
							aBase(pieza.rectangulo), pieza.recorte, pieza.visible, pieza.contenido.tipo, pieza.giro,
							pieza.volteoHorizontal, pieza.volteoVertical, pieza.estirar});
	} else {
		puestas.append({prepararFuente(entrada.id, entrada.contenido, entrada.nombre),
						QRect(0, 0, ancho, alto), {}, true, entrada.contenido.tipo, 0, false, false, false});
	}
	escena.claves.clear();
	for (const Puesta &puesta : puestas)
		escena.claves.append(puesta.clave);

	// Lo que va de abajo arriba: la primera pieza tapa, así que se añade la última.
	QList<std::pair<obs_source_t *, const Puesta *>> quiero;
	for (qsizetype i = puestas.size() - 1; i >= 0; --i) {
		const auto fuente = fuentes_.constFind(puestas.at(i).clave);
		if (fuente != fuentes_.constEnd())
			quiero.append({fuente->source, &puestas.at(i)});
	}

	QList<obs_sceneitem_t *> hay;
	obs_scene_enum_items(
		escena.scene,
		[](obs_scene_t *, obs_sceneitem_t *item, void *lista) {
			static_cast<QList<obs_sceneitem_t *> *>(lista)->append(item);
			return true;
		},
		&hay);
	bool mismos = hay.size() == quiero.size();
	for (qsizetype i = 0; mismos && i < hay.size(); ++i)
		mismos = obs_sceneitem_get_source(hay.at(i)) == quiero.at(i).first;
	// Si las fuentes son las mismas y en el mismo orden, se mueven sus elementos sin
	// quitarlos: así no hace falta retener los gráficos.
	if (mismos) {
		for (qsizetype i = 0; i < hay.size(); ++i)
			colocar(hay.at(i), *quiero.at(i).second);
		return;
	}

	struct Trabajo {
		const QList<std::pair<obs_source_t *, const Puesta *>> *quiero;
		const QList<obs_sceneitem_t *> *hay;
	} trabajo{&quiero, &hay};
	// De una vez, para que no se vea la escena a medio armar. Con los gráficos tomados
	// antes que la escena, en el mismo orden que el hilo que dibuja: al quitar una
	// pieza libobs los pide con la escena bloqueada y los dos se quedarían esperando.
	obs_enter_graphics();
	QElapsedTimer retenidos;
	retenidos.start();
	obs_scene_atomic_update(
		escena.scene,
		[](void *param, obs_scene_t *scene) {
			const Trabajo &t = *static_cast<Trabajo *>(param);
			for (obs_sceneitem_t *item : *t.hay)
				obs_sceneitem_remove(item);
			for (const auto &[source, puesta] : *t.quiero)
				if (obs_sceneitem_t *item = obs_scene_add(scene, source))
					colocar(item, *puesta);
		},
		&trabajo);
	const qint64 ns = retenidos.nsecsElapsed();
	obs_leave_graphics();
	retenidosNs_ += ns;
	retenidoPeorNs_ = std::max(retenidoPeorNs_, ns);
}

void Motor::soltarEscena(Escena &escena)
{
	obs_scene_release(escena.scene);
	escena.scene = nullptr;
}

void Motor::soltarSobrantes()
{
	QSet<QUuid> usadas;
	for (const Escena &escena : escenas_)
		usadas.unite(QSet<QUuid>(escena.claves.begin(), escena.claves.end()));
	if (edicion_)
		usadas.unite(QSet<QUuid>(edicion_->claves.begin(), edicion_->claves.end()));
	for (auto it = fuentes_.begin(); it != fuentes_.end();) {
		if (usadas.contains(it.key())) {
			++it;
			continue;
		}
		soltarFuente(*it);
		it = fuentes_.erase(it);
	}
}

void Motor::conTransicion(Transicion transicion, const std::function<void()> &operacion)
{
	unaVez_ = transicion;
	haySoloUnaVez_ = true;
	operacion();
	haySoloUnaVez_ = false;
}

Transicion Motor::ultimaTransicion(const QUuid &salida) const
{
	return ultimas_.value(salida, Transicion::Fundido);
}

int Motor::duracionDeFundido(const QUuid &salida) const
{
	const auto it = salidas_.constFind(salida);
	return it != salidas_.constEnd() ? it->duracionMs : duracionPredeterminadaMs;
}

void Motor::ponerTransicion(const QUuid &salida, Transicion transicion)
{
	const auto it = salidas_.find(salida);
	if (it != salidas_.end())
		it->tipo = transicion;
}

EstiloLetra Motor::estiloLetra(const QUuid &salida) const
{
	if (salida == Salidas::retorno)
		return estiloLetra(Salidas::sala);
	return EstiloLetra::deJson(config_.letras.value(salida.toString(QUuid::WithoutBraces)).toObject(),
							   EstiloLetra::deFabrica(salida == Salidas::youtube));
}

// Una pieza se ve como la sala (pantalla completa) o como YouTube (franja).
EstiloLetra Motor::estiloDePieza(const Contenido &contenido) const
{
	const bool franja = contenido.ajustes[u"estilo"_s].toString() == u"franja"_s;
	return estiloLetra(franja ? Salidas::youtube : Salidas::sala);
}

bool Motor::retornoDistinto() const
{
	return sesion_ && (sesion_->retornoDistinto() || tapa(Salidas::retorno) != Tapa::Ninguna);
}

Tapa Motor::tapaVista(const QUuid &salida) const
{
	const Tapa suya = tapa(salida);
	if (salida == Salidas::retorno && suya == Tapa::Ninguna && sesion_ && sesion_->sigueYouTube(salida))
		return tapa(Salidas::sala);
	return suya;
}

bool Motor::letraVisible(const QUuid &salida) const
{
	// El retorno lleva la letra de la Sala mientras enseña lo mismo.
	if (salida == Salidas::retorno)
		return !retornoDistinto() && letraVisible(Salidas::sala);
	if (!hayLetra() || !sesion_ || !salidasLetra_.contains(salida) || sesion_->enNegro(salida) ||
		tapa(salida) != Tapa::Ninguna)
		return false;
	const Entrada *aire = sesion_->proyecto().buscar(sesion_->alAire(salida));
	if (!aire)
		return true;
	// Si lo que está al aire ya la enseña, no sale dos veces.
	if (aire->contenido.tipo == TipoContenido::Himnos)
		return false;
	return aire->contenido.tipo != TipoContenido::Composicion ||
		   std::ranges::none_of(aire->piezas, [](const Pieza &p) {
			   return p.visible && p.contenido.tipo == TipoContenido::Himnos;
		   });
}

void Motor::ponerRotulo(Rotulo &rotulo, const EstiloLetra &estilo, bool visible, int ms)
{
	QByteArray huella;
	if (visible)
		huella = QJsonDocument(estilo.aJson()).toJson(QJsonDocument::Compact) + letra_.texto.toUtf8() + '\n' +
				 letra_.pie.toUtf8() + QByteArray::number(ancho) + 'x' + QByteArray::number(alto);
	if (huella == rotulo.huella)
		return;
	rotulo.huella = huella;
	obs_source_t *nueva = nullptr;
	if (visible) {
		const bool video = !estilo.franja && estilo.fondo == u"video"_s && QFile::exists(estilo.archivoFondo);
		if (rotulo.video && (!video || rotulo.archivoVideo != estilo.archivoFondo)) {
			obs_source_release(rotulo.video);
			rotulo.video = nullptr;
		}
		if (video && !rotulo.video) {
			Contenido fondo;
			fondo.tipo = TipoContenido::Video;
			fondo.dato = rotulo.archivoVideo = estilo.archivoFondo;
			fondo.repetir = true;
			rotulo.video = crear("ffmpeg_source", u"fondo de la letra"_s, ajustesMedio(fondo));
			// Nunca suena, ni en la transmisión ni en los audífonos.
			obs_source_set_muted(rotulo.video, true);
			obs_source_set_audio_mixers(rotulo.video, 0);
		}
		obs_scene_t *escena = obs_scene_create_private("letra");
		if (video && rotulo.video) {
			obs_sceneitem_t *item = obs_scene_add(escena, rotulo.video);
			vec2 limites = {float(ancho), float(alto)};
			obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_SCALE_OUTER);
			obs_sceneitem_set_bounds(item, &limites);
			obs_sceneitem_set_bounds_alignment(item, OBS_ALIGN_CENTER);
			obs_sceneitem_set_bounds_crop(item, true);
		}
		obs_source_t *imagen =
			crearFuenteDeImagen(pintarLetra(estilo, letra_, QSize(int(ancho), int(alto)), !video));
		obs_scene_add(escena, imagen);
		obs_source_release(imagen);
		nueva = obs_scene_get_source(escena);
	}
	if (ms > 0)
		obs_transition_start(rotulo.transicion, OBS_TRANSITION_MODE_AUTO, uint32_t(ms), nueva);
	else
		obs_transition_set(rotulo.transicion, nueva);
	obs_source_release(rotulo.puesta);
	rotulo.puesta = nueva;
}

void Motor::soltarRotulo(Rotulo &rotulo)
{
	obs_source_release(rotulo.puesta);
	obs_source_release(rotulo.video);
	rotulo.puesta = rotulo.video = nullptr;
	rotulo.huella.clear();
}

void Motor::ponerLetraEnPiezas()
{
	for (auto it = fuentes_.begin(); it != fuentes_.end(); ++it) {
		if (it->contenido.tipo != TipoContenido::Himnos || !it->rotulo.transicion)
			continue;
		// Una que no se ve no avanza su fundido y retendría las dos imágenes: se cambia sin él.
		ponerRotulo(it->rotulo, estiloDePieza(it->contenido), hayLetra(),
					obs_source_showing(it->rotulo.transicion) ? letraMs : 0);
		redibujar(it.key());
	}
}

void Motor::ponerLetra(const Letra &letra, const QList<QUuid> &salidas)
{
	letra_ = letra;
	salidasLetra_ = salidas;
	ponerLetraEnPiezas();
	aplicar();
	if (alCambiar)
		alCambiar();
}

void Motor::quitarLetra()
{
	if (!hayLetra())
		return;
	ponerLetra({}, {});
}

void Motor::aplicar()
{
	if (!sesion_)
		return;
	rampaMs_ = duracionDeCambio();
	for (auto it = salidas_.begin(); it != salidas_.end(); ++it)
		if (it.key() != Salidas::retorno)
			aplicarSalida(it.key(), *it);
	aplicarRetorno();

	const auto escenaPrevia = escenas_.constFind(sesion_->previo());
	obs_source_t *previo =
		escenaPrevia != escenas_.constEnd() ? obs_source_get_ref(obs_scene_get_source(escenaPrevia->scene)) : nullptr;
	QMutexLocker bloqueo(&mutex_);
	std::swap(previo, previo_);
	bloqueo.unlock();
	obs_source_release(previo);

	// Los audios van en canales propios del lienzo principal, sin tocar la imagen.
	for (auto it = canales_.begin(); it != canales_.end(); ++it) {
		const QUuid id = it.key();
		const Entrada *entrada = sesion_->proyecto().buscar(id);
		const bool siempre = entrada && entrada->contenido.tipo == TipoContenido::EntradaAudio;
		const Fuente *fuente = principal(id);
		obs_source_t *quiere = fuente && (sesion_->suena(id) || siempre) ? fuente->source : nullptr;
		if (!quiere) {
			// Sigue puesta mientras se apaga.
			if (it->puesta)
				it->soltar = tiempo_.elapsed() + duracionSuave() + 150;
		} else {
			it->soltar = -1;
			if (quiere != it->puesta)
				obs_set_output_source(it->canal, quiere);
		}
		it->puesta = quiere;
	}
	for (const Entrada &entrada : sesion_->proyecto().entradas()) {
		const bool siempre = entrada.contenido.tipo == TipoContenido::EntradaAudio;
		if ((!sesion_->suena(entrada.id) && !siempre) || canales_.contains(entrada.id))
			continue;
		const Fuente *fuente = principal(entrada.id);
		if (!fuente)
			continue;
		uint32_t canal = 2; // El 1 es el de la letra.
		const auto ocupado = [this](uint32_t n) {
			return std::ranges::any_of(canales_, [n](const Canal &c) { return c.canal == n; });
		};
		while (canal < MAX_CHANNELS && ocupado(canal))
			++canal;
		if (canal == MAX_CHANNELS)
			break;
		obs_set_output_source(canal, fuente->source);
		canales_.insert(entrada.id, {canal, fuente->source});
	}
	aplicarSonido();
}

void Motor::aplicarSalida(const QUuid &clave, SalidaMotor &salida)
{
	const QUuid id = sesion_->enNegro(clave) ? QUuid() : sesion_->alAire(clave);
	const auto escena = escenas_.constFind(id);
	obs_source_t *destino = escena != escenas_.constEnd() ? obs_scene_get_source(escena->scene) : nullptr;
	const Tapa encima = tapaVista(clave);
	if (encima != Tapa::Ninguna) {
		// El retorno que sigue a la Sala usa su misma imagen de logo.
		destino = fuenteTapa(encima == tapa(clave) ? clave : Salidas::sala, encima);
	}
	const bool tapada = sesion_->enNegro(clave) || encima != Tapa::Ninguna;
	// Con negro o logo la letra se va y vuelve al mismo paso que la imagen.
	const int msLetra = tapada == salida.tapada ? letraMs : salida.tipo == Transicion::Corte ? corteMs : salida.duracionMs;
	salida.tapada = tapada;
	ponerRotulo(salida.letra, estiloLetra(clave), letraVisible(clave), msLetra);
	if (destino == salida.actual)
		return;
	const Transicion tipo = haySoloUnaVez_ ? unaVez_ : salida.tipo;
	if (tipo == Transicion::Corte)
		obs_transition_start(salida.transicion, OBS_TRANSITION_MODE_AUTO, corteMs, destino);
	else
		obs_transition_start(salida.transicion, OBS_TRANSITION_MODE_AUTO, uint32_t(salida.duracionMs), destino);
	ultimas_.insert(clave, tipo);
	obs_source_release(salida.actual);
	salida.actual = obs_source_get_ref(destino);
}

void Motor::aplicarRetorno()
{
	const bool distinto = retornoDistinto();
	retornoSeparado_ = distinto;
	if (!distinto && retornoEspejo_)
		return;
	const auto sala = salidas_.constFind(Salidas::sala);
	if (sala == salidas_.constEnd())
		return;
	// Su lienzo se crea la primera vez que hace falta.
	if (!salidas_.contains(Salidas::retorno)) {
		const SalidaMotor nueva = crearSalida(Salidas::retorno, u"Retorno"_s);
		QMutexLocker bloqueo(&mutex_);
		salidas_.insert(Salidas::retorno, nueva);
	}
	SalidaMotor &salida = salidas_[Salidas::retorno];
	// Cambia como la Sala, también si se le eligió corte o fundido sobre la marcha.
	salida.tipo = salidas_[Salidas::sala].tipo;
	salida.duracionMs = salidas_[Salidas::sala].duracionMs;
	if (retornoEspejo_) {
		// Empieza a separarse: parte de lo que se está viendo en la Sala.
		const SalidaMotor &de = salidas_[Salidas::sala];
		obs_transition_set(salida.transicion, de.actual);
		obs_source_release(salida.actual);
		salida.actual = obs_source_get_ref(de.actual);
		salida.tapada = de.tapada;
		ponerRotulo(salida.letra, estiloLetra(Salidas::sala), letraVisible(Salidas::sala), 0);
		QMutexLocker bloqueo(&mutex_);
		retornoEspejo_ = false;
	}
	aplicarSalida(Salidas::retorno, salida);
	retornoIgualEn_ = distinto ? -1 : tiempo_.elapsed() + std::max(salida.duracionMs, letraMs) + 100;
}

void Motor::espejarRetorno()
{
	retornoIgualEn_ = -1;
	{
		QMutexLocker bloqueo(&mutex_);
		retornoEspejo_ = true;
	}
	const auto it = salidas_.find(Salidas::retorno);
	if (it == salidas_.end())
		return;
	// Vacío, su lienzo no cuesta nada.
	obs_transition_set(it->transicion, nullptr);
	obs_source_release(it->actual);
	it->actual = nullptr;
	obs_transition_set(it->letra.transicion, nullptr);
	soltarRotulo(it->letra);
}

// Lo que dura el cambio que se está haciendo.
int Motor::duracionDeCambio() const
{
	int ms = corteMs;
	const auto youtube = salidas_.constFind(Salidas::youtube);
	if (youtube != salidas_.constEnd() &&
		(haySoloUnaVez_ ? unaVez_ : youtube->tipo) == Transicion::Fundido)
		ms = youtube->duracionMs;
	return ms;
}

void Motor::soltarFuente(Fuente &fuente)
{
	soltarRotulo(fuente.rotulo);
	callador_.olvidar(fuente.source);
	if (fuente.esMedio)
		obs_source_dec_showing(fuente.source);
	if (fuente.toma) {
		obs_source_remove_audio_capture_callback(fuente.source, Toma::recibir, fuente.toma.get());
		busMesa_->quitar(fuente.toma.get());
		busAudifonos_->quitar(fuente.toma.get());
		fuente.toma.reset();
	}
	obs_source_release(fuente.source);
}

void Motor::tomarAudio(Fuente &fuente)
{
	if (fuente.toma || !(obs_source_get_output_flags(fuente.source) & OBS_SOURCE_AUDIO))
		return;
	fuente.toma = std::make_shared<Toma>();
	fuente.toma->mesa = busMesa_.get();
	fuente.toma->audifonos = busAudifonos_.get();
	fuente.toma->reloj = &tiempo_;
	obs_source_add_audio_capture_callback(fuente.source, Toma::recibir, fuente.toma.get());
}

void Motor::aplicarSonido()
{
	if (!sesion_)
		return;
	const Proyecto &proyecto = sesion_->proyecto();
	const double general = proyecto.generalSilenciado() ? 0 : proyecto.volumenGeneral();
	// La fuente del micrófono ambiente, que nunca va a la mesa.
	QUuid claveAmbiente;
	if (const auto e = escenas_.constFind(proyecto.ambiente()); e != escenas_.constEnd())
		claveAmbiente = e->claves.value(0);
	QHash<QUuid, double> volumen;
	QHash<QUuid, int> retraso;
	QSet<QUuid> callada;
	QSet<QUuid> alAire;
	QSet<QUuid> enAudifonos;
	for (const Escena &escena : escenas_) {
		const Entrada &entrada = escena.entrada;
		const bool composicion = entrada.contenido.tipo == TipoContenido::Composicion;
		bool enAlguna = sesion_->suena(entrada.id) || entrada.contenido.tipo == TipoContenido::EntradaAudio;
		for (const Salida &salida : proyecto.salidas())
			enAlguna |= sesion_->alAire(salida.id) == entrada.id && !sesion_->enNegro(salida.id);
		for (qsizetype i = 0; i < escena.claves.size(); ++i) {
			const QUuid clave = escena.claves.at(i);
			const auto fuente = fuentes_.constFind(clave);
			if (fuente == fuentes_.constEnd())
				continue;
			const bool visible = !composicion || entrada.piezas.at(i).visible;
			if (audifonos_.contains(entrada.id) && visible)
				enAudifonos.insert(clave);
			// Manda lo que está al aire: una cámara puede estar en varias entradas.
			if (enAlguna && visible) {
				alAire.insert(clave);
				callada.remove(clave);
				volumen.insert(clave, fuente->contenido.volumen * (composicion ? entrada.contenido.volumen : 1));
				if (!fuente->contenido.audio || !entrada.contenido.audio)
					callada.insert(clave);
			} else if (!alAire.contains(clave)) {
				volumen.insert(clave, fuente->contenido.volumen);
				if (!fuente->contenido.audio)
					callada.insert(clave);
			}
			retraso.insert(clave, fuente->contenido.retrasoAudioMs);
		}
	}
	for (auto it = fuentes_.begin(); it != fuentes_.end(); ++it) {
		if (it->deEdicion)
			callada.insert(it.key());
		const bool ambiente = it.key() == claveAmbiente;
		const double suyo = ambiente && volumenAmbiente_ >= 0 ? volumenAmbiente_ : volumen.value(it.key(), 1.0);
		const bool muda = callada.contains(it.key());
		const bool aire = alAire.contains(it.key());
		const Recorrido va = ambiente ? Recorrido::Transmision : recorrido(it->contenido);
		const bool aTransmision = va != Recorrido::Mesa;
		callador_.poner(it->source, float(suyo * general));
		obs_source_set_muted(it->source, muda);
		// Lo que va solo a la mesa no entra en la transmisión ni en la grabación.
		obs_source_set_audio_mixers(it->source, aTransmision ? 0x3Fu : 0u);
		if (!it->toma)
			continue;
		it->toma->ganancia = muda ? 0.0f : float(suyo);
		const float mesa = aire && !muda && va != Recorrido::Transmision ? float(suyo) : 0.0f;
		// En los audífonos: lo elegido (aunque no esté al aire) o toda la transmisión.
		float fonos = 0;
		if (!it->deEdicion && enAudifonos.contains(it.key()))
			fonos = float(suyo);
		else if (audifonosGeneral_ && aire && !muda && aTransmision)
			fonos = float(suyo * general);
		// Sin salida hacia la mesa todo sigue como antes: lo que está al aire se oye
		// también en este equipo.
		else if (config_.salidaMesa.isEmpty() && aire && !muda && aTransmision &&
				 it->contenido.tipo != TipoContenido::EntradaAudio)
			fonos = float(suyo);
		busMesa_->poner(it->toma.get(), mesa, rampaMs_, retraso.value(it.key()));
		busAudifonos_->poner(it->toma.get(), fonos, rampaMs_, retraso.value(it.key()));
		it->escucha = fonos > 0;
	}
}

void Motor::orden(const QUuid &entrada, Orden orden)
{
	const auto escena = escenas_.constFind(entrada);
	if (escena == escenas_.constEnd())
		return;
	const bool composicion = escena->entrada.contenido.tipo == TipoContenido::Composicion;
	for (qsizetype i = 0; i < escena->claves.size(); ++i) {
		const auto it = fuentes_.find(escena->claves.at(i));
		if (it == fuentes_.end() || !it->seReproduce())
			continue;
		if (orden == Orden::Reproducir) {
			// Las órdenes de empezar solo miran las piezas visibles.
			if (!composicion || escena->entrada.piezas.at(i).visible)
				reproducirFuente(*it);
			continue;
		}
		// Si se oye, se apaga y se pausa al terminar. En una escena, un poco antes de que
		// acabe la transición; un audio suelto tiene todo el tiempo que quiera.
		if (it->fundido && !obs_source_muted(it->source)) {
			const bool suelto = soloAudio(escena->entrada.contenido);
			const int rampa = suelto ? duracionSuave() : duracionDeCambio() * 8 / 10;
			fundir(it->fundido, false, rampa);
			it->pausarEn = tiempo_.elapsed() + (suelto ? duracionSuave() : duracionDeCambio()) + 50;
			// La rampa solo alcanza al audio que aún no había llegado. Lo ya guardado
			// puede salir en el último bloque de la transición: el volumen, que se aplica
			// al mezclar, lo tapa.
			if (!suelto) {
				if (const float suyo = obs_source_get_volume(it->source); suyo > 0)
					it->volumenAntes = suyo;
				callador_.callar(it->source, rampa);
			}
		} else {
			pausarFuente(*it);
		}
		if (orden == Orden::PausarYRebobinar) {
			// Al terminar el fundido, para que no salte mientras todavía se ve.
			int transicion = 0;
			for (const SalidaMotor &salida : salidas_)
				transicion = std::max(transicion, salida.duracionMs);
			it->rebobinarEn = tiempo_.elapsed() + transicion + 100;
		}
	}
}

bool Motor::rebobinarSiTermino(const QUuid &entrada)
{
	const Fuente *manda = principal(entrada);
	if (!manda || !manda->acabado)
		return false;
	const auto escena = escenas_.constFind(entrada);
	for (const QUuid &clave : escena->claves) {
		const auto it = fuentes_.find(clave);
		if (it == fuentes_.end() || !it->seReproduce() || (it->contenido.repetir && !it->acabado))
			continue;
		pausarFuente(*it);
		rebobinarFuente(*it);
		redibujar(clave);
	}
	return true;
}

void Motor::reproducirFuente(Fuente &fuente)
{
	const bool queria = fuente.quiere;
	// Desde parado entra subiendo; si se estaba apagando, vuelve a subir desde donde iba.
	fundir(fuente.fundido, true, queria ? 10 : duracionSuave(), !queria);
	fuente.quiere = true;
	fuente.rebobinarEn = -1;
	fuente.pausarEn = -1;
	callador_.olvidar(fuente.source);
	if (fuente.volumenAntes >= 0 && obs_source_get_volume(fuente.source) == 0)
		obs_source_set_volume(fuente.source, fuente.volumenAntes);
	fuente.volumenAntes = -1;
	if (fuente.propio) {
		if (fuente.acabado)
			rebobinarFuente(fuente);
		if (!queria || !fuente.desde.isValid())
			fuente.desde.start();
		fuente.armada = fuente.contenido.tipo != TipoContenido::CuentaRegresiva ||
						(fuente.contenido.ajustes[u"modo"_s].toString() != u"hora"_s &&
						 transcurrido(fuente) < duracionPropia(fuente));
		return;
	}
	if (!fuente.preparada)
		return;
	// Una lista que terminó vuelve a empezar.
	if (fuente.contenido.tipo == TipoContenido::Lista && fuente.acabado) {
		ponerElemento(fuente, std::max(0, siguienteElemento(disponibles(fuente.contenido.elementos), -1, 1, false)), false);
		fuente.acabado = false;
		return;
	}
	const obs_media_state estado = obs_source_media_get_state(fuente.source);
	const qint64 posicion = obs_source_media_get_time(fuente.source);
	const Contenido &c = fuente.contenido;
	if (estado == OBS_MEDIA_STATE_ENDED || estado == OBS_MEDIA_STATE_STOPPED) {
		obs_source_media_restart(fuente.source);
		if (c.inicioMs)
			obs_source_media_set_time(fuente.source, c.inicioMs);
		fuente.esperandoArranque = true;
	} else {
		if (fuente.acabado || posicion < c.inicioMs - 100)
			obs_source_media_set_time(fuente.source, c.inicioMs);
		obs_source_media_play_pause(fuente.source, false);
	}
	fuente.acabado = false;
	fuente.posicionPedida = -1;
	fuente.ignorarFinHasta = tiempo_.elapsed() + 300;
}

void Motor::pausarFuente(Fuente &fuente)
{
	if (fuente.propio)
		fuente.acumulado = transcurrido(fuente);
	fuente.quiere = false;
	fuente.rebobinarEn = -1;
	fuente.pausarEn = -1;
	callador_.olvidar(fuente.source);
	if (fuente.propio)
		return;
	// Pausar un archivo terminado lo dejaría sin poder reiniciarse.
	if (fuente.preparada && obs_source_media_get_state(fuente.source) != OBS_MEDIA_STATE_ENDED)
		obs_source_media_play_pause(fuente.source, true);
}

void Motor::rebobinarFuente(Fuente &fuente)
{
	fuente.rebobinarEn = -1;
	fuente.acabado = false;
	if (tieneElementos(fuente.contenido.tipo)) {
		const int primero = std::max(0, siguienteElemento(disponibles(fuente.contenido.elementos), -1, 1, false));
		if (primero != fuente.indice)
			ponerElemento(fuente, primero, false);
		else if (fuente.esMedio)
			buscarEnFuente(fuente, 0);
	}
	if (fuente.propio) {
		fuente.acumulado = 0;
		fuente.desde.restart();
		ponerTiempo(fuente);
		return;
	}
	if (fuente.esMedio && !tieneElementos(fuente.contenido.tipo))
		buscarEnFuente(fuente, fuente.contenido.inicioMs);
}

void Motor::buscarEnFuente(Fuente &fuente, qint64 ms)
{
	if (!fuente.preparada)
		return;
	if (obs_source_media_get_state(fuente.source) == OBS_MEDIA_STATE_ENDED) {
		obs_source_media_restart(fuente.source);
		if (!fuente.quiere)
			obs_source_media_play_pause(fuente.source, true);
		fuente.esperandoArranque = true;
	}
	obs_source_media_set_time(fuente.source, ms);
	fuente.acabado = false;
	// Hasta que el archivo responda, la posición es la pedida.
	fuente.posicionPedida = ms;
	fuente.ignorarFinHasta = tiempo_.elapsed() + 300;
}

void Motor::pulso()
{
	const qint64 ahora = tiempo_.elapsed();
	if (retornoIgualEn_ >= 0 && ahora >= retornoIgualEn_)
		espejarRetorno();
	atenderAmbiente(ahora);
	QList<QUuid> terminadas;
	for (auto it = fuentes_.begin(); it != fuentes_.end(); ++it) {
		Fuente &f = *it;
		if (f.pausarEn >= 0 && ahora >= f.pausarEn) {
			const qint64 rebobinar = f.rebobinarEn;
			pausarFuente(f);
			f.rebobinarEn = rebobinar;
		}
		if (!f.esMedio) {
			atenderPropia(it.key(), f, terminadas);
			continue;
		}
		if (!f.preparada) {
			// El módulo empieza a reproducir solo al abrir; hasta que termina de hacerlo
			// no atiende la pausa.
			if (obs_source_media_get_duration(f.source) <= 0) {
				f.creada.restart();
				continue;
			}
			if (f.creada.elapsed() < 150)
				continue;
			f.preparada = true;
			if (!f.quiere)
				obs_source_media_play_pause(f.source, true);
			buscarEnFuente(f, f.contenido.inicioMs);
			if (f.quiere)
				f.posicionPedida = -1;
			continue;
		}
		if (f.rebobinarEn >= 0 && ahora >= f.rebobinarEn)
			rebobinarFuente(f);
		if (f.posicionPedida >= 0 && ahora >= f.ignorarFinHasta)
			f.posicionPedida = -1;

		const obs_media_state estado = obs_source_media_get_state(f.source);
		if (f.esperandoArranque) {
			if (estado != OBS_MEDIA_STATE_ENDED)
				f.esperandoArranque = false;
			continue;
		}
		if (!f.quiere || ahora < f.ignorarFinHasta)
			continue;
		const Contenido &c = f.contenido;
		const bool alFinal = estado == OBS_MEDIA_STATE_ENDED;
		const bool alCorte = c.finMs && obs_source_media_get_time(f.source) >= c.finMs;
		if (!alFinal && !alCorte)
			continue;
		if (c.tipo == TipoContenido::Lista) {
			const int otro = siguienteElemento(disponibles(c.elementos), f.indice, 1, c.repetir);
			if (otro >= 0) {
				ponerElemento(f, otro, false);
				redibujar(it.key());
				continue;
			}
		} else if (c.repetir) {
			buscarEnFuente(f, c.inicioMs);
			f.posicionPedida = -1;
			continue;
		}
		if (!alFinal)
			obs_source_media_play_pause(f.source, true);
		f.quiere = false;
		f.acabado = true;
		terminadas.append(it.key());
	}

	vigilarSalidas();
	QStringList caidas;
	{
		const QMutexLocker bloqueo(&mutexCaidas);
		caidas.swap(paginasCaidas);
	}
	if (!caidas.isEmpty())
		atenderCaidas(caidas);
	atenderAudio(ahora);

	if (!sesion_ || terminadas.isEmpty())
		return;
	// La sesión avisa al motor desde dentro: se llama fuera del recorrido.
	QList<QUuid> entradas;
	for (const Escena &escena : escenas_) {
		const Entrada &entrada = escena.entrada;
		QUuid manda;
		if (entrada.contenido.tipo != TipoContenido::Composicion) {
			manda = escena.claves.value(0);
		} else {
			for (qsizetype i = 0; i < escena.claves.size(); ++i) {
				const Pieza &pieza = entrada.piezas.at(i);
				if (pieza.visible && esReproducible(pieza.contenido.tipo) && !pieza.contenido.repetir) {
					manda = escena.claves.at(i);
					break;
				}
			}
		}
		if (terminadas.contains(manda))
			entradas.append(entrada.id);
	}
	for (const QUuid &id : entradas)
		sesion_->termino(id);
}

const Motor::Fuente *Motor::principal(const QUuid &entrada) const
{
	const auto escena = escenas_.constFind(entrada);
	if (escena == escenas_.constEnd())
		return nullptr;
	const bool composicion = escena->entrada.contenido.tipo == TipoContenido::Composicion;
	const Fuente *enBucle = nullptr;
	for (qsizetype i = 0; i < escena->claves.size(); ++i) {
		const auto it = fuentes_.constFind(escena->claves.at(i));
		if (it == fuentes_.constEnd() ||
			(!it->seReproduce() && it->contenido.tipo != TipoContenido::Presentacion &&
			 it->contenido.tipo != TipoContenido::EntradaAudio) ||
			(composicion && !escena->entrada.piezas.at(i).visible))
			continue;
		if (!it->contenido.repetir || !composicion)
			return &*it;
		enBucle = &*it;
	}
	return enBucle;
}

Motor::Fuente *Motor::principal(const QUuid &entrada)
{
	return const_cast<Fuente *>(std::as_const(*this).principal(entrada));
}

EstadoMedio Motor::medio(const QUuid &entrada) const
{
	const Fuente *f = principal(entrada);
	if (!f || f->contenido.tipo == TipoContenido::EntradaAudio)
		return {};
	if (f->contenido.tipo == TipoContenido::Presentacion && f->paginas.isEmpty())
		return {};
	EstadoMedio estado;
	estado.hay = true;
	estado.reproduciendo = f->quiere;
	const Contenido &c = f->contenido;
	if (f->tieneLaminas()) {
		estado.elemento = f->indice + 1;
		estado.elementos = int(f->elementos().size());
	}
	if (c.tipo == TipoContenido::Presentacion) {
		estado.reproduciendo = false;
		return estado;
	}
	if (f->propio) {
		estado.duracionMs = duracionPropia(*f);
		estado.posicionMs = std::min(transcurrido(*f), estado.duracionMs);
		return estado;
	}
	const qint64 total = f->preparada ? obs_source_media_get_duration(f->source) : 0;
	const qint64 fin = c.finMs ? std::min<qint64>(c.finMs, total) : total;
	estado.duracionMs = std::max<qint64>(0, fin - c.inicioMs);
	qint64 posicion = c.inicioMs;
	if (f->preparada) {
		if (f->posicionPedida >= 0)
			posicion = f->posicionPedida;
		else if (obs_source_media_get_state(f->source) == OBS_MEDIA_STATE_ENDED)
			posicion = fin;
		else
			posicion = obs_source_media_get_time(f->source);
	}
	estado.posicionMs = std::clamp<qint64>(posicion - c.inicioMs, 0, estado.duracionMs);
	return estado;
}

void Motor::reproducir(const QUuid &entrada, bool activar)
{
	if (activar) {
		orden(entrada, Orden::Reproducir);
		return;
	}
	// La pausa que pide el operador es inmediata.
	const auto escena = escenas_.constFind(entrada);
	if (escena == escenas_.constEnd())
		return;
	for (const QUuid &clave : escena->claves) {
		const auto it = fuentes_.find(clave);
		if (it != fuentes_.end() && it->seReproduce())
			pausarFuente(*it);
	}
}

void Motor::irA(const QUuid &entrada, qint64 ms)
{
	Fuente *f = principal(entrada);
	if (!f)
		return;
	const qint64 duracion = medio(entrada).duracionMs;
	if (f->propio) {
		f->acumulado = std::clamp<qint64>(ms, 0, std::max<qint64>(0, duracion - 200));
		f->desde.restart();
		f->acabado = false;
		f->armada = true;
		ponerTiempo(*f);
		return;
	}
	// Un poco antes del final, para no terminarlo al arrastrar hasta el tope.
	buscarEnFuente(*f, f->contenido.inicioMs + std::clamp<qint64>(ms, 0, std::max<qint64>(0, duracion - 200)));
}

void Motor::saltar(const QUuid &entrada, int paso)
{
	const Fuente *f = principal(entrada);
	if (!f || !f->tieneLaminas())
		return;
	// Las láminas pueden no estar convertidas todavía.
	const QList<Elemento> lista =
		f->contenido.tipo == TipoContenido::Presentacion ? f->paginas : disponibles(f->contenido.elementos);
	const int otro = siguienteElemento(lista, f->indice, paso, f->contenido.repetir);
	if (otro >= 0)
		irAElemento(entrada, otro);
}

void Motor::irAElemento(const QUuid &entrada, int indice)
{
	Fuente *f = principal(entrada);
	if (!f || !f->tieneLaminas() || indice < 0 || indice >= f->elementos().size())
		return;
	f->acabado = false;
	f->acumulado = 0;
	f->desde.restart();
	ponerElemento(*f, indice, true);
	for (auto it = fuentes_.constBegin(); it != fuentes_.constEnd(); ++it)
		if (&*it == f)
			redibujar(it.key());
}

void Motor::atenderPresentacion(const QUuid &clave, Fuente &f)
{
	if (!f.conversion)
		return;
	if (const QString error = f.conversion->error(); !error.isEmpty()) {
		if (!f.avisado && alAviso)
			alAviso(u"No se pudo mostrar «%1»: %2."_s.arg(QFileInfo(f.contenido.dato).fileName(), error));
		f.avisado = true;
		return;
	}
	const int total = f.conversion->laminas();
	if (!total)
		return;
	if (f.paginas.isEmpty()) {
		for (int i = 0; i < total; ++i)
			f.paginas.append({f.conversion->lamina(i), true});
		f.indice = std::clamp(f.indice, 0, total - 1);
		redibujar(clave);
	}
	if (f.puesto.isEmpty() && QFile::exists(f.paginas.value(f.indice).ruta)) {
		ponerElemento(f, f.indice, false);
		redibujar(clave);
	}
}

void Motor::ponerElemento(Fuente &fuente, int indice, bool conFundido)
{
	fuente.indice = indice;
	const QString ruta = fuente.elementos().value(indice).ruta;
	fuente.puesto = ruta;
	if (fuente.contenido.tipo == TipoContenido::Presentacion && !QFile::exists(ruta)) {
		// Todavía se está convirtiendo: se pondrá en cuanto esté.
		fuente.puesto.clear();
		return;
	}
	if (fuente.contenido.tipo != TipoContenido::Lista) {
		obs_data_t *datos = obs_data_create();
		obs_data_set_string(datos, "file", utf8(ruta).constData());
		obs_source_t *foto = crear("image_source", u"foto"_s, datos);
		const int normal = fuente.contenido.tipo == TipoContenido::Fotos ? 500 : 0;
		const int ms = std::clamp(fuente.contenido.ajustes[u"fundidoMs"_s].toInt(normal), 0, 5000);
		if (conFundido && ms > 0)
			obs_transition_start(fuente.source, OBS_TRANSITION_MODE_AUTO, uint32_t(ms), foto);
		else
			obs_transition_set(fuente.source, foto);
		obs_source_release(foto);
		return;
	}
	Contenido uno = fuente.contenido;
	uno.dato = ruta;
	uno.repetir = false;
	uno.inicioMs = uno.finMs = 0;
	obs_data_t *datos = ajustesMedio(uno);
	obs_source_update(fuente.source, datos);
	obs_data_release(datos);
	// Mientras abre, como recién creada.
	fuente.preparada = false;
	fuente.esperandoArranque = false;
	fuente.posicionPedida = -1;
	fuente.creada.restart();
}

qint64 Motor::transcurrido(const Fuente &fuente) const
{
	return fuente.acumulado + (fuente.quiere && fuente.desde.isValid() ? fuente.desde.elapsed() : 0);
}

qint64 Motor::duracionPropia(const Fuente &fuente) const
{
	const QJsonObject &a = fuente.contenido.ajustes;
	// En fotos, lo que dura cada una; 0 es a mano.
	if (fuente.contenido.tipo == TipoContenido::Fotos)
		return qint64(std::max(0, a[u"segundos"_s].toInt())) * 1000;
	// Hasta una hora fija no hay duración que arrastrar.
	return a[u"modo"_s].toString() == u"hora"_s ? 0 : duracionDeCuenta(a);
}

void Motor::ponerTiempo(Fuente &fuente)
{
	const Contenido &c = fuente.contenido;
	QString texto;
	if (c.tipo == TipoContenido::Reloj) {
		texto = horaDelReloj(c.ajustes);
	} else if (c.tipo == TipoContenido::CuentaRegresiva) {
		const qint64 resta =
			c.ajustes[u"modo"_s].toString() == u"hora"_s
				? restanteHasta(QTime::currentTime(),
								horaDe(c.ajustes[u"hora"_s].toString()))
				: duracionPropia(fuente) - transcurrido(fuente);
		texto = textoDeCuenta(c.ajustes, resta);
	} else {
		return;
	}
	if (texto == fuente.texto)
		return;
	fuente.texto = texto;
	obs_data_t *datos = obs_data_create();
	obs_data_set_string(datos, "text", utf8(texto).constData());
	obs_source_update(fuente.source, datos);
	obs_data_release(datos);
}

void Motor::redibujar(const QUuid &clave)
{
	for (Escena &escena : escenas_)
		if (escena.claves.contains(clave))
			++escena.version;
}

void Motor::atenderPropia(const QUuid &clave, Fuente &f, QList<QUuid> &terminadas)
{
	const Contenido &c = f.contenido;
	if (c.tipo == TipoContenido::Presentacion) {
		atenderPresentacion(clave, f);
		return;
	}
	if (f.propio && f.rebobinarEn >= 0 && tiempo_.elapsed() >= f.rebobinarEn) {
		rebobinarFuente(f);
		redibujar(clave);
	}
	if (c.tipo == TipoContenido::Reloj || c.tipo == TipoContenido::CuentaRegresiva) {
		const QString antes = f.texto;
		ponerTiempo(f);
		if (antes != f.texto)
			redibujar(clave);
	}
	if (!f.propio || !f.quiere)
		return;
	if (c.tipo == TipoContenido::CuentaRegresiva) {
		const bool aHora = c.ajustes[u"modo"_s].toString() == u"hora"_s;
		const bool llego = aHora ? restanteHasta(QTime::currentTime(), horaDe(c.ajustes[u"hora"_s].toString())) == 0
								 : transcurrido(f) >= duracionPropia(f);
		if (aHora && !llego)
			f.armada = true;
		// Una hora que ya había pasado al lanzarla no dispara nada.
		if (!llego || !f.armada || (aHora && f.acabado))
			return;
	} else {
		if (!duracionPropia(f) || transcurrido(f) < duracionPropia(f))
			return;
		const int otro = siguienteElemento(disponibles(c.elementos), f.indice, 1, c.repetir);
		if (otro >= 0) {
			f.acumulado = 0;
			f.desde.restart();
			ponerElemento(f, otro, true);
			redibujar(clave);
			return;
		}
	}
	f.acumulado = duracionPropia(f);
	f.quiere = false;
	f.acabado = true;
	f.armada = false;
	if (!c.repetir)
		terminadas.append(clave);
}

void Motor::ponerAudifonos(const QUuid &entrada, bool poner)
{
	if (poner)
		audifonos_.insert(entrada);
	else
		audifonos_.remove(entrada);
	rampaMs_ = 20;
	aplicarSonido();
}

void Motor::ponerAudifonosGeneral(bool poner)
{
	audifonosGeneral_ = poner;
	rampaMs_ = 20;
	aplicarSonido();
}

void Motor::probarGeneral(double volumen)
{
	// Con el general silenciado, arrastrarlo no saca nada al aire.
	if (!sesion_ || sesion_->proyecto().generalSilenciado())
		return;
	for (auto it = fuentes_.begin(); it != fuentes_.end(); ++it)
		if (it->toma)
			callador_.poner(it->source, float(it->toma->ganancia * volumen));
}

Nivel Motor::nivel(const QUuid &entrada)
{
	Nivel n;
	const auto escena = escenas_.constFind(entrada);
	if (escena == escenas_.constEnd())
		return n;
	const qint64 ahora = tiempo_.elapsed();
	for (const QUuid &clave : escena->claves) {
		const auto it = fuentes_.constFind(clave);
		if (it == fuentes_.constEnd() || !it->toma)
			continue;
		n.db = std::max(n.db, aDb(double(it->toma->picoMedidor.exchange(0)) * it->toma->ganancia));
		n.saturado |= ahora - it->toma->saturo < 3000;
	}
	return n;
}

// En el hilo de audio, con la mezcla que va a YouTube y a la grabación.
void Motor::oirMezcla(void *param, size_t, struct audio_data *datos)
{
	auto *motor = static_cast<Motor *>(param);
	float pico = 0;
	// Con la mezcla en mono solo hay un plano; los demás punteros no valen.
	const size_t canales = std::min<size_t>(2, audio_output_get_channels(obs_get_audio()));
	for (size_t c = 0; c < canales; ++c) {
		const float *canal = reinterpret_cast<const float *>(datos->data[c]);
		for (uint32_t i = 0; i < datos->frames; ++i)
			pico = std::max(pico, std::abs(canal[i]));
	}
	Toma::maximo(motor->picoGeneral_, pico);
	const qint64 ahora = motor->tiempo_.elapsed();
	if (pico >= 0.99f)
		motor->saturoGeneral_ = ahora;
	static int anterior = -1;
	const int decima = int(ahora / 100 % 30);
	if (decima != anterior)
		motor->recientes_[decima] = pico;
	else
		Toma::maximo(motor->recientes_[decima], pico);
	anterior = decima;
}

Nivel Motor::nivelGeneral()
{
	return {aDb(picoGeneral_.exchange(0)), tiempo_.elapsed() - saturoGeneral_ < 3000};
}

double Motor::picoRecienteDb() const
{
	float pico = 0;
	for (const std::atomic<float> &p : recientes_)
		pico = std::max(pico, p.load());
	return aDb(pico);
}

void Motor::atenderSalida(SalidaPropia &s, const QString &id, const std::shared_ptr<Bus> &bus,
						  const QString &nombre, qint64 ahora)
{
	if (s.id != id) {
		// Cerrar no espera: lo hace su hilo.
		s.salida.reset();
		s.id = id;
		s.intento = -10000;
		s.ausente = false;
	}
	if (id.isEmpty() || !crearAparato_) {
		s.ausente = false;
		return;
	}
	if (s.salida) {
		switch (s.salida->estado()) {
		case SalidaDeAudio::Estado::Abriendo:
			return;
		case SalidaDeAudio::Estado::Viva:
			s.ausente = false;
			return;
		case SalidaDeAudio::Estado::Fallo:
			s.salida.reset();
			if (!s.ausente && alAviso)
				alAviso(u"No se encuentra la salida %1. Se seguirá intentando."_s.arg(nombre));
			s.ausente = true;
			break;
		}
	}
	if (ahora - s.intento < 2000)
		return;
	s.intento = ahora;
	bus->vaciar();
	// Siempre el mismo dispositivo: si no está, se espera. Nunca se pasa a otro.
	s.salida = abrirEnHilo(crearAparato_(), id,
						   [bus](float *destino, size_t cuadros) { bus->sacar(destino, cuadros); });
}

QStringList Motor::salidasAusentes() const
{
	QStringList faltan;
	if (salidaMesa_.ausente)
		faltan.append(u"mesa"_s);
	if (salidaAudifonos_.ausente)
		faltan.append(u"audífonos"_s);
	return faltan;
}

bool Motor::mesaSinSonido() const
{
	if (!sesion_)
		return false;
	const bool algo = std::ranges::any_of(escenas_, [this](const Escena &e) {
		const QUuid id = e.entrada.id;
		bool puesta = sesion_->suena(id);
		for (const Salida &salida : sesion_->proyecto().salidas())
			puesta |= sesion_->alAire(salida.id) == id && !sesion_->enNegro(salida.id);
		return puesta && std::ranges::any_of(e.claves, [this](const QUuid &clave) {
				   const auto it = fuentes_.constFind(clave);
				   return it != fuentes_.constEnd() && it->toma && recorrido(it->contenido) == Recorrido::Mesa;
			   });
	});
	// Va solo a la mesa: si no hay salida, o la mesa no vuelve, no se oirá.
	return algo &&
		   (salidaMesa_.ausente || (mesa_.estado != EstadoMesa::Bien && mesa_.estado != EstadoMesa::Comprobando));
}

void Motor::atenderAudio(qint64 ahora)
{
	for (auto it = canales_.begin(); it != canales_.end();) {
		if (it->soltar >= 0 && ahora >= it->soltar) {
			obs_set_output_source(it->canal, nullptr);
			it = canales_.erase(it);
		} else {
			++it;
		}
	}
	if (!porComprobar_.isEmpty())
		if (const auto hay = consultas_->entradas()) {
			for (const auto &[nombre, dispositivo] : std::exchange(porComprobar_, {}))
				if (!hay->contains(dispositivo) && alAviso)
					alAviso(u"El micrófono o entrada de «%1» no está conectado."_s.arg(nombre));
		}

	// «default» se resuelve aquí, y se vuelve a mirar: en Windows puede cambiar con el
	// programa abierto, y puede ser la propia mesa.
	consultas_->interesan({config_.escucha, config_.salidaMesa});
	const auto real = [this](const QString &id) {
		return id == u"default"_s ? consultas_->idReal(id).value_or(QString()) : id;
	};
	const QString mesa = real(config_.salidaMesa);
	atenderSalida(salidaMesa_, mesa, busMesa_, u"hacia la mesa"_s, ahora);
	// Se cierran un segundo después del último uso: así no se cortan en seco.
	if (audifonosGeneral_ || !audifonos_.isEmpty() ||
		std::ranges::any_of(fuentes_, [](const Fuente &f) { return f.escucha; }))
		usoAudifonos_ = ahora;
	const bool usados = ahora - usoAudifonos_ < 1000;
	const QString fonos = real(config_.escucha);
	// El mismo aparato que la mesa: lo que se oyera aquí volvería a entrar por ella.
	acople_ = usados && !fonos.isEmpty() && fonos.compare(mesa, Qt::CaseInsensitive) == 0;
	atenderSalida(salidaAudifonos_, usados && !acople_ ? fonos : QString(), busAudifonos_, u"de los audífonos"_s,
				  ahora);
	vigilarMesa(ahora);
}

void Motor::reintentarMesa()
{
	if (sesion_ && !sesion_->proyecto().mesa().isNull())
		reiniciarEntrada(sesion_->proyecto().mesa());
}

// La entrada se cierra y se abre de nuevo, aunque el dispositivo siga ahí.
void Motor::reiniciarEntrada(const QUuid &id)
{
	const auto fuente = fuentes_.find(id);
	if (fuente == fuentes_.end() || fuente->contenido.tipo != TipoContenido::EntradaAudio)
		return;
	if (const auto canal = canales_.find(id); canal != canales_.end()) {
		obs_set_output_source(canal->canal, nullptr);
		canales_.erase(canal);
	}
	soltarFuente(*fuente);
	fuentes_.erase(fuente);
	if (const auto escena = escenas_.find(id); escena != escenas_.end()) {
		soltarDibujo(id);
		soltarEscena(*escena);
		escenas_.erase(escena);
	}
	sincronizar();
}

void Motor::vigilarMesa(qint64 ahora)
{
	const Entrada *entrada = sesion_ ? sesion_->proyecto().buscar(sesion_->proyecto().mesa()) : nullptr;
	if (!entrada || entrada->contenido.tipo != TipoContenido::EntradaAudio) {
		mesa_ = {};
		mesaVigilada_.clear();
		return;
	}
	vigilancia_.ponerUmbralDb(config_.umbralMesaDb);
	const QString cual = entrada->id.toString() + entrada->contenido.dato;
	if (cual != mesaVigilada_) {
		mesaVigilada_ = cual;
		vigilancia_.reiniciar(ahora);
		// Lo que sonó antes de vigilarla no cuenta.
		const auto f = fuentes_.constFind(entrada->id);
		if (f != fuentes_.constEnd() && f->toma) {
			f->toma->llego = false;
			f->toma->picoSenal = 0;
		}
	}
	Vigilancia::Muestra muestra;
	const auto presentes = consultas_->entradas();
	muestra.presente = !presentes || presentes->contains(entrada->contenido.dato);
	const auto fuente = fuentes_.constFind(entrada->id);
	if (fuente != fuentes_.constEnd() && fuente->toma) {
		muestra.llego = fuente->toma->llego.exchange(false);
		muestra.pico = fuente->toma->picoSenal.exchange(0);
	}
	const bool reiniciar = vigilancia_.mirar(ahora, muestra);
	if (muestra.pico > 0.003f) // Unos -50 dB.
		mesa_.sonoEnMs = ahora;
	mesa_.suena = mesa_.sonoEnMs >= 0 && ahora - mesa_.sonoEnMs < 3000;
	const Proyecto &p = sesion_->proyecto();
	const bool silenciada = !entrada->contenido.audio || entrada->contenido.volumen <= 0 || p.generalSilenciado() ||
							p.volumenGeneral() <= 0;
	mesa_.motivo = vigilancia_.motivo();
	mesa_.sinSenalMs = vigilancia_.sinSenalMs(ahora);
	mesa_.alerta = vigilancia_.avisar();
	mesa_.estado = mesa_.motivo != Vigilancia::Motivo::Bien ? EstadoMesa::SinSenal
				   : vigilancia_.comprobando()              ? EstadoMesa::Comprobando
				   : silenciada                             ? EstadoMesa::Silenciada
															: EstadoMesa::Bien;
	if (reiniciar)
		reiniciarEntrada(entrada->id);
}

bool Motor::escuchando(const QUuid &entrada) const
{
	const auto escena = escenas_.constFind(entrada);
	if (escena == escenas_.constEnd())
		return false;
	return std::ranges::any_of(escena->claves, [this](const QUuid &clave) {
		const auto it = fuentes_.constFind(clave);
		return it != fuentes_.constEnd() && it->escucha;
	});
}

obs_canvas_t *Motor::lienzo(const QUuid &salida) const
{
	QMutexLocker bloqueo(&mutex_);
	// En espejo, el retorno es el lienzo de la Sala.
	const auto it = salidas_.constFind(salida == Salidas::retorno && retornoEspejo_ ? Salidas::sala : salida);
	return it != salidas_.constEnd() ? obs_canvas_get_ref(it->canvas) : nullptr;
}

obs_source_t *Motor::fuentePrevio() const
{
	QMutexLocker bloqueo(&mutex_);
	return obs_source_get_ref(previo_);
}

QList<Motor::Miniatura> Motor::miniaturas(const QList<QUuid> &visibles, const QSize &tamano)
{
	constexpr int porPasada = 3;
	constexpr qint64 cadaMs = 500;
	QList<Miniatura> listas;
	if (tamano.isEmpty())
		return listas;
	const qint64 ahora = tiempo_.elapsed();

	// Lo que cambiaría la imagen sin cambiar la bóveda: cámaras y videos.
	const auto huellaDe = [this, ahora](const Escena &escena, bool *viva) {
		qint64 huella = 1;
		for (const QUuid &clave : escena.claves) {
			const auto f = fuentes_.constFind(clave);
			if (f == fuentes_.constEnd())
				continue;
			if (f->contenido.tipo == TipoContenido::Camara || f->contenido.tipo == TipoContenido::CamaraRed ||
				f->contenido.tipo == TipoContenido::Pantalla || f->contenido.tipo == TipoContenido::Ventana)
				*viva = true;
			if (!f->esMedio)
				continue;
			*viva |= f->quiere && f->preparada;
			*viva |= ahora - f->rebobinarEn < 0;
			huella = huella * 31 + (f->preparada ? obs_source_media_get_time(f->source) + 2 : 0);
		}
		return huella;
	};

	struct Turno {
		QUuid id;
		const Escena *escena;
		qint64 hecha;
		qint64 huella;
	};
	QList<Turno> turnos;
	for (const QUuid &id : visibles) {
		const auto escena = escenas_.constFind(id);
		if (escena == escenas_.constEnd())
			continue;
		const Dibujo &d = dibujos_[id];
		if (d.pendiente)
			continue;
		bool viva = false;
		const qint64 huella = huellaDe(*escena, &viva);
		const bool nueva = d.version != escena->version || d.tamano != tamano;
		if (nueva || ((viva || d.repasos > 0 || d.huella != huella) && ahora - d.hecha >= cadaMs))
			turnos.append({id, &*escena, nueva ? -1 : d.hecha, huella});
	}
	// La que lleva más tiempo esperando, primero.
	std::ranges::stable_sort(turnos, {}, &Turno::hecha);
	if (turnos.size() > porPasada)
		turnos.resize(porPasada);

	const bool hayPendientes = std::ranges::any_of(dibujos_, [](const Dibujo &d) { return d.pendiente; });
	if (turnos.isEmpty() && !hayPendientes)
		return listas;

	obs_enter_graphics();
	QElapsedTimer retenido;
	retenido.start();
	// Las copias pedidas en la pasada anterior ya llegaron a memoria.
	for (auto it = dibujos_.begin(); it != dibujos_.end(); ++it) {
		Dibujo &d = *it;
		if (!d.pendiente)
			continue;
		d.pendiente = false;
		uint8_t *datos = nullptr;
		uint32_t fila = 0;
		if (gs_stagesurface_map(d.copia, &datos, &fila)) {
			d.imagen = QImage(datos, d.tamano.width(), d.tamano.height(), fila, QImage::Format_RGB32).copy();
			gs_stagesurface_unmap(d.copia);
			listas.append({it.key(), d.imagen});
		}
	}
	for (const Turno &turno : turnos) {
		Dibujo &d = dibujos_[turno.id];
		if (d.tamano != tamano) {
			gs_stagesurface_destroy(d.copia);
			d.copia = gs_stagesurface_create(tamano.width(), tamano.height(), GS_BGRA);
			d.tamano = tamano;
		}
		if (!d.lienzo)
			d.lienzo = gs_texrender_create(GS_BGRA, GS_ZS_NONE);
		gs_texrender_reset(d.lienzo);
		if (!gs_texrender_begin(d.lienzo, tamano.width(), tamano.height()))
			continue;
		vec4 negro = {0, 0, 0, 1};
		gs_clear(GS_CLEAR_COLOR, &negro, 0, 0);
		gs_ortho(0.0f, float(ancho), 0.0f, float(alto), -100.0f, 100.0f);
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
		obs_source_video_render(obs_scene_get_source(turno.escena->scene));
		gs_blend_state_pop();
		gs_texrender_end(d.lienzo);
		gs_stage_texture(d.copia, gs_texrender_get_texture(d.lienzo));
		d.pendiente = true;
		d.repasos = d.version != turno.escena->version ? 2 : std::max(0, d.repasos - 1);
		d.version = turno.escena->version;
		d.hecha = ahora;
		d.huella = turno.huella;
		++dibujadas_[turno.id];
	}
	peorPasadaNs_ = std::max(peorPasadaNs_, retenido.nsecsElapsed());
	obs_leave_graphics();
	return listas;
}

QImage Motor::ultimaMiniatura(const QUuid &entrada) const
{
	return dibujos_.value(entrada).imagen;
}

void Motor::soltarDibujo(const QUuid &entrada)
{
	const Dibujo d = dibujos_.take(entrada);
	if (!d.lienzo && !d.copia)
		return;
	obs_enter_graphics();
	gs_texrender_destroy(d.lienzo);
	gs_stagesurface_destroy(d.copia);
	obs_leave_graphics();
}

bool Motor::enUso(const QUuid &entrada) const
{
	if (!sesion_)
		return false;
	return sesion_->suena(entrada) || sesion_->enSalida(entrada);
}

void Motor::ponerModoAmbiente(Ambiente::Modo modo)
{
	ambiente_.ponerModo(modo);
	atenderAmbiente(tiempo_.elapsed());
	if (alCambiar)
		alCambiar();
}

std::optional<double> Motor::volumenAutomatico(const QUuid &entrada) const
{
	if (entrada.isNull() || entrada != ambienteId_ || volumenAmbiente_ < 0)
		return std::nullopt;
	return volumenAmbiente_;
}

bool Motor::ambienteDuplicado() const
{
	if (!sesion_)
		return false;
	const Proyecto &p = sesion_->proyecto();
	const Entrada *ambiente = p.buscar(p.ambiente());
	const Entrada *mesa = p.buscar(p.mesa());
	return ambiente && mesa && (ambiente->id == mesa->id || ambiente->contenido.dato == mesa->contenido.dato);
}

qint64 Motor::numeroDeHimno() const
{
	if (!sesion_ || !hayLetra() || !letra_.himno)
		return 0;
	// Basta con que se vea en algún sitio: en la sala también se está cantando.
	for (const Salida &s : sesion_->proyecto().salidas()) {
		if (sesion_->enNegro(s.id) || tapa(s.id) != Tapa::Ninguna)
			continue;
		if (salidasLetra_.contains(s.id))
			return letra_.himno;
		const Entrada *e = sesion_->proyecto().buscar(sesion_->alAire(s.id));
		if (!e)
			continue;
		if (e->contenido.tipo == TipoContenido::Himnos ||
			std::ranges::any_of(e->piezas, [](const Pieza &x) {
				return x.visible && x.contenido.tipo == TipoContenido::Himnos;
			}))
			return letra_.himno;
	}
	return 0;
}

void Motor::atenderAmbiente(qint64 ahora)
{
	const Entrada *e = sesion_ ? sesion_->proyecto().buscar(sesion_->proyecto().ambiente()) : nullptr;
	double nivel = -1;
	if (e) {
		if (e->id != ambienteId_) {
			ambienteId_ = e->id;
			ambienteEnProyecto_ = e->contenido.volumen;
			const Ambiente::Modo modo = ambiente_.modo();
			ambiente_ = Ambiente();
			ambiente_.ponerModo(modo);
		}
		if (e->contenido.volumen != ambienteEnProyecto_) {
			ambienteEnProyecto_ = e->contenido.volumen;
			ambiente_.manda();
		}
		ambiente_.ponerAjustes(AjustesAmbiente::deJson(config_.ambiente));
		// Lo que tiene puesto el mezclador, aunque todavía no esté en el proyecto.
		const auto escena = escenas_.constFind(e->id);
		const double operador =
			escena != escenas_.constEnd() ? escena->entrada.contenido.volumen : e->contenido.volumen;
		nivel = ambienteDuplicado() ? 0.0 : ambiente_.mirar(ahora, numeroDeHimno(), operador);
	} else {
		ambienteId_ = {};
	}
	if (nivel != volumenAmbiente_) {
		volumenAmbiente_ = nivel;
		aplicarSonido();
	}
}

obs_source_t *Motor::escenaDe(const QUuid &entrada) const
{
	const auto escena = escenas_.constFind(entrada);
	return escena != escenas_.constEnd() ? obs_source_get_ref(obs_scene_get_source(escena->scene)) : nullptr;
}

void Motor::probarVolumen(const QUuid &entrada, double volumen)
{
	if (!entrada.isNull() && entrada == ambienteId_) {
		ambiente_.manda();
		volumenAmbiente_ = -1;
	}
	const auto escena = escenas_.find(entrada);
	if (escena == escenas_.end())
		return;
	escena->entrada.contenido.volumen = volumen;
	if (escena->entrada.contenido.tipo != TipoContenido::Composicion) {
		const auto fuente = fuentes_.find(escena->claves.value(0));
		if (fuente != fuentes_.end())
			fuente->contenido.volumen = volumen;
	}
	aplicarSonido();
}

double Motor::volumenPuesto(const QUuid &entrada) const
{
	const auto escena = escenas_.constFind(entrada);
	if (escena == escenas_.constEnd())
		return 0;
	const auto fuente = fuentes_.constFind(escena->claves.value(0));
	return fuente != fuentes_.constEnd() ? obs_source_get_volume(fuente->source) : 0;
}

void Motor::reabrirFallidas()
{
	bool alguna = false;
	for (auto it = fuentes_.begin(); it != fuentes_.end(); ++it) {
		if (!it->faltaba || !QFile::exists(it->contenido.dato))
			continue;
		alguna = true;
		it->faltaba = false;
		if (it->esMedio) {
			// Con otra ruta y la suya de nuevo, el módulo abre el archivo otra vez.
			Contenido vacio = it->contenido;
			vacio.dato.clear();
			obs_data_t *datos = ajustesMedio(vacio);
			obs_source_update(it->source, datos);
			obs_data_release(datos);
			datos = ajustesMedio(it->contenido);
			obs_source_update(it->source, datos);
			obs_data_release(datos);
			it->preparada = false;
			it->creada.restart();
		} else {
			obs_source_update(it->source, nullptr);
		}
	}
	if (alguna)
		for (Escena &escena : escenas_)
			++escena.version;
}

void Motor::avisarDespues(const QString &texto)
{
	// Desde dentro de un montaje todavía no se puede avisar.
	QTimer::singleShot(0, &reloj_, [this, texto] {
		if (alAviso)
			alAviso(texto);
	});
}

static QList<Motor::Camara> comoCamaras(const QList<Dispositivo> &lista)
{
	QList<Motor::Camara> r;
	for (const Dispositivo &d : lista)
		r.append({d.nombre, d.id});
	return r;
}

QList<Motor::Camara> Motor::pantallas()
{
	return comoCamaras(pantallasDelPc());
}

QList<Motor::Camara> Motor::ventanas()
{
	return comoCamaras(ventanasAbiertas());
}

QList<Motor::Camara> Motor::microfonos()
{
	QList<Camara> lista;
	// Solo se enumeran: no se abre ninguno.
	obs_properties_t *propiedades = obs_get_source_properties("wasapi_input_capture");
	obs_property_t *p = obs_properties_get(propiedades, "device_id");
	for (size_t i = 0; p && i < obs_property_list_item_count(p); ++i)
		lista.append({QString::fromUtf8(obs_property_list_item_name(p, i)),
					  QString::fromUtf8(obs_property_list_item_string(p, i))});
	obs_properties_destroy(propiedades);
	return lista;
}

QList<Motor::Camara> Motor::salidasDeAudio()
{
	QList<Camara> lista;
	obs_enum_audio_monitoring_devices(
		[](void *puesta, const char *nombre, const char *id) {
			static_cast<QList<Camara> *>(puesta)->append({QString::fromUtf8(nombre), QString::fromUtf8(id)});
			return true;
		},
		&lista);
	return lista;
}

QList<Motor::Camara> Motor::camaras()
{
	QList<Camara> lista;
	obs_properties_t *propiedades = obs_get_source_properties("dshow_input");
	obs_property_t *dispositivos = propiedades ? obs_properties_get(propiedades, "video_device_id") : nullptr;
	for (size_t i = 0; dispositivos && i < obs_property_list_item_count(dispositivos); ++i) {
		const QString id = QString::fromUtf8(obs_property_list_item_string(dispositivos, i));
		if (!id.isEmpty())
			lista.append({QString::fromUtf8(obs_property_list_item_name(dispositivos, i)), id});
	}
	obs_properties_destroy(propiedades);
	return lista;
}

int Motor::cuadrosGrabados() const
{
	return grabacion_ ? obs_output_get_total_frames(grabacion_) : 0;
}

int Motor::cuadrosPerdidos() const
{
	return int(obs_get_lagged_frames() + video_output_get_skipped_frames(obs_get_video()));
}

void Motor::ocultar(const QStringList &secretos)
{
	QMutexLocker bloqueo(&mutexRegistro);
	for (const QString &secreto : secretos) {
		// Uno muy corto taparía medio registro y no es un secreto de verdad.
		if (secreto.size() < 4 || secretos_.contains(secreto))
			continue;
		secretos_.append(secreto);
		secretosRegistro.append(utf8(secreto));
	}
}

QString Motor::sinSecretos(QString texto) const
{
	for (const QString &secreto : secretos_)
		texto.replace(secreto, u"****"_s);
	return texto;
}

void Motor::editar(const Entrada *copia)
{
	if (edicion_ && (!copia || copia->id != edicion_->entrada.id)) {
		QMutexLocker bloqueo(&mutex_);
		obs_source_t *escena = escenaEdicion_;
		escenaEdicion_ = nullptr;
		bloqueo.unlock();
		obs_source_dec_showing(escena);
		obs_source_release(escena);
		soltarEscena(*edicion_);
		edicion_.reset();
		soltarSobrantes();
		// Las cámaras que el editor cambió vuelven a como las tiene la bóveda.
		for (Escena &otra : escenas_)
			construirEscena(otra);
		aplicarSonido();
	}
	if (!copia)
		return;
	const bool nueva = !edicion_;
	if (nueva)
		edicion_ = std::make_unique<Escena>();
	edicion_->entrada = *copia;
	construirEscena(*edicion_, true);
	if (nueva) {
		obs_source_t *escena = obs_source_get_ref(obs_scene_get_source(edicion_->scene));
		// Así las cámaras y los videos están en marcha aunque solo se vean aquí.
		obs_source_inc_showing(escena);
		QMutexLocker bloqueo(&mutex_);
		escenaEdicion_ = escena;
	}
	soltarSobrantes();
	aplicarSonido();
}

bool Motor::fuenteEnUso(const QUuid &clave) const
{
	return std::ranges::any_of(escenas_, [&](const Escena &e) {
		return e.claves.contains(clave) && enUso(e.entrada.id);
	});
}

obs_source_t *Motor::fuenteEdicion() const
{
	QMutexLocker bloqueo(&mutex_);
	return obs_source_get_ref(escenaEdicion_);
}

QUuid Motor::claveDeEdicion(const QUuid &pieza) const
{
	if (!edicion_)
		return {};
	for (qsizetype i = 0; i < edicion_->entrada.piezas.size(); ++i)
		if (edicion_->entrada.piezas.at(i).id == pieza)
			return edicion_->claves.value(i);
	return {};
}

QSize Motor::tamanoPieza(const QUuid &pieza) const
{
	const auto fuente = fuentes_.constFind(claveDeEdicion(pieza));
	if (fuente == fuentes_.constEnd())
		return {};
	return {int(obs_source_get_width(fuente->source)), int(obs_source_get_height(fuente->source))};
}

void Motor::probarContenido(const QUuid &entrada, const Contenido &contenido)
{
	if (const auto pieza = fuentes_.find(claveDeEdicion(entrada)); pieza != fuentes_.end()) {
		if (!pieza->deEdicion && fuenteEnUso(pieza.key()))
			return;
		Contenido probado = contenido;
		if (pieza->deEdicion && pieza->esMedio) {
			probado.repetir = true;
			probado.audio = false;
		}
		configurarFuente(*pieza, probado);
		aplicarSonido();
		return;
	}
	const auto escena = escenas_.find(entrada);
	if (escena == escenas_.end() || escena->entrada.contenido.tipo == TipoContenido::Composicion)
		return;
	escena->entrada.contenido = contenido;
	const auto fuente = fuentes_.find(escena->claves.value(0));
	if (fuente != fuentes_.end())
		configurarFuente(*fuente, contenido);
	++escena->version;
	aplicarSonido();
}

obs_source_t *Motor::fuenteDe(const QUuid &entrada) const
{
	if (const auto pieza = fuentes_.constFind(claveDeEdicion(entrada)); pieza != fuentes_.constEnd())
		return obs_source_get_ref(pieza->source);
	const auto escena = escenas_.constFind(entrada);
	if (escena == escenas_.constEnd() || escena->entrada.contenido.tipo == TipoContenido::Composicion)
		return nullptr;
	const auto fuente = fuentes_.constFind(escena->claves.value(0));
	return fuente != fuentes_.constEnd() ? obs_source_get_ref(fuente->source) : nullptr;
}

bool Motor::camaraResponde(const QUuid &entrada) const
{
	obs_source_t *fuente = fuenteDe(entrada);
	const bool responde = fuente && obs_source_get_width(fuente) > 0;
	obs_source_release(fuente);
	return responde;
}
