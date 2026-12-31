#pragma once

#include "ambiente.h"
#include "configuracion.h"
#include "audio.h"
#include "pdf.h"
#include "sesion.h"
#include "sonido.h"

#include <graphics/graphics.h>
#include <obs.h>

#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QMutex>
#include "aviso.h"
#include "callador.h"
#include "letras.h"

#include <algorithm>
#include <utility>
#include <QSet>
#include <QTimer>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <thread>

// La conexión entre la bóveda, la sesión y libobs. Todo se llama desde el hilo de la
// interfaz salvo donde se indique.

struct OpcionesMotor {
	// Carpeta de configuración de los módulos y del registro. Nunca la de OBS.
	QString configuracion;
	// Falso en las pruebas: no se abre ningún dispositivo de escucha.
	bool escuchar = true;
	// Los aparatos de las salidas hacia la mesa y los audífonos. Vacío: WASAPI si
	// «escuchar»; si no, ninguno. Las pruebas ponen unos simulados.
	CrearAparato crearAparato;
	// El tipo de fuente de una entrada de audio, qué entradas están conectadas y qué
	// salida hay detrás de cada identificador. Se preguntan en otro hilo.
	QString tipoEntrada = QStringLiteral("wasapi_input_capture");
	std::function<QStringList()> entradasPresentes;
	std::function<QString(const QString &)> idRealDeSalida;
	Vigilancia::Tiempos vigilancia;
	// La salida de libobs de la cámara virtual. Las pruebas ponen una simulada.
	QString tipoCamaraVirtual = QStringLiteral("virtualcam_output");
	// Cuánto dura un «minuto» al dividir la grabación; las pruebas lo acortan.
	int segundosPorMinutoDeDivision = 60;
	// Vacía: la del programa. Las pruebas ponen una incompleta.
	QString carpetaNavegador;
};

// La entrada de la mesa: cómo está ahora.
enum class EstadoMesa { SinDecir, Bien, SinSenal, Silenciada, Comprobando };

struct Mesa {
	EstadoMesa estado = EstadoMesa::SinDecir;
	// La vigilancia ya reinició la entrada y sigue igual: aviso grande.
	bool alerta = false;
	Vigilancia::Motivo motivo = Vigilancia::Motivo::Bien;
	qint64 sinSenalMs = 0;
	// Se ha oído algo en los últimos segundos; callada no es un fallo.
	bool suena = false;
	qint64 sonoEnMs = -1;
};

// Para los medidores: el pico desde la lectura anterior, ya con el volumen.
struct Nivel {
	double db = silencioDb;
	bool saturado = false; // Tocó el máximo hace poco.
};

// «Fundido» es la transición elegida para la salida; «Corte», al instante.
enum class Transicion { Fundido, Corte };

// Lo que tapa una salida sin tocar lo que tiene puesto.
enum class Tapa { Ninguna, Logo, Prueba };

struct EstadoTransmision {
	bool activa = false; // Se pidió y no se ha detenido.
	bool conectada = false;
	bool reconectando = false;
	// El intento que se está haciendo o esperando.
	int reintento = 0;
	qint64 tiempoMs = 0;
	int kbps = 0;
	// Desde que empezó a transmitir.
	int cuadros = 0;
	int perdidosRed = 0;
	int perdidosCodificacion = 0;
	int perdidosDibujo = 0;
	float congestion = 0;
	qint64 bytes = 0;
};

struct Codificador {
	QString id;
	QString nombre;
};

struct EstadoMedio {
	bool hay = false;
	bool reproduciendo = false;
	// Dentro del trozo elegido.
	qint64 posicionMs = 0;
	qint64 duracionMs = 0;
	// En fotos y listas: cuál se ve, empezando en 1, y cuántos hay.
	int elemento = 0;
	int elementos = 0;
};

class Motor {
public:
	static constexpr int duracionPredeterminadaMs = 500;

