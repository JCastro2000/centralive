// Grabación, transmisión, video y audio del motor. Parte del manejo de libobs sigue
// el de OBS (frontend/, GPLv2 o posterior).

#include "motor.h"

#include "internos.h"
#include "parte_vacia.h"

#include <graphics/graphics.h>
#include <util/platform.h>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QPainter>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

// ---- Servicio propio -------------------------------------------------------
// El de rtmp-services descarga listas al arrancar; aquí solo hacen falta cuatro datos.

struct Servicio {
	QByteArray protocolo, servidor, clave, usuario;
};

void *crearServicio(obs_data_t *datos, obs_service_t *)
{
	return new Servicio{obs_data_get_string(datos, "protocolo"), obs_data_get_string(datos, "server"),
						obs_data_get_string(datos, "key"), obs_data_get_string(datos, "username")};
}

const char *infoServicio(void *datos, uint32_t tipo)
{
	const Servicio *s = static_cast<Servicio *>(datos);
	switch (tipo) {
	case OBS_SERVICE_CONNECT_INFO_SERVER_URL: return s->servidor.constData();
	case OBS_SERVICE_CONNECT_INFO_STREAM_KEY: return s->clave.constData();
	case OBS_SERVICE_CONNECT_INFO_USERNAME: return s->usuario.constData();
	default: return "";
	}
}

// ---- Salidas ---------------------------------------------------------------

bool hayCodificador(const char *id)
{
	const char *tipo = nullptr;
	for (size_t i = 0; obs_enum_encoder_types(i, &tipo); ++i)
		if (qstrcmp(tipo, id) == 0)
			return true;
	return false;
}

obs_data_t *ajustesVideo(const QString &codificador, const QJsonObject &propios)
{
	obs_data_t *datos = obs_data_create();
	obs_data_set_string(datos, "rate_control", "CBR");
	obs_data_set_int(datos, "bitrate", 6000);
	obs_data_set_int(datos, "keyint_sec", 2);
	if (codificador == u"obs_x264"_s)
		obs_data_set_string(datos, "preset", "veryfast");
	obs_data_t *encima = aDatos(propios);
	obs_data_apply(datos, encima);
	obs_data_release(encima);
	return datos;
}

obs_encoder_t *codificadorAudio(const char *nombre, int kbps)
{
	obs_data_t *datos = obs_data_create();
	obs_data_set_int(datos, "bitrate", kbps);
	obs_encoder_t *audio = obs_audio_encoder_create("ffmpeg_aac", nombre, datos, 0, nullptr);
	obs_data_release(datos);
	return audio;
}

void detenerSalida(obs_output_t *salida)
{
	if (!salida)
		return;
	obs_output_stop(salida);
	// Se termina de escribir o de enviar en otro hilo.
	for (int i = 0; i < 500 && obs_output_active(salida); ++i)
		os_sleep_ms(10);
	if (obs_output_active(salida))
		obs_output_force_stop(salida);
}

} // namespace

void registrarServicio()
{
	static obs_service_info info = {};
	info.id = "servicio_propio";
	info.get_name = [](void *) { return "Centralive"; };
	info.create = crearServicio;
	info.destroy = [](void *datos) { delete static_cast<Servicio *>(datos); };
	info.get_url = [](void *d) { return static_cast<Servicio *>(d)->servidor.constData(); };
	info.get_key = [](void *d) { return static_cast<Servicio *>(d)->clave.constData(); };
	info.get_username = [](void *d) { return static_cast<Servicio *>(d)->usuario.constData(); };
	info.get_protocol = [](void *d) { return static_cast<Servicio *>(d)->protocolo.constData(); };
	info.get_connect_info = infoServicio;
	obs_register_service_s(&info, sizeof(info));
}

