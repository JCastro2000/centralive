#pragma once

#include "almacen.h"
#include "actualizador.h"
#include "boveda.h"
#include "dialogos.h"
#include "historial.h"
#include "midi.h"
#include "midi_entrada.h"
#include "monitor.h"
#include "transmitir.h"
#include "sala.h"

#include <QElapsedTimer>
#include <QMainWindow>
#include <QPointer>
#include <QSet>
#include <QSettings>
#include <QThread>

#include <atomic>

#include <QDateTime>
#include <memory>
#include <optional>

class Asistente;
class Editor;
class VistaEntradas;
class Mezclador;
class ControlPtz;
class PaginaCamara;
class PantallaConfiguracion;
class Preparacion;
class PanelCulto;
class PanelLateral;
class Teclado;
class QHBoxLayout;
class QNetworkAccessManager;
class Telefonos;
class QStackedWidget;

// Una banda de aviso de la parte de arriba.
struct Aviso {
	QString clave;
	QString titulo;
	QString texto;
	bool grave = false;
};

class ControlMando;
class FuenteMandos;
class FranjaRetorno;

class Ventana : public QMainWindow {
public:
	// «ajustes» recuerda el último proyecto y la carpeta de grabaciones.
	Ventana(Motor &motor, const QString &configuracion);
	~Ventana() override;

	Dialogos dialogos;
	// Las pruebas ponen aquí un envío fingido: con YouTube nada puede salir del equipo.
	std::function<QString(const DestinoEmision &destino, bool *falloCodificador)> arrancarEmision;

	// Abre el último proyecto, o uno vacío. Pregunta si no se puede.
	void abrirInicial();
	// La vez anterior el programa se cerró de golpe (ver cierres.h).
	void avisarCierreInesperado();
	// Windows está cerrando la sesión y lo nuestro ya quedó en orden.
	std::function<void()> alFinDeSesion;
	// El tamaño, la posición y si estaba maximizada. Falso si no hay nada recordado.
	bool restaurarGeometria();
	bool sinSuspension() const { return sinSuspension_; }
	// Trabaja con un proyecto sin guardarlo en ningún sitio (ejemplo y capturas).
	void usarSinGuardar(const Proyecto &proyecto, const QString &nombre);
	Sesion &sesion() { return *sesion_; }
	Telefonos &telefonos() { return *telefonos_; }
	SalidaSala &sala() { return *salidaSala_; }
	// El retorno, la pantalla del escenario (ventana/retorno.cpp). Con él apagado la
	// ventana queda igual que sin él.
	SalidaSala &retorno();
	bool retornoActivo() const;
	void ponerRetorno(bool activo);
	bool patenteEnRetorno() const;
	void ponerPatenteEnRetorno(bool poner);
	void enviarPrevioAlRetorno();
	void soloAlRetorno(const QUuid &id);
	void retornoIgual();
	void retornoNegro();
	// Abre la sala y el retorno si así quedaron.
	void iniciarSalidas();
	const Proyecto &proyecto() const { return *proyecto_; }
	const QString &ruta() const { return ruta_; }
	QStringList recientes() const;
	void abrirRuta(const QString &ruta);

	// Transmisión.
	void iniciarTransmision();
	void emitir(); // Ya preparado lo de YouTube.
	void detenerTransmision();
	// El título del aviso más grave de arriba, o vacío; y los de todos los visibles.
	QString alerta() const;
	QStringList alertas() const;
	// Mira el estado y pone al día los avisos. Se hace solo cada segundo.
	void vigilar();
	// De dónde se lee el estado; las pruebas lo sustituyen.
	std::function<EstadoTransmision()> estadoTransmision;

	// Lo que usa la pantalla de configuración.
	Motor &motor() { return motor_; }
	const Configuracion &configuracion() const { return config_; }
	Perfiles &perfiles() { return perfiles_; }
	QString clave() const;
	// El aviso de que hay una clave guardada pero no se puede descifrar, o vacío.
	QString claveIlegible() const;
	// Aplica, guarda en el perfil y, si se da, guarda la clave. Devuelve el motivo del fallo.
	QString aplicarConfiguracion(const Configuracion &configuracion, const std::optional<QString> &clave);
	QString cambiarPerfil(const QString &nombre);
	QString crearPerfil(const QString &nombre, const Configuracion &base);
	QString quitarPerfil();
	QString importarPerfil(const QString &ruta);
	QString motivoBloqueo() const;
	void abrirConfiguracion(const QString &seccion = {});
	void cerrarConfiguracion();
	// La página de la cámara PTZ.
	void abrirCamara();
	void cerrarCamara();
	ControlPtz &camara() { return *control_; }
	// Qué entrada es la imagen de la PTZ y cuál la cámara general.
	void ponerCamaras(const QUuid &ptz, const QUuid &general);
	void agregarSalida(const QString &nombre);
	void ponerMesa(const QUuid &entrada);
	void renombrarSalida(const QUuid &id, const QString &nombre);
	void quitarSalida(const QUuid &id);
	// La pantalla completa de la sala o de una salida agregada.
	SalidaSala &salidaDe(const QUuid &id);