	// Cambiar resolución, cuadros, color o audio solo se puede sin nada en marcha, y
	// reabre las fuentes. Devuelve el motivo del fallo, o vacío.
	QString aplicarConfiguracion(const Configuracion &configuracion);
	const Configuracion &configuracion() const { return config_; }
	bool ocupado() const { return grabando() || transmitiendo(); }

	// Falla con «falloCodificador» si no arranca el codificador elegido.
	QString transmitir(const DestinoEmision &destino, bool *falloCodificador = nullptr);
	void detenerTransmision();
	// Sin esperar al siguiente intento.
	void reintentarAhora();
	bool transmitiendo() const { return emision_ != nullptr; }
	EstadoTransmision estadoTransmision() const;
	// Con la transmisión en marcha solo se puede cambiar la tasa de bits.
	void cambiarTasa(int kbps);
	static QList<Codificador> codificadoresVideo();
	static QString codificadorPredeterminado();

	// Páginas web. El navegador (Chromium) solo se carga al usarlo por primera vez.
	// Lo carga la primera página; las pruebas, para salir con él en marcha.
	bool cargarNavegador(QString *motivo);
	bool navegadorCargado() const { return navegador_; }
	// Vuelve a pedir la página de la entrada, sin usar lo guardado.
	void recargarWeb(const QUuid &entrada);

	// Cámara virtual para Zoom o Meet. La registra el instalador; aquí solo se usa.
	bool camaraVirtualInstalada() const;
	// Devuelve el motivo del fallo o vacío. Si ya estaba, cambia a esa salida.
	QString iniciarCamaraVirtual(const QUuid &salida);
	void detenerCamaraVirtual();
	bool camaraVirtual() const { return camaraVirtual_ != nullptr; }
	QUuid salidaCamaraVirtual() const { return camaraVirtual_ ? salidaVirtual_ : QUuid(); }

	// Repetición: los últimos segundos de YouTube, en memoria. No toca la grabación ni la
	// transmisión. Devuelven el motivo del fallo o vacío.
	QString iniciarRepeticion(const QString &carpeta);
	void detenerRepeticion();
	bool repeticion() const { return repeticion_ != nullptr; }
	// El archivo se anuncia después con «alGuardarRepeticion».
	QString guardarRepeticion();
	std::function<void(const QString &archivo)> alGuardarRepeticion;
	// Se ha terminado una copia en MP4 (o ha fallado, con «archivo» vacío).
	std::function<void(const QString &origen, const QString &archivo)> alConvertir;

	// Textos que nunca deben salir en el registro ni en los avisos.
	void ocultar(const QStringList &secretos);
	QString sinSecretos(QString texto) const;

	// La letra de un himno o un versículo, encima de lo que haya en cada salida pedida y
	// por debajo del negro y del logo. No es de la bóveda ni entra en deshacer.
	void ponerLetra(const Letra &letra, const QList<QUuid> &salidas);
	void quitarLetra();
	bool hayLetra() const { return !letra_.texto.isEmpty(); }
	const Letra &letra() const { return letra_; }
	// Falso si no va a esa salida, la tapan o lo que está al aire ya la enseña.
	bool letraVisible(const QUuid &salida) const;
	EstiloLetra estiloLetra(const QUuid &salida) const;
	static constexpr int letraMs = 250;