QImage imagenDePrueba(int ancho, int alto)
{
	QImage imagen(ancho, alto, QImage::Format_RGB32);
	imagen.fill(Qt::black);
	QPainter p(&imagen);
	const QColor barras[] = {Qt::white, Qt::yellow, Qt::cyan, Qt::green, Qt::magenta, Qt::red, Qt::blue};
	for (int i = 0; i < 7; ++i)
		p.fillRect(QRect(i * ancho / 7, alto / 4, ancho / 7 + 1, alto / 2), barras[i]);
	for (int i = 0; i < 11; ++i)
		p.fillRect(QRect(i * ancho / 11, alto * 3 / 4 + alto / 24, ancho / 11 + 1, alto / 12),
				   QColor::fromHsv(0, 0, i * 255 / 10));
	p.setPen(QPen(QColor(128, 128, 128), 2));
	for (int x = 0; x <= ancho; x += ancho / 16)
		p.drawLine(x, 0, x, alto);
	for (int y = 0; y <= alto; y += alto / 9)
		p.drawLine(0, y, ancho, y);
	// El borde dice si el proyector recorta.
	p.setPen(QPen(Qt::white, 6));
	p.drawRect(QRect(3, 3, ancho - 6, alto - 6));
	p.drawEllipse(QPoint(ancho / 2, alto / 2), alto * 2 / 5, alto * 2 / 5);
	QFont letra(u"Segoe UI"_s);
	letra.setPixelSize(alto / 16);
	letra.setBold(true);
	p.setFont(letra);
	p.drawText(QRect(0, alto / 16, ancho, alto / 8), Qt::AlignCenter,
			   u"%1 × %2"_s.arg(ancho).arg(alto));
	return imagen;
}

QString Motor::ponerVideo(const Configuracion &c)
{
	obs_video_info video = {};
	video.graphics_module = "libobs-d3d11";
	video.fps_num = uint32_t(c.cuadros);
	video.fps_den = 1;
	video.base_width = uint32_t(c.baseAncho);
	video.base_height = uint32_t(c.baseAlto);
	video.output_width = uint32_t(c.salidaAncho);
	video.output_height = uint32_t(c.salidaAlto);
	video.output_format = c.formatoColor == u"I420"_s   ? VIDEO_FORMAT_I420
						  : c.formatoColor == u"I444"_s ? VIDEO_FORMAT_I444
						  : c.formatoColor == u"P010"_s ? VIDEO_FORMAT_P010
														: VIDEO_FORMAT_NV12;
	video.colorspace = c.espacioColor == u"601"_s    ? VIDEO_CS_601
					   : c.espacioColor == u"srgb"_s ? VIDEO_CS_SRGB
													 : VIDEO_CS_709;
	video.range = c.rangoColor == u"full"_s ? VIDEO_RANGE_FULL : VIDEO_RANGE_PARTIAL;
	video.scale_type = c.escalado == u"bilinear"_s  ? OBS_SCALE_BILINEAR
					   : c.escalado == u"lanczos"_s ? OBS_SCALE_LANCZOS
					   : c.escalado == u"area"_s    ? OBS_SCALE_AREA
													: OBS_SCALE_BICUBIC;
	video.gpu_conversion = true;
	if (obs_reset_video(&video) != OBS_VIDEO_SUCCESS)
		return u"No se pudo iniciar el video con esos valores."_s;
	tamanoBase(video.base_width, video.base_height);
	return {};
}

QString Motor::ponerAudio(const Configuracion &c)
{
	const speaker_layout canales = c.canales == u"mono"_s  ? SPEAKERS_MONO
								   : c.canales == u"2.1"_s ? SPEAKERS_2POINT1
								   : c.canales == u"4.0"_s ? SPEAKERS_4POINT0
								   : c.canales == u"4.1"_s ? SPEAKERS_4POINT1
								   : c.canales == u"5.1"_s ? SPEAKERS_5POINT1
								   : c.canales == u"7.1"_s ? SPEAKERS_7POINT1
														   : SPEAKERS_STEREO;
	const obs_audio_info audio = {uint32_t(c.frecuencia), canales};
	if (!obs_reset_audio(&audio))
		return u"No se pudo iniciar el audio con esos valores."_s;
	return {};
}