	// Pregunta por una plantilla, crea la composición y abre el editor.
	void nuevaComposicion();
	void abrirEditor(const QUuid &composicion);
	// Sin preguntar por los cambios sin aplicar.
	void cerrarEditor();
	// El que está abierto, o nulo.
	Editor *editor() const { return editor_; }

	// Repetición y cámara virtual (ventana/extras.cpp).
	void alternarRepeticion();
	void guardarRepeticion();
	void alternarCamaraVirtual();
	void menuCamaraVirtual();
	// El asistente de primer inicio.
	void abrirAsistente();
	void cerrarAsistente();
	// Solo si este PC no se ha preparado nunca y no hay nada hecho.
	void asistenteSiPrimeraVez();
	Asistente *asistente() const { return asistente_; }
	// Los cambios del asistente, en un solo paso de deshacer.
	void cambiarDesdeAsistente(const std::function<void(Proyecto &)> &modificar);

	// Todas las entradas a la vez: en la ventana (sin monitor) o a pantalla completa en
	// uno que no sea de la sala ni de otra salida.
	void abrirVista(const QString &monitor = {});
	void cerrarVista();
	VistaEntradas *vista() const { return vista_; }
	QList<MonitorDelPc> monitoresParaVista() const;

	// Teclado MIDI o botonera. Las pruebas ponen un aparato inventado.
	void iniciarMidi(std::unique_ptr<AparatosMidi> aparatos, int cadaMs = 1000);
	QStringList aparatosMidi() const { return midi_ ? midi_->conectados() : QStringList(); }
	// El siguiente mensaje va a «con» en vez de actuar; vacío lo cancela.
	void aprenderMidi(std::function<void(const MensajeMidi &)> con) { aprender_ = std::move(con); }

	// El control de juego. Las pruebas ponen solo mandos virtuales.
	void iniciarMando(std::unique_ptr<FuenteMandos> fuente);
	ControlMando *mando() const { return mando_.get(); }
	// Lo enseñado a un control se guarda en el momento.
	QString guardarMando(const QJsonObject &mando);

	Actualizador &actualizador() { return *actualizador_; }

	// La lista de preparación y el canal de YouTube (ventana/preparacion.cpp).
	Preparacion &preparacion() { return *preparacion_; }
	// El paso «Control de juego» de la preparación; lo pone quien maneje el control.
	std::function<std::optional<Comprobacion>()> controlDeJuego;

	PanelLateral &lateral() { return *lateral_; }
	// El orden del culto. La cámara y el seguimiento se conectan en sus «Mandos».
	PanelCulto &culto() { return *culto_; }
	Teclado &teclado() { return *teclado_; }
	// Pone los atajos del perfil y registra los globales.
	void ponerAtajos();
	void mostrarAtajos();
	// Pregunta, enseña qué lleva y guarda el ZIP donde diga la persona.
	void guardarInforme();

protected:
	bool event(QEvent *evento) override;
	void closeEvent(QCloseEvent *evento) override;
	void resizeEvent(QResizeEvent *evento) override;
	bool nativeEvent(const QByteArray &tipo, void *mensaje, qintptr *resultado) override;

private:
	// Los teléfonos usan la sesión, los avisos y la bóveda como la propia ventana.
	friend class Telefonos;
	friend class Preparacion;
	// Un archivo de «Recibidos» que el operador acepta. Falso si no se admite.
	bool agregarRecibido(const QString &ruta, const QString &nombre);
	void pintarRecibidos(int cuantos);
	void pintarTelefonos(bool encendido, int conectados);
	void armar();
	void armarRetorno();
	void quitarRetorno(); // Antes de apagar: su miniatura dibuja con el motor.
	void pintarRetorno();
	bool retornoMudo() const;
	void agrandarRetorno();
	void conectarSalida(SalidaSala &salida);
	QString rotuloDeMonitor(const QString &monitor) const;
	void comprobarSalidas(QList<Comprobacion> &lista);
	FranjaRetorno *franja_ = nullptr;
	QPointer<QWidget> ampliado_;
	QWidget *armarBarra();
	QWidget *armarMonitores();
	QWidget *armarEstado();
	void armarMenuAgregar();
	bool admiteAtajo(const QString &accion) const;
	void recibirMidi(quint32 crudo);
	void volumenMidi(const QString &accion, double volumen);
	void asentarVolumenesMidi();
	void revisarVista();
	void ejecutarAtajo(const QString &accion);
	void alternarLogo(const QUuid &salida);
	QString conAtajo(const QString &texto, const QString &accion) const;