	void ponerTapa(const QUuid &salida, Tapa tapa);
	Tapa tapa(const QUuid &salida) const { return tapas_.value(salida, Tapa::Ninguna); }
	// El retorno (Salidas::retorno) enseña lo de la Sala, sin dibujarlo dos veces, salvo
	// que se le haya pedido otra cosa, negro o una tapa propia.
	bool retornoDistinto() const;
	// Verdadero mientras sus pantallas dibujan el lienzo de la Sala.
	bool retornoEnEspejo() const { return retornoEspejo_; }
	void ponerPatenteEnRetorno(bool poner) { patenteEnRetorno_ = poner; }
	// La salida tal como se ve ahora, a la resolución de base.
	QImage capturar(const QUuid &salida) const;
	// Lo que se dibuja en una pantalla de esa salida: su lienzo y, en la sala, el aviso
	// de encima. En el hilo de gráficos, con la proyección de 1920x1080.
	void dibujarSalida(const QUuid &salida);
	// Lo mismo, en una imagen de 1920x1080: lo que se ve, no lo que se graba.
	QImage capturarPantalla(const QUuid &salida);
	AvisoEnSala &avisoEnSala() { return avisoEnSala_; }
	// El nombre de la tarjeta gráfica que se está usando.
	static QString tarjeta();
	// Donde están el registro y lo demás que escribe el motor.
	QString carpeta() const { return carpetaMotor_; }

	// Verdadero si la cámara de la entrada está dando imagen.
	bool camaraResponde(const QUuid &entrada) const;
	// Enseña ese contenido sin guardarlo en la bóveda; sincronizar() lo deshace.
	void probarContenido(const QUuid &entrada, const Contenido &contenido);
	// Referencia nueva a la fuente principal de la entrada, o nulo.
	obs_source_t *fuenteDe(const QUuid &entrada) const;

	// El editor de composiciones: monta una copia aparte, sin sonido y con los
	// videos en marcha, sin tocar lo que está al aire. Con nulo la suelta. Mientras
	// tanto «probarContenido» y «fuenteDe» admiten también los id de sus piezas.
	void editar(const Entrada *copia);
	// Referencia nueva o nulo. Se puede llamar desde el hilo de gráficos.
	obs_source_t *fuenteEdicion() const;
	// El de la fuente de esa pieza, sin recortar; vacío mientras no se sepa.
	QSize tamanoPieza(const QUuid &pieza) const;
	// La copia tal como se ve, a la resolución de base.
	QImage capturarEdicion() const;
	// Para medir: cuánto se han retenido los gráficos al rehacer escenas.
	double graficosRetenidosMs() const { return retenidosNs_ / 1e6; }
	double graficosPeorMs() const { return retenidoPeorNs_ / 1e6; }
	void reiniciarMedidaGraficos() { retenidosNs_ = retenidoPeorNs_ = 0; }

	// Devuelve nulo y el motivo si libobs no arranca. Solo puede haber uno.
	static std::unique_ptr<Motor> iniciar(const OpcionesMotor &opciones, QString *motivo);
	~Motor();
	Motor(const Motor &) = delete;
	Motor &operator=(const Motor &) = delete;

	// La sesión debe vivir más que el motor o sustituirse antes con otra llamada.
	// Con nulo se sueltan todas las fuentes.
	void usar(Sesion *sesion);
	// Tras cambiar la bóveda o la lista de salidas.
	void sincronizar();

	// Se llama cuando cambia lo que se ve o el previo.
	std::function<void()> alCambiar;
	// Fallos que el operador debe saber.
	std::function<void(const QString &)> alAviso;
	// Se cerró el proceso de la página web de una entrada. «recargada» si se vuelve a
	// cargar sola; falso si ya había fallado hace menos de un minuto.
	std::function<void(const QString &nombre, const QUuid &entrada, bool recargada)> alPaginaCaida;
	// La grabación o la transmisión se detuvieron solas y no van a volver.
	std::function<void(bool grabacion, const QString &motivo)> alDetenerse;

	// Solo lo que cambie «operacion» usa esta transición.
	void conTransicion(Transicion transicion, const std::function<void()> &operacion);
	// La del último cambio de esa salida.
	Transicion ultimaTransicion(const QUuid &salida) const;
	// Lo que dura su fundido.
	int duracionDeFundido(const QUuid &salida) const;
	void ponerTransicion(const QUuid &salida, Transicion transicion);

