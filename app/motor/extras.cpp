// Páginas web, cámara virtual, repetición y lo demás que acompaña a la grabación.
// Parte del manejo de libobs sigue el de OBS (frontend/, GPLv2 o posterior).

#include "motor.h"

#include "internos.h"
#include "web.h"

#include <callback/calldata.h>
#include <callback/proc.h>
#include <media-io/media-remux.h>
#include <util/platform.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTimer>

#include <algorithm>

using namespace Qt::StringLiterals;

// ---- Páginas web -----------------------------------------------------------

obs_data_t *ajustesWeb(const Contenido &c)
{
	const QJsonObject &a = c.ajustes;
	// El de OBS (sin barras de desplazamiento y transparente) o, si se quiere, sobre
	// blanco como en un navegador; detrás, lo que escriba la persona.
	const QString css = (a[u"transparente"_s].toBool(true)
							 ? u"body { background-color: rgba(0, 0, 0, 0); margin: 0px auto; overflow: hidden; }\n"_s
							 : u"html { background-color: white; } body { margin: 0px auto; overflow: hidden; }\n"_s) +
						a[u"css"_s].toString().left(20000);
	obs_data_t *datos = obs_data_create();
	// Los archivos van como «file:» y no por la puerta a todo el disco del módulo.
	obs_data_set_bool(datos, "is_local_file", false);
	obs_data_set_string(datos, "url", utf8(urlDeNavegador(c.dato)).constData());
	obs_data_set_int(datos, "width", std::clamp(a[u"ancho"_s].toInt(1920), 16, 4096));
	obs_data_set_int(datos, "height", std::clamp(a[u"alto"_s].toInt(1080), 16, 4096));
	obs_data_set_string(datos, "css", utf8(css).constData());
	obs_data_set_bool(datos, "shutdown", a[u"cerrarOculta"_s].toBool());
	obs_data_set_bool(datos, "restart_when_active", a[u"recargarAlMostrar"_s].toBool());
	// El sonido entra por el mezclador y nunca va solo a los parlantes.
	obs_data_set_bool(datos, "reroute_audio", true);
	// Ningún permiso sobre el programa, diga lo que diga el proyecto.
	obs_data_set_int(datos, "webpage_control_level", 0);
	return datos;
}

bool Motor::cargarNavegador(QString *motivo)
{
	if (navegador_)
		return true;
	if (falloNavegador_.isEmpty()) {
		const QString base =
			QDir::cleanPath(carpetaNavegador_.isEmpty()
								? QCoreApplication::applicationDirPath() + u"/../../core/obs-browser"_s
								: carpetaNavegador_);
		obs_module_t *modulo = nullptr;
		bool estan = true;
		for (const QString &archivo : {u"obs-browser.dll"_s, u"obs-browser-page.exe"_s, u"libcef.dll"_s,
									   u"icudtl.dat"_s, u"resources.pak"_s, u"v8_context_snapshot.bin"_s})
			estan &= QFile::exists(base + u'/' + archivo);
		obs_data_t *privados = obs_get_private_data();
		obs_data_set_bool(privados, "BrowserHWAccel", config_.navegadorAcelerado);
		obs_data_release(privados);
		if (estan &&
			obs_open_module(&modulo, utf8(base + u"/obs-browser.dll"_s).constData(),
							utf8(base + u"/data"_s).constData()) == MODULE_SUCCESS &&
			obs_init_module(modulo)) {
			navegador_ = true;
			// Después del módulo, para que al salir se la avise antes (ver su fuente).
			LoadLibraryW(reinterpret_cast<const wchar_t *>(
				(QCoreApplication::applicationDirPath() + u"/salida_navegador.dll"_s).utf16()));
		}
		else
			falloNavegador_ = u"no se puede mostrar la página: faltan archivos del navegador o no arrancó. "
							  "Vuelve a instalar el programa."_s;
	}
	if (!navegador_ && motivo)
		*motivo = falloNavegador_;
	return navegador_;
}

void Motor::recargarFuenteWeb(const QUuid &clave)
{
	const auto f = fuentes_.constFind(clave);
	if (f == fuentes_.constEnd() || f->contenido.tipo != TipoContenido::Web)
		return;
	// El módulo solo lo ofrece como botón de sus propiedades.
	obs_properties_t *propiedades = obs_source_properties(f->source);
	if (obs_property_t *boton = obs_properties_get(propiedades, "refreshnocache"))
		obs_property_button_clicked(boton, f->source);
	obs_properties_destroy(propiedades);
}