	void cargar(const Proyecto &proyecto, const QString &ruta);
	// Toda modificación de la bóveda pasa por aquí.
	void cambiar(const QString &accion, const std::function<void(Proyecto &)> &modificar);
	void bovedaCambiada();
	void actualizar();
	void deshacer(bool rehacer);
	bool guardarAhora();
	// Guarda lo pendiente; si no se puede, pregunta. Falso si hay que quedarse.
	bool asegurarGuardado(const QString &salir);
	bool hayAlgoEnUso() const;
	bool enUso(const QUuid &id) const;
	void avisar(const QString &texto);

	void nuevo(const Proyecto &inicial = {});
	void abrir();
	bool guardarComo();
	// Antes de cambiar de proyecto. Falso si el operador se arrepiente.
	bool dejarProyecto();
	void agregarArchivos(const QStringList &rutas);
	void agregarUna(Entrada entrada);
	void menuEntrada(const QUuid &id, const QPoint &punto);
	void menuVolumen(const QUuid &id, const QPoint &punto);
	void cambiarContenido(const QUuid &id, const QString &dato);
	void quitar(const QUuid &id);
	void revisarFaltantes();
	void buscarFaltantes();
	void anotarReciente(const QString &ruta);
	void abrirAjustes(const QUuid &id);
	// En las composiciones, el editor; en lo demás, los ajustes.
	void abrirEntrada(const QUuid &id);
	void alternarGrabacion();
	void menuMas();
	void menuGrabar();
	void vigilarWeb();
	void paginaCaida(const QString &nombre, const QUuid &id, bool recargada);
	void actualizarPagina(const QUuid &id);
	void marcarCaidas();
	void terminarSesion();
	void ajustarAlto();
	QHash<QUuid, bool> paginasCaidas_; // Si se recargó sola.
	void comprobarWeb(const QString &clave, const QString &nombre, const QString &direccion);
	QNetworkAccessManager *redWeb_ = nullptr;
	QSet<QString> webVistas_;
	void armarExtras(QHBoxLayout *fila);
	void actualizarExtras();
	// Se pone sola al grabar o transmitir, si así se eligió.
	void repeticionSola();
	void repeticionGuardada(const QString &archivo);
	void agregarABoveda(const QString &archivo);
	QPushButton *guardarRepeticion_ = nullptr;
	QPushButton *mas_ = nullptr;
	QString ultimaRepeticion_;
	void alternarTransmision();
	void ofrecerSeguir();
	bool empezarGrabacion();
	// «deFondo» es la revisión periódica: no mira el disco cada vez.
	QList<Comprobacion> comprobaciones(bool deFondo = false);
	void capturarSalida(const QUuid &id);
	void usarPerfil();
	void fijarAviso(const Aviso &aviso);
	void quitarAviso(const QString &clave);
	void pintarAvisos();
	QString avisosPuestos_;
	int avisoVisto_ = 0;
	void abrirFiltros(const QUuid &id);
	void abrirOpciones(const QUuid &id);
	QString carpetaGrabaciones() const;
	QString rutaSinTitulo() const;
	QString carpetaPlantillas() const;
	void guardarPlantilla();
	void nuevoDesde(const QString &plantilla);
	void llevar();
	void copiaTerminada(const Almacen::ResultadoLlevar &resultado);
	Asistente *asistente_ = nullptr;
	VistaEntradas *vista_ = nullptr;
	// El monitor de la vista a pantalla completa; vacío si va dentro de la ventana.
	QString monitorVista_;
	std::unique_ptr<EntradaMidi> midi_;
	LectorMidi lectorMidi_;
	std::function<void(const MensajeMidi &)> aprender_;
	// Lo movido con un mando, a la espera de entrar en la bóveda; la general, con id nulo.
	QHash<QUuid, double> volumenesMidi_;
	QTimer asentarMidi_;
	std::unique_ptr<Actualizador> actualizador_;
	QThread *copia_ = nullptr;
	std::atomic<bool> cancelarCopia_ = false;