	EstadoMedio medio(const QUuid &entrada) const;
	// Manejo manual; las órdenes automáticas vienen de la sesión.
	void reproducir(const QUuid &entrada, bool reproducir);
	void irA(const QUuid &entrada, qint64 ms); // Desde el inicio del trozo.
	// Al elemento anterior (-1) o siguiente (1) de unas fotos o una lista.
	void saltar(const QUuid &entrada, int paso);
	void irAElemento(const QUuid &entrada, int indice); // Desde 0.
	// Verdadero si el sonido de esa entrada se está enviando al dispositivo de escucha.
	bool escuchando(const QUuid &entrada) const;

	// Para dibujar. Los dos se pueden llamar desde el hilo de gráficos.
	obs_canvas_t *lienzo(const QUuid &salida) const; // Referencia nueva o nulo.
	obs_source_t *fuentePrevio() const;              // Referencia nueva o nulo.

	struct Miniatura {
		QUuid entrada;
		QImage imagen;
	};
	// Una pasada: entrega lo pedido en pasadas anteriores y dibuja unas pocas de las
	// visibles que hayan cambiado. Nunca espera a la tarjeta gráfica.
	QList<Miniatura> miniaturas(const QList<QUuid> &visibles, const QSize &tamano);
	QImage ultimaMiniatura(const QUuid &entrada) const;
	// Para medir: veces que se dibujó y lo más que se retuvo el contexto en una pasada.
	int miniaturasDibujadas(const QUuid &entrada) const { return dibujadas_.value(entrada); }
	double miniaturaPeorPasadaMs() const { return peorPasadaNs_ / 1e6; }
	void reiniciarMedidaMiniaturas() { peorPasadaNs_ = 0; }

	// Audio. Los audífonos no se guardan: son de quien opera.
	void ponerAudifonos(const QUuid &entrada, bool poner);
	bool audifonos(const QUuid &entrada) const { return audifonos_.contains(entrada); }
	// El micrófono ambiente (ambiente.h): la entrada que el proyecto diga.
	Ambiente::Modo modoAmbiente() const { return ambiente_.modo(); }
	void ponerModoAmbiente(Ambiente::Modo modo);
	// El volumen que está poniendo ahora el programa; sin valor si manda el mezclador.
	std::optional<double> volumenAutomatico(const QUuid &entrada) const;
	bool himnoPuesto() const { return numeroDeHimno() != 0; }
	// Es el mismo aparato que la mesa: se deja callado para que no suene dos veces.
	bool ambienteDuplicado() const;
	// Para abrir una entrada de audio o una salida fuera de la bóveda (asistente).
	QString tipoEntrada() const { return tipoEntrada_; }
	CrearAparato crearAparato() const { return crearAparato_; }
	// Referencia nueva a la escena de la entrada, o nulo.
	obs_source_t *escenaDe(const QUuid &entrada) const;

	// Toda la transmisión.
	void ponerAudifonosGeneral(bool poner);
	bool audifonosGeneral() const { return audifonosGeneral_; }
	void probarGeneral(double volumen);
	// Cada medidor lee lo suyo una sola vez: el pico se reinicia al leerlo.
	Nivel nivel(const QUuid &entrada);
	Nivel nivelGeneral();
	// El mayor pico de la mezcla en los últimos segundos, sin reiniciar nada.
	double picoRecienteDb() const;
	Mesa mesa() const { return mesa_; }
	void reintentarMesa();
	// A dónde va de verdad: sin salida hacia la mesa, todo va a la transmisión.
	Recorrido recorrido(const Contenido &contenido) const
	{
		return config_.salidaMesa.isEmpty() ? Recorrido::Transmision : contenido.recorrido;
	}
	// Los audífonos son el mismo aparato que la salida hacia la mesa: no se abren.
	bool acopleAudifonos() const { return acople_; }
	// Lo que más ha durado un pulso desde la última vez que se preguntó.
	qint64 pulsoMasLargoMs() { return std::exchange(pulsoMasLargo_, 0); }