void Motor::recargarWeb(const QUuid &entrada)
{
	const auto escena = escenas_.constFind(entrada);
	if (!navegador_ || escena == escenas_.constEnd())
		return;
	for (const QUuid &clave : escena->claves)
		recargarFuenteWeb(clave);
}

void Motor::atenderCaidas(const QStringList &fuentes)
{
	const qint64 ahora = tiempo_.elapsed();
	QHash<QUuid, bool> recargadas; // Por fuente.
	for (auto f = fuentes_.cbegin(); f != fuentes_.cend(); ++f) {
		if (f->contenido.tipo != TipoContenido::Web || !f->source ||
			!fuentes.contains(QString::fromUtf8(obs_source_get_name(f->source))))
			continue;
		const bool otraVez = ultimaCaida_.contains(f.key()) && ahora - ultimaCaida_.value(f.key()) < 60000;
		ultimaCaida_.insert(f.key(), ahora);
		recargadas.insert(f.key(), !otraVez);
		if (!otraVez)
			// Un momento para que Chromium recoja el proceso.
			QTimer::singleShot(500, &reloj_, [this, clave = f.key()] { recargarFuenteWeb(clave); });
	}
	QList<std::pair<std::pair<QString, QUuid>, bool>> avisos;
	for (const Escena &escena : std::as_const(escenas_))
		for (const QUuid &clave : escena.claves)
			if (recargadas.contains(clave)) {
				avisos.append({{escena.entrada.nombre, escena.entrada.id}, recargadas.value(clave)});
				break;
			}
	for (const auto &[de, recargada] : std::as_const(avisos))
		if (alPaginaCaida)
			alPaginaCaida(de.first, de.second, recargada);
}

// ---- Cámara virtual --------------------------------------------------------

bool Motor::camaraVirtualInstalada() const
{
	// El módulo de Windows solo registra la salida si la cámara está en el sistema.
	const QByteArray buscada = tipoCamaraVirtual_.toUtf8();
	const char *tipo = nullptr;
	for (size_t i = 0; obs_enum_output_types(i, &tipo); ++i)
		if (buscada == tipo)
			return true;
	return false;
}

QString Motor::iniciarCamaraVirtual(const QUuid &salida)
{
	if (!camaraVirtualInstalada())
		return u"La cámara virtual no está instalada en este PC."_s;
	detenerCamaraVirtual();
	obs_canvas_t *canvas = lienzo(salida);
	if (!canvas)
		return u"Esa salida ya no existe."_s;
	camaraVirtual_ = obs_output_create(utf8(tipoCamaraVirtual_).constData(), "cámara virtual", nullptr, nullptr);
	bool bien = false;
	if (camaraVirtual_) {
		obs_output_set_media(camaraVirtual_, obs_canvas_get_video(canvas), obs_get_audio());
		bien = obs_output_start(camaraVirtual_);
	}
	obs_canvas_release(canvas);
	if (!bien) {
		detenerCamaraVirtual();
		return u"No se pudo poner en marcha la cámara virtual. Puede que otro programa (como OBS) la esté "
			   "usando para enviar."_s;
	}
	salidaVirtual_ = salida;
	return {};
}

void Motor::detenerCamaraVirtual()
{
	if (!camaraVirtual_)
		return;
	obs_output_stop(camaraVirtual_);
	// Termina con el siguiente cuadro.
	for (int i = 0; i < 100 && obs_output_active(camaraVirtual_); ++i)
		os_sleep_ms(10);
	if (obs_output_active(camaraVirtual_))
		obs_output_force_stop(camaraVirtual_);
	obs_output_release(camaraVirtual_);
	camaraVirtual_ = nullptr;
}

// ---- Repetición ------------------------------------------------------------

QString Motor::nombreDeArchivo(const QString &extension) const
{
	char *nombre = os_generate_formatted_filename(utf8(extension).constData(), true,
												  utf8(config_.nombreArchivo).constData());
	// Trae la extensión puesta.
	const QString completo = QString::fromUtf8(nombre);
	bfree(nombre);
	return completo.left(completo.size() - extension.size() - 1);
}