	Motor &motor_;
	const QString configuracion_;
	QSettings ajustes_;
	std::unique_ptr<Proyecto> proyecto_;
	std::unique_ptr<Sesion> sesion_;
	std::unique_ptr<Historial> historial_;
	std::unique_ptr<SalidaSala> salidaSala_;
	// Las de las salidas agregadas, según hagan falta.
	QHash<QUuid, SalidaSala *> otrasSalidas_;
	Perfiles perfiles_;
	Configuracion config_;
	QUuid filtrosCopiados_;
	QStackedWidget *pantallas_ = nullptr;
	// Los monitores y la bóveda o, en su lugar, el editor. La barra y los avisos quedan.
	QStackedWidget *centro_ = nullptr;
	Editor *editor_ = nullptr;
	PantallaConfiguracion *configurando_ = nullptr;
	std::unique_ptr<ControlPtz> control_;
	std::unique_ptr<ControlMando> mando_;
	PaginaCamara *paginaCamara_ = nullptr; // Se crea al abrirla la primera vez.
	// Cuadros perdidos hace diez segundos, para saber si va a peor.
	QList<EstadoTransmision> recientesEstados_;
	// Los que se quedan hasta que el operador los cierra.
	QList<Aviso> fijos_;
	// Cuándo se ocultó cada uno de los pasajeros.
	QHash<QString, QElapsedTimer> ocultos_;
	bool preparandoEmision_ = false;
	bool mesaOculta_ = false; // Hasta transmitir o grabar.
	QList<Aviso> pasajeros_;
	QFrame *bandaAlerta_ = nullptr;
	QString bandaPintada_;
	QPushButton *transmitir_ = nullptr;
	QPushButton *logoYouTube_ = nullptr;
	QPushButton *logoSala_ = nullptr;
	QString ruta_; // Vacía: proyecto sin título.
	QString nombreFijo_;
	// Falso con el ejemplo: nunca se guarda ni se pregunta.
	bool guardar_ = true;
	// No se pudo abrir el último: no se escribe nada hasta que se diga dónde.
	bool retenido_ = false;
	bool pendiente_ = false;
	bool sinSuspension_ = false;
	struct os_inhibit_info *suspension_ = nullptr;
	QTimer guardado_;

	Boveda *boveda_ = nullptr;
	Mezclador *mezclador_ = nullptr;
	PanelLateral *lateral_ = nullptr;
	PanelCulto *culto_ = nullptr;
	std::unique_ptr<Teclado> teclado_;
	std::unique_ptr<Telefonos> telefonos_;
	std::unique_ptr<Preparacion> preparacion_;
	QPushButton *botonRecibidos_ = nullptr;
	QPushButton *botonTelefonos_ = nullptr;
	// El estado de la mesa, siempre arriba.
	QLabel *estadoMesa_ = nullptr;
	// Los avisos del audio; los pone vigilar().
	void avisosDeAudio();
	bool oculto(const QString &clave) const;
	void mostrarMezclador();
	// Con la mesa configurada, los videos nuevos suenan en ella y vuelven en la mezcla.
	void destinoInicial(Proyecto &p, const QList<QUuid> &nuevas) const;
	QDateTime sinSenalDesde_;
	Monitor *previo_ = nullptr;
	Monitor *youtube_ = nullptr;
	Monitor *salaMonitor_ = nullptr;
	QMenu *menuAgregar_ = nullptr;
	QLabel *nombre_ = nullptr;
	QLabel *guardadoTexto_ = nullptr;
	QPushButton *deshacer_ = nullptr;
	QPushButton *rehacer_ = nullptr;
	QPushButton *grabar_ = nullptr;
	QLabel *tiempoGrabando_ = nullptr;
	QLabel *notaPrevio_ = nullptr;
	QLabel *notaYouTube_ = nullptr;
	QPushButton *ajustesPrevio_ = nullptr;
	QPushButton *fundido_ = nullptr;
	QPushButton *corte_ = nullptr;
	QPushButton *negroYouTube_ = nullptr;
	QPushButton *independiente_ = nullptr;
	QPushButton *sigue_ = nullptr;
	QPushButton *negroSala_ = nullptr;
	QPushButton *monitorSala_ = nullptr;
	QLabel *aviso_ = nullptr;
	QLabel *datos_ = nullptr;
	QLabel *hora_ = nullptr;
	QTimer avisoFin_;
	struct os_cpu_usage_info *procesador_ = nullptr;
};