QString Motor::aplicarConfiguracion(const Configuracion &c)
{
	const Configuracion antes = config_;
	const bool video = c.baseAncho != antes.baseAncho || c.baseAlto != antes.baseAlto ||
					   c.salidaAncho != antes.salidaAncho || c.salidaAlto != antes.salidaAlto ||
					   c.cuadros != antes.cuadros || c.escalado != antes.escalado ||
					   c.formatoColor != antes.formatoColor || c.espacioColor != antes.espacioColor ||
					   c.rangoColor != antes.rangoColor;
	const bool audio = c.frecuencia != antes.frecuencia || c.canales != antes.canales;
	if ((video || audio) && ocupado())
		return u"El video y el audio no se pueden cambiar mientras se transmite o se graba."_s;
	if ((video || audio) && (camaraVirtual() || repeticion()))
		return u"Antes de cambiar el video o el audio, apaga la cámara virtual y la repetición."_s;

	config_ = c;
	if (c.prioridad != antes.prioridad)
		aplicarPrioridad();
	QString motivo;
	if (video || audio) {
		// libobs solo lo admite sin fuentes ni lienzos en marcha: se sueltan y se rehacen.
		Sesion *sesion = sesion_;
		usar(nullptr);
		soltarTapas();
		QMutexLocker bloqueo(&mutex_);
		QHash<QUuid, SalidaMotor> salidas;
		salidas.swap(salidas_);
		bloqueo.unlock();
		for (SalidaMotor &salida : salidas)
			soltarSalida(salida);
		obs_wait_for_destroy_queue();
		if (video)
			motivo = ponerVideo(c);
		// Al rehacer el audio se pierde quién lo escuchaba.
		if (audio)
			obs_remove_raw_audio_callback(0, oirMezcla, this);
		if (motivo.isEmpty() && audio)
			motivo = ponerAudio(c);
		if (!motivo.isEmpty()) {
			config_ = antes;
			ponerVideo(antes);
			ponerAudio(antes);
		}
		if (audio)
			obs_add_raw_audio_callback(0, nullptr, oirMezcla, this);
		usar(sesion);
	}
	// Con o sin salida hacia la mesa cambia dónde se oye cada cosa.
	if (c.salidaMesa != antes.salidaMesa)
		aplicarSonido();
	if (c.transiciones != antes.transiciones)
		for (auto it = salidas_.begin(); it != salidas_.end(); ++it)
			ponerTipo(it.key(), *it);
	if (c.letras != antes.letras) {
		ponerLetraEnPiezas();
		aplicar();
	}
	if (c.logos != antes.logos) {
		// Se rehacen al volver a usarlos.
		for (auto it = salidas_.begin(); it != salidas_.end(); ++it) {
			obs_transition_set(it->transicion, nullptr);
			obs_source_release(it->actual);
			it->actual = nullptr;
		}
		soltarTapas();
		aplicar();
	}
	if (c.escucha != antes.escucha && escuchar_)
		obs_set_audio_monitoring_device(utf8(c.escucha).constData(), utf8(c.escucha).constData());
	return motivo;
}

QList<Codificador> Motor::codificadoresVideo()
{
	QList<Codificador> lista;
	// Los de NVENC primero, en este orden; luego x264.
	for (const char *id : {"obs_nvenc_h264_tex", "obs_nvenc_hevc_tex", "obs_nvenc_av1_tex", "obs_x264"})
		if (hayCodificador(id))
			lista.append({QString::fromLatin1(id), QString::fromUtf8(obs_encoder_get_display_name(id))});
	return lista;
}

QString Motor::codificadorPredeterminado()
{
	return hayCodificador("obs_nvenc_h264_tex") ? u"obs_nvenc_h264_tex"_s : u"obs_x264"_s;
}

// ---- Grabación --------------------------------------------------------------