obs_encoder_t *Motor::codificadorLocal(const QString &codificador, const char *nombre)
{
	obs_data_t *datos = nullptr;
	if (!config_.grabacionSimple) {
		datos = aDatos(config_.ajustesGrabacion);
	} else {
		datos = obs_data_create();
		// Calidad constante: es una grabación local.
		if (codificador == u"obs_x264"_s) {
			obs_data_set_string(datos, "rate_control", "CRF");
			obs_data_set_int(datos, "crf", config_.calidad);
			obs_data_set_string(datos, "preset", "veryfast");
		} else {
			obs_data_set_string(datos, "rate_control", "CQP");
			obs_data_set_int(datos, "cqp", config_.calidad);
		}
	}
	obs_encoder_t *video = obs_video_encoder_create(utf8(codificador).constData(), nombre, datos, nullptr);
	obs_data_release(datos);
	return video;
}

QString Motor::iniciarRepeticion(const QString &carpeta)
{
	if (repeticion())
		return {};
	if (!QDir().mkpath(carpeta))
		return u"No se pudo crear la carpeta «%1»."_s.arg(carpeta);
	const QString extension = config_.formato == u"mp4"_s ? u"mp4"_s : u"mkv"_s;
	QStringList intentos{u"obs_nvenc_h264_tex"_s, u"obs_x264"_s};
	if (!config_.grabacionSimple && !config_.codificadorGrabacion.isEmpty())
		intentos = {config_.codificadorGrabacion};

	// Si ya se codifica para transmitir o para grabar, se usa lo mismo: la tarjeta
	// gráfica tiene un número limitado de codificadores a la vez.
	obs_encoder_t *video = nullptr;
	obs_encoder_t *audio = nullptr;
	if (videoEmision_ && obs_encoder_active(videoEmision_)) {
		video = videoEmision_;
		audio = audioEmision_;
	} else if (video_ && obs_encoder_active(video_)) {
		video = video_;
		audio = audio_;
	}
	if (video)
		intentos = {QString()};

	QString motivo;
	for (const QString &codificador : std::as_const(intentos)) {
		obs_data_t *datos = nullptr;
		if (video) {
			videoRepeticion_ = obs_encoder_get_ref(video);
			audioRepeticion_ = obs_encoder_get_ref(audio);
		} else {
			videoRepeticion_ = codificadorLocal(codificador, "video de la repetición");
			datos = obs_data_create();
			// Solo se puede cortar por un cuadro clave: uno cada dos segundos.
			obs_data_set_int(datos, "keyint_sec", 2);
			if (videoRepeticion_)
				obs_encoder_update(videoRepeticion_, datos);
			obs_data_release(datos);
			datos = obs_data_create();
			obs_data_set_int(datos, "bitrate", config_.audioKbpsGrabacion);
			audioRepeticion_ = obs_audio_encoder_create("ffmpeg_aac", "audio de la repetición", datos, 0, nullptr);
			obs_data_release(datos);
		}

		datos = obs_data_create();
		obs_data_set_string(datos, "directory", utf8(QDir(carpeta).absolutePath()).constData());
		obs_data_set_string(datos, "format", utf8(u"Repetición "_s + config_.nombreArchivo).constData());
		obs_data_set_string(datos, "extension", utf8(extension).constData());
		obs_data_set_bool(datos, "allow_spaces", true);
		obs_data_set_int(datos, "max_time_sec", config_.repeticionSegundos);
		obs_data_set_int(datos, "max_size_mb", config_.repeticionMB);
		repeticion_ = obs_output_create("replay_buffer", "repetición", datos, nullptr);
		obs_data_release(datos);
		if (videoRepeticion_ && audioRepeticion_ && repeticion_) {
			// A uno que ya está en marcha no se le cambia nada.
			if (!video) {
				obs_encoder_set_video(videoRepeticion_, obs_get_video());
				obs_encoder_set_audio(audioRepeticion_, obs_get_audio());
			}
			obs_output_set_video_encoder(repeticion_, videoRepeticion_);
			obs_output_set_audio_encoder(repeticion_, audioRepeticion_, 0);
			repeticionGuardada_ = false;
			signal_handler_connect(
				obs_output_get_signal_handler(repeticion_), "saved",
				[](void *m, calldata_t *) { static_cast<Motor *>(m)->repeticionGuardada_ = true; }, this);
			if (obs_output_start(repeticion_))
				return {};
			motivo = QString::fromUtf8(obs_output_get_last_error(repeticion_));
		}
		detenerRepeticion();
	}
	return motivo.isEmpty() ? u"No se pudo poner en marcha la repetición."_s : motivo;
}