	// Las salidas elegidas que no se han podido abrir: «mesa», «audífonos».
	QStringList salidasAusentes() const;
	// Verdadero si hay algo que iría a la mesa y por allí no saldría sonido.
	bool mesaSinSonido() const;

	// Volumen mientras se arrastra, sin tocar la bóveda; se confirma con sincronizar.
	void probarVolumen(const QUuid &entrada, double volumen);
	// El que tiene ahora la fuente principal, ya con el control general.
	double volumenPuesto(const QUuid &entrada) const;
	// Vuelve a abrir los archivos que no estaban y ahora sí.
	void reabrirFallidas();

	struct Camara {
		QString nombre;
		QString id;
	};
	// Sin abrir ningún dispositivo.
	static QList<Camara> camaras();
	static QList<Camara> salidasDeAudio();
	static QList<Camara> pantallas();
	static QList<Camara> ventanas();
	static QList<Camara> microfonos();

	// Graba YouTube dentro de la carpeta. Devuelve el motivo del fallo o vacío.
	QString grabar(const QString &carpeta);
	void detenerGrabacion();
	bool grabando() const { return grabacion_ != nullptr; }
	void pausarGrabacion(bool pausar);
	bool grabacionPausada() const;
	QString archivoGrabacion() const { return archivoGrabacion_; }
	QString codificadorGrabacion() const { return codificador_; }
	qint64 tiempoGrabacionMs() const;
	int cuadrosGrabados() const;
	int cuadrosPerdidos() const;

private:
	// Lo que enseña una letra: la transición donde entra cada parte.
	struct Rotulo {
		obs_source_t *transicion = nullptr;
		obs_source_t *puesta = nullptr; // Referencia propia; nulo sin letra.
		QByteArray huella;
		// El video de fondo sigue de una parte a la otra.
		obs_source_t *video = nullptr;
		QString archivoVideo;
	};
	void ponerRotulo(Rotulo &rotulo, const EstiloLetra &estilo, bool visible, int ms);
	void soltarRotulo(Rotulo &rotulo);
	void ponerLetraEnPiezas();
	EstiloLetra estiloDePieza(const Contenido &contenido) const;

	// Una fuente de libobs para un contenido.
	struct Fuente {
		// Solo en las piezas de himnos.
		Rotulo rotulo;
		Contenido contenido;
		obs_source_t *source = nullptr;
		bool esMedio = false;
		// Estado pedido; el módulo tarda en abrir el archivo.
		bool quiere = false;
		bool preparada = false;
		bool esperandoArranque = false;
		bool acabado = false;
		bool escucha = false;
		std::shared_ptr<struct Toma> toma;
		// El filtro que sube y baja su sonido; lo tiene la fuente.
		obs_source_t *fundido = nullptr;
		// Al quitarla, se pausa cuando termina de apagarse el sonido.
		qint64 pausarEn = -1;
		float volumenAntes = -1; // El que tenía antes de que lo calle callador_.
		// Su archivo no estaba al abrirla.
		bool faltaba = false;
		bool reanudar = false;
		// Solo la usa el editor de composiciones: nunca suena.
		bool deEdicion = false;
		// El tiempo lo lleva el programa (fotos y cuenta regresiva).
		bool propio = false;
		bool seReproduce() const { return esMedio || propio; }
		// Fotos y listas: el que se ve.
		int indice = 0;
		QString puesto;
		// Las láminas de una presentación, ya convertidas o por convertir.
		QList<Elemento> paginas;
		std::shared_ptr<ConversionPdf> conversion;
		bool avisado = false;
		const QList<Elemento> &elementos() const
		{
			return contenido.tipo == TipoContenido::Presentacion ? paginas : contenido.elementos;
		}
		bool tieneLaminas() const
		{
			return tieneElementos(contenido.tipo) || contenido.tipo == TipoContenido::Presentacion;
		}
		qint64 acumulado = 0;
		QElapsedTimer desde;
		// La cuenta empezó sin haber llegado todavía a cero.
		bool armada = false;
		// Lo que dice ahora el reloj o la cuenta.
		QString texto;
		QElapsedTimer creada;
		qint64 rebobinarEn = -1;
		qint64 ignorarFinHasta = 0;
		qint64 posicionPedida = -1;
	};
	struct Escena {
		Entrada entrada;
		obs_scene_t *scene = nullptr;
		// Claves de sus fuentes, en el orden de las piezas.
		QList<QUuid> claves;
		int version = 0;
	};
	struct Dibujo {
		gs_texrender_t *lienzo = nullptr;
		gs_stagesurf_t *copia = nullptr;
		QSize tamano;
		QImage imagen;
		bool pendiente = false;
		int version = -1;
		// Los archivos tardan en abrir: tras un cambio se repasa un par de veces.
		int repasos = 0;
		qint64 hecha = 0;
		qint64 huella = 0;
	};
	struct SalidaMotor {
		obs_canvas_t *canvas = nullptr;
		obs_source_t *transicion = nullptr;
		obs_source_t *actual = nullptr; // Referencia propia.
		Transicion tipo = Transicion::Fundido;
		int duracionMs = duracionPredeterminadaMs;
		Rotulo letra;
		bool tapada = false;
	};

