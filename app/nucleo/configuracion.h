#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

// Todo lo que se elige en la pantalla de Configuración. Un archivo por perfil. La clave
// de transmisión no está aquí: se guarda cifrada aparte.
struct Configuracion {
	// General
	bool grabarAlTransmitir = false;
	bool confirmarDetener = true;
	bool confirmarDetenerGrabacion = true;
	bool avisarDisco = true;
	// Prioridad del programa frente a los demás: alta, encima, normal o debajo.
	QString prioridad = QStringLiteral("normal");
	bool navegadorAcelerado = true; // Las páginas web se dibujan con la tarjeta gráfica.
	// La salida que se ve por la cámara virtual; vacía: YouTube.
	QString camaraSalida;

	// Emisión
	QString servicio = QStringLiteral("youtube"); // O «personalizado».
	QString servidor;
	QString usuario;
	bool reconectar = true;
	int reintentos = 0; // 0: sin límite.
	int esperaReintentoS = 2;
	int retrasoS = 0; // Lo que se retiene la emisión antes de enviarla.
	bool tasaDinamica = false; // Baja la tasa de bits si la red no da.
	bool optimizarRed = false;
	QString ipLocal; // Vacía: la que elija Windows.

	// Codificación de la transmisión. Vacío: NVENC H.264 si lo hay y, si no, x264.
	QString codificador;
	QJsonObject ajustesCodificador; // Solo lo que cambia respecto a lo predeterminado.
	int audioKbps = 160;
	int escalaAncho = 0; // 0: sin cambiar la escala.
	int escalaAlto = 0;

	// Codificación de la grabación
	bool grabacionSimple = true;
	int calidad = 23; // CQP o CRF: menos es mejor.
	QString codificadorGrabacion;
	QJsonObject ajustesGrabacion;
	int audioKbpsGrabacion = 192;

	// Grabación
	QString carpeta; // Vacía: la de videos del usuario.
	QString formato = QStringLiteral("mkv"); // O «mp4» (fragmentado).
	int dividirMinutos = 0;
	int dividirMB = 0;
	// Cómo se llaman los archivos (marcas de fecha de OBS).
	QString nombreArchivo = QStringLiteral("%CCYY-%MM-%DD %hh-%mm-%ss");
	bool convertirAMp4 = false; // Al terminar, una copia en MP4 de cada MKV.

	// Repetición: los últimos segundos, en memoria.
	int repeticionSegundos = 20;
	int repeticionMB = 512;
	bool repeticionSola = false; // Se pone en marcha al grabar o transmitir.
	bool repeticionABoveda = false;

	// Video
	int baseAncho = 1920;
	int baseAlto = 1080;
	int salidaAncho = 1920;
	int salidaAlto = 1080;
	int cuadros = 30;
	QString escalado = QStringLiteral("bicubic"); // bilinear, bicubic, lanczos, area
	QString formatoColor = QStringLiteral("NV12");
	QString espacioColor = QStringLiteral("709");
	QString rangoColor = QStringLiteral("partial");

	// Audio
	int frecuencia = 48000;
	QString canales = QStringLiteral("estereo"); // mono, estereo, 2.1, 4.0, 4.1, 5.1, 7.1
	QString escucha = QStringLiteral("default"); // Audífonos.
	QString salidaMesa;                          // Vacía: no hay salida hacia la mesa.
	int umbralMesaDb = -80;                      // Por debajo, la mesa se da por sin señal.

	// Por id de salida: {"tipo": …, "ms": …} y la ruta del logo.
	QJsonObject transiciones;
	QJsonObject logos;
	// El aspecto de la letra de himnos y versículos (letras.h).
	QJsonObject letras;

	// La cámara PTZ. La dirección vacía es «sin configurar».
	QString ptzIp;
	int ptzPuerto = 5678;
	QString ptzTipo = QStringLiteral("udp"); // O «visca-ip» o «tcp».
	int ptzVelocidad = 12;                   // De 1 a 24.
	bool ptzWebcam = true;                   // La webcam general mientras cambia de posición.
	int ptzEsperaS = 5;                      // Si no avisa, se da por llegada.
	// El botón «General / PTZ»: «corte» o «fundido» en cada sentido.
	QString ptzAlternarGeneral = QStringLiteral("corte");
	QString ptzAlternarPtz = QStringLiteral("fundido");
	// Por número de memoria de la cámara: el nombre de cada posición guardada.
	QJsonObject ptzPosiciones;
	// El seguimiento de una persona (seguimiento.h, Ajustes).
	QJsonObject seguimiento;

	// Los atajos de teclado que se apartan de los de fábrica (atajos.h).
	QJsonObject atajos;
	// El micrófono ambiente (ambiente.h) y los mandos MIDI (midi.h).
	QJsonObject ambiente;
	QJsonObject midi;
	// El control de juego que mueve la cámara (mando.h, Ajustes).
	QJsonObject mando;
	// Dónde se publican las versiones nuevas. Vacía: no se consulta nada.
	QString actualizaciones;

	bool operator==(const Configuracion &) const = default;

	QJsonObject aJson() const;
	// Lo que falte o no tenga el tipo esperado queda como estaba predeterminado.
	static Configuracion deJson(const QJsonObject &objeto);
	// «seccion» es una de secciones().
	void restablecer(const QString &seccion);
	static QStringList secciones();
};

// A dónde se envía. La clave va aparte de la configuración.
struct DestinoEmision {
	QString protocolo; // «RTMP», «RTMPS» o «SRT»; vacío si el servidor no vale.
	QString servidor;
	QString clave;
	QString usuario;
};

DestinoEmision destinoDe(const Configuracion &configuracion, const QString &clave);

// Perfiles de configuración en «carpeta»/perfiles.
class Perfiles {
public:
	explicit Perfiles(const QString &carpeta);
	QStringList nombres() const; // Siempre hay al menos uno.
	QString activo() const { return activo_; }
	// Falso si no existe.
	bool cambiar(const QString &nombre);
	// Si el archivo está dañado se aparta, se usa la última versión buena (o lo
	// predeterminado) y en «aviso» queda lo que pasó.
	Configuracion cargar(QString *aviso = nullptr) const;
	// Devuelven el motivo del fallo, o vacío.
	QString guardar(const Configuracion &configuracion) const;
	QString crear(const QString &nombre, const Configuracion &configuracion);
	QString quitar(const QString &nombre);
	QString exportar(const QString &ruta) const;
	QString importar(const QString &ruta); // Crea un perfil nuevo y lo activa.
	// Sin extensión: cada cosa del perfil añade la suya.
	QString base(const QString &nombre) const;

private:
	QString carpeta_;
	QString activo_;
};