void Motor::detenerRepeticion()
{
	if (repeticion_ && obs_output_active(repeticion_)) {
		obs_output_stop(repeticion_);
		// Si estaba escribiendo un archivo, se espera a que lo termine.
		for (int i = 0; i < 1000 && obs_output_active(repeticion_); ++i)
			os_sleep_ms(10);
		if (obs_output_active(repeticion_))
			obs_output_force_stop(repeticion_);
	}
	obs_output_release(repeticion_);
	obs_encoder_release(videoRepeticion_);
	obs_encoder_release(audioRepeticion_);
	repeticion_ = nullptr;
	videoRepeticion_ = audioRepeticion_ = nullptr;
}

QString Motor::guardarRepeticion()
{
	if (!repeticion_)
		return u"La repetición no está activada."_s;
	calldata_t cd = {};
	proc_handler_call(obs_output_get_proc_handler(repeticion_), "save", &cd);
	calldata_free(&cd);
	return {};
}

void Motor::vigilarRepeticion()
{
	if (!repeticion_)
		return;
	if (repeticionGuardada_.exchange(false)) {
		calldata_t cd = {};
		proc_handler_call(obs_output_get_proc_handler(repeticion_), "get_last_replay", &cd);
		const char *ruta = nullptr;
		calldata_get_string(&cd, "path", &ruta);
		const QString archivo = QString::fromUtf8(ruta);
		calldata_free(&cd);
		if (!archivo.isEmpty() && alGuardarRepeticion)
			alGuardarRepeticion(archivo);
	}
	if (repeticion_ && !obs_output_active(repeticion_)) {
		detenerRepeticion();
		if (alAviso)
			alAviso(u"La repetición se ha detenido sola."_s);
		if (alCambiar)
			alCambiar();
	}
}

void Motor::soltarExtras()
{
	detenerCamaraVirtual();
	detenerRepeticion();
}

// ---- Copia en MP4 ----------------------------------------------------------

void Motor::convertirGrabados()
{
	QStringList archivos;
	{
		QMutexLocker bloqueo(&mutexGrabados_);
		archivos.swap(grabados_);
	}
	if (!config_.convertirAMp4)
		return;
	for (const QString &archivo : std::as_const(archivos))
		if (archivo.endsWith(u".mkv"_s, Qt::CaseInsensitive))
			porConvertir_.append(archivo);
	atenderConversion();
}

// De una en una y en su hilo: una hora de culto son muchos gigabytes.
void Motor::atenderConversion()
{
	if (remuxando_)
		return;
	if (remux_.joinable())
		remux_.join();
	if (porConvertir_.isEmpty())
		return;
	const QString origen = porConvertir_.takeFirst();
	if (!QFile::exists(origen))
		return;
	QString destino = origen.left(origen.size() - 4) + u".mp4"_s;
	for (int i = 2; QFile::exists(destino); ++i)
		destino = u"%1 (%2).mp4"_s.arg(origen.left(origen.size() - 4)).arg(i);
	remuxando_ = true;
	remux_ = std::thread([this, origen, destino] {
		media_remux_job_t trabajo = nullptr;
		bool bien = false;
		if (media_remux_job_create(&trabajo, origen.toUtf8().constData(), destino.toUtf8().constData())) {
			bien = media_remux_job_process(trabajo, nullptr, nullptr);
			media_remux_job_destroy(trabajo);
		}
		QMetaObject::invokeMethod(
			&reloj_,
			[this, origen, destino, bien] {
				if (alConvertir)
					alConvertir(origen, bien ? destino : QString());
			},
			Qt::QueuedConnection);
		remuxando_ = false;
	});
}

// ---- Prioridad -------------------------------------------------------------

void Motor::aplicarPrioridad()
{
	const DWORD clase = config_.prioridad == u"alta"_s     ? HIGH_PRIORITY_CLASS
						: config_.prioridad == u"encima"_s ? ABOVE_NORMAL_PRIORITY_CLASS
						: config_.prioridad == u"debajo"_s ? BELOW_NORMAL_PRIORITY_CLASS
														   : NORMAL_PRIORITY_CLASS;
	SetPriorityClass(GetCurrentProcess(), clase);
}