QString Motor::grabar(const QString &carpeta)
{
	if (grabando())
		return {};
	if (!QDir().mkpath(carpeta))
		return u"No se pudo crear la carpeta «%1»."_s.arg(carpeta);
	const QString extension = config_.formato == u"mp4"_s ? u"mp4"_s : u"mkv"_s;
	const QString base = QDir(carpeta).absoluteFilePath(nombreDeArchivo(extension));
	QString archivo = u"%1.%2"_s.arg(base, extension);
	for (int i = 2; QFile::exists(archivo); ++i)
		archivo = u"%1 (%2).%3"_s.arg(base).arg(i).arg(extension);

	QList<QString> intentos;
	if (!config_.grabacionSimple && !config_.codificadorGrabacion.isEmpty())
		intentos = {config_.codificadorGrabacion};
	else if (hayCodificador("obs_nvenc_h264_tex"))
		intentos = {u"obs_nvenc_h264_tex"_s, u"obs_x264"_s};
	else
		intentos = {u"obs_x264"_s};

	QString motivo;
	for (const QString &codificador : intentos) {
		video_ = codificadorLocal(codificador, "video de la grabación");
		audio_ = codificadorAudio("audio de la grabación", config_.audioKbpsGrabacion);

		obs_data_t *datos = obs_data_create();
		obs_data_set_string(datos, "path", utf8(archivo).constData());
		// Fragmentado: lo grabado se puede abrir aunque se apague el PC.
		if (extension == u"mp4"_s)
			obs_data_set_string(datos, "muxer_settings", "movflags=frag_keyframe+empty_moov+delay_moov");
		if (config_.dividirMinutos > 0 || config_.dividirMB > 0) {
			obs_data_set_bool(datos, "split_file", true);
			obs_data_set_int(datos, "max_time_sec", config_.dividirMinutos * segundosPorMinuto_);
			obs_data_set_int(datos, "max_size_mb", config_.dividirMB);
			obs_data_set_string(datos, "directory", utf8(QDir(carpeta).absolutePath()).constData());
			obs_data_set_string(datos, "format", utf8(config_.nombreArchivo).constData());
			obs_data_set_string(datos, "extension", utf8(extension).constData());
			obs_data_set_bool(datos, "allow_spaces", true);
			obs_data_set_bool(datos, "reset_timestamps", true);
		}
		grabacion_ = obs_output_create("ffmpeg_muxer", "grabación", datos, nullptr);
		obs_data_release(datos);
		if (video_ && audio_ && grabacion_) {
			obs_encoder_set_video(video_, obs_get_video());
			obs_encoder_set_audio(audio_, obs_get_audio());
			obs_output_set_video_encoder(grabacion_, video_);
			obs_output_set_audio_encoder(grabacion_, audio_, 0);
			{
				QMutexLocker bloqueo(&mutexGrabados_);
				grabados_ = {archivo};
			}
			// Al dividir, cada parte nueva. Llega por el hilo de la salida.
			signal_handler_connect(
				obs_output_get_signal_handler(grabacion_), "file_changed",
				[](void *m, calldata_t *d) {
					Motor *motor = static_cast<Motor *>(m);
					QMutexLocker bloqueo(&motor->mutexGrabados_);
					motor->grabados_.append(QString::fromUtf8(calldata_string(d, "next_file")));
				},
				this);
			if (obs_output_start(grabacion_)) {
				archivoGrabacion_ = archivo;
				codificador_ = codificador;
				relojGrabacion_.start();
				pausadoMs_ = 0;
				pausadaEn_ = -1;
				return {};
			}
			motivo = QString::fromUtf8(obs_output_get_last_error(grabacion_));
		}
		// No llegó a grabar: no hay nada que convertir.
		{
			QMutexLocker bloqueo(&mutexGrabados_);
			grabados_.clear();
		}
		detenerGrabacion();
	}
	return motivo.isEmpty() ? u"No se pudo iniciar la grabación."_s : motivo;
}

void Motor::detenerGrabacion()
{
	if (grabacion_ && obs_output_active(grabacion_))
		detenerSalida(grabacion_);
	obs_output_release(grabacion_);
	obs_encoder_release(video_);
	obs_encoder_release(audio_);
	grabacion_ = nullptr;
	video_ = audio_ = nullptr;
	// La parte que OBS abre y deja vacía al detener justo en un corte no se guarda.
	{
		QMutexLocker bloqueo(&mutexGrabados_);
		if (grabados_.size() > 1 && parteVacia(grabados_.last()))
			QFile::remove(grabados_.takeLast());
	}
	convertirGrabados();
}

void Motor::pausarGrabacion(bool pausar)
{
	if (!grabacion_ || pausar == grabacionPausada() || !obs_output_pause(grabacion_, pausar))
		return;
	if (pausar) {
		pausadaEn_ = relojGrabacion_.elapsed();
	} else {
		pausadoMs_ += relojGrabacion_.elapsed() - pausadaEn_;
		pausadaEn_ = -1;
	}
}

bool Motor::grabacionPausada() const
{
	return grabacion_ && pausadaEn_ >= 0;
}