	Motor() = default;
	bool arrancar(const OpcionesMotor &opciones, QString *motivo);
	SalidaMotor crearSalida(const QUuid &id, const QString &nombre);
	void soltarSalida(SalidaMotor &salida);
	void ponerTipo(const QUuid &id, SalidaMotor &salida);
	obs_source_t *fuenteTapa(const QUuid &salida, Tapa tapa);
	void soltarTapas();
	QString ponerVideo(const Configuracion &c);
	QString ponerAudio(const Configuracion &c);
	void vigilarSalidas();
	void atenderCaidas(const QStringList &fuentes);
	void recargarFuenteWeb(const QUuid &clave);
	QHash<QUuid, qint64> ultimaCaida_;
	void vigilarEmision();
	void sincronizarSalidas();
	QUuid prepararFuente(const QUuid &id, const Contenido &contenido, const QString &nombre, bool edicion = false);
	void configurarFuente(Fuente &fuente, const Contenido &contenido);
	// Enseña el elemento «indice» de unas fotos o una lista.
	void ponerElemento(Fuente &fuente, int indice, bool conFundido);
	void ponerTiempo(Fuente &fuente);
	qint64 transcurrido(const Fuente &fuente) const;
	qint64 duracionPropia(const Fuente &fuente) const;
	// Los recuadros que la enseñan hay que volver a dibujarlos.
	void redibujar(const QUuid &clave);
	void avisarDespues(const QString &texto);
	void atenderPresentacion(const QUuid &clave, Fuente &fuente);
	QString carpetaConversiones_;
	// Una por archivo, aunque lo usen varias entradas.
	QHash<QString, std::shared_ptr<ConversionPdf>> conversiones_;
	std::thread limpieza_;
	std::atomic<bool> pararLimpieza_ = false;
	void limpiarPdfViejos();
	void atenderPropia(const QUuid &clave, Fuente &fuente, QList<QUuid> &terminadas);
	void construirEscena(Escena &escena, bool edicion = false);
	// La usa algo que está al aire o sonando.
	bool fuenteEnUso(const QUuid &clave) const;
	// Clave en «fuentes_» de una pieza de la copia en edición; nula si no lo es.
	QUuid claveDeEdicion(const QUuid &pieza) const;
	void soltarEscena(Escena &escena);
	void soltarDibujo(const QUuid &entrada);
	bool enUso(const QUuid &entrada) const;
	void soltarSobrantes();
	void aplicar();
	// Lleva a un lienzo lo que la sesión dice que se ve en esa salida.
	void aplicarSalida(const QUuid &id, SalidaMotor &salida);
	void aplicarRetorno();
	// El retorno vuelve a dibujar el lienzo de la Sala y suelta lo suyo.
	void espejarRetorno();
	// Lo que la tapa de verdad, que en el retorno puede ser la de la Sala.
	Tapa tapaVista(const QUuid &salida) const;
	void aplicarSonido();
	void orden(const QUuid &entrada, Orden orden);
	bool rebobinarSiTermino(const QUuid &entrada);
	void pulso();
	Fuente *principal(const QUuid &entrada);
	const Fuente *principal(const QUuid &entrada) const;
	void reproducirFuente(Fuente &fuente);
	void pausarFuente(Fuente &fuente);
	void rebobinarFuente(Fuente &fuente);
	void buscarEnFuente(Fuente &fuente, qint64 ms);

	bool iniciado_ = false;
	bool escuchar_ = true;
	Sesion *sesion_ = nullptr;
	QTimer reloj_;
	QElapsedTimer tiempo_;
	QHash<QUuid, Fuente> fuentes_;
	QHash<QUuid, Escena> escenas_;
	QHash<QUuid, SalidaMotor> salidas_;
	// Audios que suenan, por su canal del lienzo principal. Al quitarlos se quedan un
	// momento, mientras se apagan.
	struct Canal {
		uint32_t canal = 0;
		obs_source_t *puesta = nullptr; // Sin referencia; nulo mientras se apaga.
		qint64 soltar = -1;
	};
	QHash<QUuid, Canal> canales_;
	Callador callador_;
	void soltarFuente(Fuente &fuente);
	void tomarAudio(Fuente &fuente);
	// Un corte dura dos cuadros: no se ve, y el sonido no chasquea.
	static constexpr int corteMs = 60;
	int duracionDeCambio() const;
	// Para el sonido: nunca menos de lo que tarda un audio en arrancar.
	int duracionSuave() const { return std::max(150, duracionDeCambio()); }
	void atenderAudio(qint64 ahora);
	void vigilarMesa(qint64 ahora);
	void reiniciarEntrada(const QUuid &id);
	static void oirMezcla(void *motor, size_t mezcla, struct audio_data *datos);

	CrearAparato crearAparato_;
	QString tipoEntrada_;
	std::unique_ptr<Consultas> consultas_;
	// Compartidos con los hilos de las salidas, que pueden tardar en cerrarse.
	std::shared_ptr<Bus> busMesa_ = std::make_shared<Bus>();
	std::shared_ptr<Bus> busAudifonos_ = std::make_shared<Bus>();
	struct SalidaPropia {
		std::unique_ptr<SalidaDeAudio> salida;
		QString id;
		qint64 intento = -10000;
		bool ausente = false;
	};
	void atenderAmbiente(qint64 ahora);
	qint64 numeroDeHimno() const;
	Ambiente ambiente_;
	QUuid ambienteId_;
	double volumenAmbiente_ = -1;      // Lo que se está poniendo.
	double ambienteEnProyecto_ = -1;   // Para saber si el operador lo movió.
	bool acople_ = false;
	qint64 pulsoMasLargo_ = 0;
	// Entradas que falta mirar si están conectadas: (nombre, dispositivo).
	QList<std::pair<QString, QString>> porComprobar_;
	SalidaPropia salidaMesa_;
	SalidaPropia salidaAudifonos_;
	void atenderSalida(SalidaPropia &s, const QString &id, const std::shared_ptr<Bus> &bus, const QString &nombre,
					   qint64 ahora);
	QSet<QUuid> audifonos_;
	bool audifonosGeneral_ = false;
	qint64 usoAudifonos_ = -10000;
	Vigilancia vigilancia_;
	Mesa mesa_;
	QString mesaVigilada_;
	std::atomic<float> picoGeneral_ = 0;
	std::atomic<qint64> saturoGeneral_ = -10000;
	// Los de los últimos tres segundos, por décimas.
	std::atomic<float> recientes_[30] = {};
	int rampaMs_ = 20;
	QHash<QUuid, Dibujo> dibujos_;
	// La composición que se está editando.
	std::unique_ptr<Escena> edicion_;
	QHash<QUuid, int> dibujadas_;
	QHash<QUuid, Transicion> ultimas_;
	qint64 peorPasadaNs_ = 0;
	qint64 retenidosNs_ = 0;
	qint64 retenidoPeorNs_ = 0;
	Transicion unaVez_ = Transicion::Fundido;
	bool haySoloUnaVez_ = false;
	// Protege lo que lee el hilo de gráficos: «salidas_», «previo_» y «escenaEdicion_».
	mutable QMutex mutex_;
	obs_source_t *previo_ = nullptr;
	obs_source_t *escenaEdicion_ = nullptr;