qint64 Motor::tiempoGrabacionMs() const
{
	if (!grabando())
		return 0;
	return (pausadaEn_ >= 0 ? pausadaEn_ : relojGrabacion_.elapsed()) - pausadoMs_;
}

// ---- Transmisión ------------------------------------------------------------

QString Motor::transmitir(const DestinoEmision &destino, bool *falloCodificador)
{
	if (falloCodificador)
		*falloCodificador = false;
	if (transmitiendo())
		return {};
	ocultar({destino.clave});
	if (destino.protocolo.isEmpty())
		return u"El servidor debe empezar por rtmp://, rtmps:// o srt://."_s;

	const QString codificador = config_.codificador.isEmpty() ? codificadorPredeterminado() : config_.codificador;
	const bool srt = destino.protocolo == u"SRT"_s;

	obs_data_t *datos = obs_data_create();
	obs_data_set_string(datos, "protocolo", utf8(destino.protocolo).constData());
	obs_data_set_string(datos, "server", utf8(destino.servidor).constData());
	obs_data_set_string(datos, "key", utf8(destino.clave).constData());
	obs_data_set_string(datos, "username", utf8(destino.usuario).constData());
	servicio_ = obs_service_create_private("servicio_propio", "emisión", datos);
	obs_data_release(datos);

	datos = ajustesVideo(codificador, config_.ajustesCodificador);
	videoEmision_ =
		obs_video_encoder_create(utf8(codificador).constData(), "video de la transmisión", datos, nullptr);
	obs_data_release(datos);
	audioEmision_ = codificadorAudio("audio de la transmisión", config_.audioKbps);
	datos = obs_data_create();
	if (!srt) {
		obs_data_set_bool(datos, "dyn_bitrate", config_.tasaDinamica);
		obs_data_set_bool(datos, "new_socket_loop_enabled", config_.optimizarRed);
		obs_data_set_bool(datos, "low_latency_mode_enabled", config_.optimizarRed);
		if (!config_.ipLocal.isEmpty())
			obs_data_set_string(datos, "bind_ip", utf8(config_.ipLocal).constData());
	}
	emision_ = obs_output_create(srt ? "ffmpeg_mpegts_muxer" : "rtmp_output", "transmisión", datos, nullptr);
	obs_data_release(datos);

	QString motivo;
	if (videoEmision_ && audioEmision_ && emision_ && servicio_) {
		if (config_.escalaAncho > 0 && config_.escalaAlto > 0) {
			obs_encoder_set_scaled_size(videoEmision_, uint32_t(config_.escalaAncho),
										uint32_t(config_.escalaAlto));
			obs_encoder_set_gpu_scale_type(videoEmision_, OBS_SCALE_BICUBIC);
		}
		obs_encoder_set_video(videoEmision_, obs_get_video());
		obs_encoder_set_audio(audioEmision_, obs_get_audio());
		obs_output_set_video_encoder(emision_, videoEmision_);
		obs_output_set_audio_encoder(emision_, audioEmision_, 0);
		obs_output_set_service(emision_, servicio_);
		obs_output_set_reconnect_settings(emision_, 0, 0);
		if (config_.retrasoS > 0)
			obs_output_set_delay(emision_, uint32_t(config_.retrasoS), OBS_OUTPUT_DELAY_PRESERVE);

		conectada_ = terminada_ = false;
		reconectando_ = intentando_ = huboConexion_ = false;
		reintentos_ = cuadrosAntes_ = perdidosAntes_ = 0;
		signal_handler_t *senales = obs_output_get_signal_handler(emision_);
		signal_handler_connect(
			senales, "activate", [](void *m, calldata_t *) { static_cast<Motor *>(m)->conectada_ = true; }, this);
		signal_handler_connect(
			senales, "stop",
			[](void *m, calldata_t *) { static_cast<Motor *>(m)->terminada_ = true; }, this);

		baseDibujo_ = obs_get_lagged_frames();
		baseCodificacion_ = video_output_get_skipped_frames(obs_get_video());
		bytesAntes_ = medidoEn_ = 0;
		kbps_ = 0;
		if (obs_output_start(emision_)) {
			relojEmision_.start();
			return {};
		}
		motivo = sinSecretos(QString::fromUtf8(obs_output_get_last_error(emision_)));
	}
	// Si la red falla, el fallo llega después; aquí solo fallan los codificadores.
	if (falloCodificador)
		*falloCodificador = codificador != u"obs_x264"_s;
	detenerTransmision();
	return motivo.isEmpty() ? u"No se pudo iniciar el codificador «%1»."_s.arg(codificador) : motivo;
}

void Motor::detenerTransmision()
{
	if (emision_) {
		// Con retraso, detener con calma esperaría todo lo retenido.
		if (reconectando_ || !conectada_ || config_.retrasoS > 0)
			obs_output_force_stop(emision_);
		else
			detenerSalida(emision_);
	}
	obs_output_release(emision_);
	obs_encoder_release(videoEmision_);
	obs_encoder_release(audioEmision_);
	obs_service_release(servicio_);
	emision_ = nullptr;
	videoEmision_ = audioEmision_ = nullptr;
	servicio_ = nullptr;
	conectada_ = terminada_ = false;
	reconectando_ = intentando_ = false;
}

void Motor::reintentarAhora()
{
	if (reconectando_ && !intentando_)
		proximoIntentoMs_ = 0;
}

EstadoTransmision Motor::estadoTransmision() const
{
	EstadoTransmision e;
	if (!emision_)
		return e;
	e.activa = true;
	e.conectada = conectada_ && !reconectando_;
	e.reconectando = reconectando_;
	e.reintento = reintentos_;
	e.tiempoMs = relojEmision_.elapsed();
	e.kbps = e.conectada ? kbps_ : 0;
	// Entre intentos, los de la conexión que se cortó ya están sumados.
	const bool sumados = reconectando_ && !intentando_;
	e.cuadros = cuadrosAntes_ + (sumados ? 0 : obs_output_get_total_frames(emision_));
	e.perdidosRed = perdidosAntes_ + (sumados ? 0 : obs_output_get_frames_dropped(emision_));
	e.perdidosCodificacion = int(video_output_get_skipped_frames(obs_get_video()) - baseCodificacion_);
	e.perdidosDibujo = int(obs_get_lagged_frames() - baseDibujo_);
	e.congestion = obs_output_get_congestion(emision_);
	e.bytes = qint64(obs_output_get_total_bytes(emision_));
	return e;
}

void Motor::cambiarTasa(int kbps)
{
	config_.ajustesCodificador[u"bitrate"_s] = kbps;
	if (!videoEmision_)
		return;
	obs_data_t *datos = obs_data_create();
	obs_data_set_int(datos, "bitrate", kbps);
	obs_encoder_update(videoEmision_, datos);
	obs_data_release(datos);
}

void Motor::vigilarSalidas()
{
	// La grabación puede fallar sola: disco lleno o desconectado.
	if (grabacion_ && !obs_output_active(grabacion_)) {
		const QString motivo = QString::fromUtf8(obs_output_get_last_error(grabacion_));
		detenerGrabacion();
		if (alDetenerse)
			alDetenerse(true, motivo);
		if (alCambiar)
			alCambiar();
	}
	vigilarRepeticion();
	atenderConversion();
	vigilarEmision();
}