	obs_output_t *grabacion_ = nullptr;
	obs_encoder_t *video_ = nullptr;
	obs_encoder_t *audio_ = nullptr;
	QString archivoGrabacion_;
	QString codificador_;
	QElapsedTimer relojGrabacion_;
	qint64 pausadoMs_ = 0;
	qint64 pausadaEn_ = -1;

	// Lo de motor/extras.cpp.
	bool navegador_ = false;
	QString falloNavegador_;
	QString tipoCamaraVirtual_;
	QString carpetaNavegador_;
	obs_output_t *camaraVirtual_ = nullptr;
	QUuid salidaVirtual_;
	obs_output_t *repeticion_ = nullptr;
	obs_encoder_t *videoRepeticion_ = nullptr;
	obs_encoder_t *audioRepeticion_ = nullptr;
	std::atomic<bool> repeticionGuardada_ = false;
	void vigilarRepeticion();
	void soltarExtras();
	int segundosPorMinuto_ = 60;
	// Los archivos de la grabación en marcha y las copias en MP4 que se están haciendo.
	QStringList grabados_;
	QMutex mutexGrabados_;
	std::thread remux_;
	std::atomic<bool> remuxando_ = false;
	QStringList porConvertir_;
	void convertirGrabados();
	void atenderConversion();
	void aplicarPrioridad();
	// El codificador de una grabación local, con los ajustes del perfil.
	obs_encoder_t *codificadorLocal(const QString &codificador, const char *nombre);
	QString nombreDeArchivo(const QString &extension) const;

	Configuracion config_;
	QStringList secretos_;
	Letra letra_;
	QList<QUuid> salidasLetra_;
	QHash<QUuid, Tapa> tapas_;
	std::atomic<bool> retornoEspejo_ = true;
	std::atomic<bool> retornoSeparado_ = false;
	std::atomic<bool> patenteEnRetorno_ = false;
	qint64 retornoIgualEn_ = -1; // Cuándo acaba de volver a ser como la Sala.
	AvisoEnSala avisoEnSala_;
	QHash<QUuid, obs_source_t *> fuentesTapa_;
	QString carpetaMotor_;

	obs_service_t *servicio_ = nullptr;
	obs_output_t *emision_ = nullptr;
	obs_encoder_t *videoEmision_ = nullptr;
	obs_encoder_t *audioEmision_ = nullptr;
	// Las señales de la salida llegan por otros hilos.
	std::atomic<bool> conectada_ = false;
	std::atomic<bool> terminada_ = false;
	// Los reintentos los hace el motor, a ritmo constante: los de libobs se van
	// alargando hasta minutos.
	bool reconectando_ = false;
	bool intentando_ = false;
	bool huboConexion_ = false;
	int reintentos_ = 0;
	qint64 proximoIntentoMs_ = 0;
	// Lo contado por las conexiones anteriores de esta transmisión.
	int cuadrosAntes_ = 0;
	int perdidosAntes_ = 0;
	QElapsedTimer relojEmision_;
	uint32_t baseDibujo_ = 0;
	uint32_t baseCodificacion_ = 0;
	// Para la tasa de bits de los últimos segundos.
	qint64 bytesAntes_ = 0;
	qint64 medidoEn_ = 0;
	int kbps_ = 0;
};