void Motor::vigilarEmision()
{
	if (!emision_)
		return;
	const qint64 ahora = relojEmision_.elapsed();
	if (ahora - medidoEn_ >= 2000) {
		const qint64 bytes = qint64(obs_output_get_total_bytes(emision_));
		// El contador vuelve a cero al reconectar.
		kbps_ = bytes >= bytesAntes_ ? int((bytes - bytesAntes_) * 8 / (ahora - medidoEn_)) : 0;
		bytesAntes_ = bytes;
		medidoEn_ = ahora;
	}
	const auto avisarCambio = [this] {
		if (alCambiar)
			alCambiar();
	};
	if (conectada_ && !terminada_ && (reconectando_ || !huboConexion_)) {
		huboConexion_ = true;
		reconectando_ = intentando_ = false;
		reintentos_ = 0;
		bytesAntes_ = 0;
		medidoEn_ = ahora;
		avisarCambio();
	}
	// Se cortó, o falló un intento.
	if (terminada_) {
		terminada_ = false;
		conectada_ = false;
		intentando_ = false;
		kbps_ = 0;
		const QString error = sinSecretos(QString::fromUtf8(obs_output_get_last_error(emision_)));
		// Si nunca llegó a conectar no se insiste: casi siempre es la clave o el servidor.
		const bool seguir = huboConexion_ && config_.reconectar &&
							(config_.reintentos <= 0 || reintentos_ < config_.reintentos);
		if (!seguir) {
			detenerTransmision();
			if (alDetenerse)
				alDetenerse(false, error);
			avisarCambio();
			return;
		}
		if (!reconectando_ || reintentos_ == 0) {
			cuadrosAntes_ += obs_output_get_total_frames(emision_);
			perdidosAntes_ += obs_output_get_frames_dropped(emision_);
		}
		reconectando_ = true;
		++reintentos_;
		proximoIntentoMs_ = ahora + std::clamp(config_.esperaReintentoS, 1, 10) * 1000;
		avisarCambio();
	}
	if (reconectando_ && !intentando_ && ahora >= proximoIntentoMs_ && !obs_output_active(emision_)) {
		intentando_ = true;
		if (!obs_output_start(emision_))
			terminada_ = true;
	}
}

// ---- Captura ----------------------------------------------------------------

namespace {

// Lo que dibuje «dibujar» sobre negro, en una imagen de ese tamaño.
template<class F> QImage enImagen(int w, int h, F dibujar)
{
	QImage imagen;
	obs_enter_graphics();
	gs_texrender_t *dibujo = gs_texrender_create(GS_BGRA, GS_ZS_NONE);
	gs_stagesurf_t *copia = gs_stagesurface_create(w, h, GS_BGRA);
	if (gs_texrender_begin(dibujo, w, h)) {
		vec4 negro = {0, 0, 0, 1};
		gs_clear(GS_CLEAR_COLOR, &negro, 0, 0);
		gs_ortho(0.0f, float(w), 0.0f, float(h), -100.0f, 100.0f);
		dibujar();
		gs_texrender_end(dibujo);
		gs_stage_texture(copia, gs_texrender_get_texture(dibujo));
		uint8_t *datos = nullptr;
		uint32_t fila = 0;
		if (gs_stagesurface_map(copia, &datos, &fila)) {
			imagen = QImage(datos, w, h, fila, QImage::Format_RGB32).copy();
			gs_stagesurface_unmap(copia);
		}
	}
	gs_stagesurface_destroy(copia);
	gs_texrender_destroy(dibujo);
	obs_leave_graphics();
	return imagen;
}

} // namespace

QImage Motor::capturar(const QUuid &salida) const
{
	obs_canvas_t *canvas = lienzo(salida);
	if (!canvas)
		return {};
	const QImage imagen =
		enImagen(config_.baseAncho, config_.baseAlto, [canvas] { obs_render_canvas_texture(canvas); });
	obs_canvas_release(canvas);
	return imagen;
}

void Motor::dibujarSalida(const QUuid &salida)
{
	if (obs_canvas_t *canvas = lienzo(salida)) {
		obs_render_canvas_texture(canvas);
		obs_canvas_release(canvas);
	}
	// Solo la sala y, si se pidió, el retorno que enseña lo mismo. Las demás salidas,
	// aunque la sigan, no lo llevan.
	if (salida == Salidas::sala || (salida == Salidas::retorno && patenteEnRetorno_ && !retornoSeparado_))
		avisoEnSala_.dibujar();
}

QImage Motor::capturarPantalla(const QUuid &salida)
{
	return enImagen(1920, 1080, [this, &salida] { dibujarSalida(salida); });
}

QString Motor::tarjeta()
{
	QString nombre;
	obs_enter_graphics();
	// El motor usa el primero.
	gs_enum_adapters(
		[](void *destino, const char *texto, uint32_t) {
			*static_cast<QString *>(destino) = QString::fromUtf8(texto);
			return false;
		},
		&nombre);
	obs_leave_graphics();
	return nombre;
}

QImage Motor::capturarEdicion() const
{
	obs_source_t *escena = fuenteEdicion();
	if (!escena)
		return {};
	const QImage imagen =
		enImagen(config_.baseAncho, config_.baseAlto, [escena] { obs_source_video_render(escena); });
	obs_source_release(escena);
	return imagen;
}
