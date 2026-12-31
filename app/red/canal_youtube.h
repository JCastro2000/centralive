#pragma once

#include "canal.h"
#include "miniatura.h"
#include "youtube.h"

#include <QHash>
#include <QTimer>

// El canal conectado y la preparación de la transmisión: qué se toca, cuándo y qué se
// recuerda. Sin ventanas. Vive en el hilo de la interfaz y nunca lo detiene.
//
// Solo escribe en YouTube después de iniciar(), que el programa llama al abrir de
// verdad: ni el ejemplo ni las capturas lo hacen.

struct EntornoCanal {
	QString carpeta; // La de configuración; todo va en «canal» dentro.
	std::function<QDateTime()> ahora = [] { return QDateTime::currentDateTime(); };
	// La clave de transmisión guardada; vacía si no hay o no se transmite a YouTube.
	std::function<QString()> clave;
	std::function<QString(const QString &)> cifrar, descifrar;
	std::function<bool(const QUrl &)> abrirNavegador;
	DireccionesYoutube direcciones = DireccionesYoutube::google();
};

struct PasoCanal {
	enum class Estado {
		NoAplica,  // Sin canal, apagado o fuera de horario.
		Trabajando,
		Hecho,
		Atencion, // Hay que mirarlo.
	};
	Estado estado = Estado::NoAplica;
	QString texto;
	bool operator==(const PasoCanal &) const = default;
};

class CanalYoutube : public QObject {
public:
	explicit CanalYoutube(EntornoCanal entorno, QObject *parent = nullptr);
	~CanalYoutube() override;

	std::function<void()> alCambiar;
	// Para las pruebas.
	Youtube &youtube() { return *youtube_; }
	EntornoCanal &entorno() { return entorno_; }

	const Canal::Ajustes &ajustes() const { return ajustes_; }
	QString ponerAjustes(const Canal::Ajustes &ajustes); // Motivo del fallo, o vacío.

	// La cuenta.
	bool hayCliente() const { return !youtube_->cliente.id.isEmpty(); }
	bool conectado() const { return !youtube_->permiso.isEmpty() && !caducado_; }
	bool caducado() const { return caducado_; }
	bool conectando() const { return youtube_->entrando(); }
	QString nombreCanal() const { return nombreCanal_; }
	QString usuarioCanal() const { return usuarioCanal_; }
	QString importarCliente(const QByteArray &archivo);
	void conectar(std::function<void(const QString &motivo)> listo);
	void cancelarConexion() { youtube_->cancelarEntrada(); }
	// Revoca y borra. «aviso» queda vacío si Google lo confirmó.
	void desconectar(std::function<void(const QString &aviso)> listo);
	// Lo que nunca debe salir en registros ni informes.
	QStringList secretos() const;

	// Guarda una miniatura ya hecha y devuelve el nombre del archivo, o vacío.
	QString guardarMiniatura(const MiniaturaHecha &miniatura);
	// Lee, ajusta si hace falta y guarda. Devuelve el nombre, o vacío con el motivo.
	QString importarMiniatura(const QString &ruta, QString *motivo, QString *nota = nullptr);
	QString rutaMiniatura(const QString &archivo) const;

	// La preparación.
	void iniciar();
	bool iniciado() const { return iniciado_; }
	void revisar(); // Vuelve a leer YouTube ahora.
	void tic();     // Mira el reloj; lo hace solo cada pocos segundos.
	bool trabajando() const { return trabajando_; }

	PasoCanal pasoTitulo() const; // Con «Antes: «…»» si hay a qué volver.
	// El que había antes de que el programa cambiara el título; vacío si no hay que ofrecerlo.
	QString tituloAnterior() const;
	PasoCanal pasoMiniatura() const { return miniatura_; }
	PasoCanal pasoPermiso() const { return permisoPaso_; }
	// El horario que se prepara ahora, y su programa.
	std::optional<Canal::Ocurrencia> horario() const;
	const Canal::Programa *programa() const;
	bool elegidoAMano() const; // Con «Cambiar programa».
	QString tituloPrevisto() const;
	QString miniaturaPrevista() const; // Ruta, o vacía.
	// Cuando hay que elegir entre varias.
	QList<Canal::Transmision> candidatas() const { return candidatas_; }
	// Hay transmisiones sin hora esperando y aun así se puede pedir una nueva.
	bool puedeCrear() const { return puedeCrear_; }
	// Títulos de las que esperan con la misma clave, si son varias.
	QStringList juntas() const { return juntas_; }
	// El enlace de la que se está emitiendo o se emitió en este horario; vacío si no hay.
	QString enlace() const;
	bool enVivo() const { return !enVivo_.isEmpty(); }
	QString privacidad() const; // La de la transmisión, o la del programa.

	// Solo valen para esta transmisión. Devuelven por qué no se puede, o vacío.
	QString cambiarPrograma(const QString &id);
	// El especial: vale ahora, o queda preparado para su fecha.
	QString ponerEspecial(const Canal::Programa &especial);
	void volverAlAutomatico();
	QString editarTitulo(const QString &titulo);
	QString otraMiniatura(const QString &archivo); // Ya guardada con guardarMiniatura.
	void elegir(const QString &transmision);
	void crearAunqueHaya(); // Ya avisada la persona.

	// Al transmitir. Si hace falta, «antesDeEmitir» crea y vincula la transmisión y llama
	// a «empezar» al terminar o, a más tardar, al cumplirse el límite.
	bool necesitaPreparar() const;
	void antesDeEmitir(std::function<void()> empezar);
	void emisionEmpezada();
	void emisionTerminada();
	static constexpr int limiteDeFabricaMs = 8000; // Lo más que se retrasa transmitir.
	int limiteEmisionMs = limiteDeFabricaMs;
	int esperaEnVivoMs = 10000; // Entre miradas tras empezar.
	int miradasEnVivo = 30;
	void cambiarEnVivo(); // Ya confirmado por la persona.
	void volverAlTituloAnterior(); // Queda como puesto a mano.

	// Cuánto se espera para volver tras un fallo pasajero; las pruebas lo acortan.
	int esperaReintentoMs = 60000;

private:
	struct Eleccion {
		QString programa;
		Canal::Ocurrencia horario;
	};
	void cargar();
	void guardarEstado();
	QString guardarAjustes();
	void olvidarCuenta();
	void caducar();
	void leerCuenta(std::function<void(const RespuestaApi &)> listo);
	QString huellaDeAhora() const;
	bool mandaUnaPersona() const;
	void preparar();
	void buscarFlujo(const QString &clave, const QString &pagina);
	void buscarEnVivo();
	void buscarProximas(const QString &pagina);
	void mirarEspecial();
	void gastarEspecial(const QString &id);
	void decidir();
	void soltarEmision();
	void listoParaEmitir();
	void olvidarRestaurado();
	void seguirMirando();
	void dejarDeSeguir();
	bool deOtroHorario(const QString &transmision) const;
	void crearAhora();
	void vincular(const QString &id);
	void enlazar(const QString &id);
	void aplicar(const Canal::Transmision &t);
	void ponerTitulo(const Canal::Transmision &t, bool conOtraHora);
	void ponerMiniatura(const Canal::Transmision &t);
	void subir(const Canal::Transmision &t, const QString &archivo, const QByteArray &imagen, bool reintento);
	// Lo único que autoriza a escribir en una transmisión.
	bool puedeEscribir(const Canal::Transmision &t) const;
	void fallar(const RespuestaApi &r);
	void terminar();
	void ambos(PasoCanal::Estado estado, const QString &texto);
	void sinHorario();
	void cambiado();
	void olvidarPuesto(const QString &horario);
	Canal::Recuerdo &recuerdo();
	QString hora(const QDateTime &cuando) const;

	EntornoCanal entorno_;
	Youtube *youtube_;
	Canal::Ajustes ajustes_;
	QHash<QString, Canal::Recuerdo> recuerdos_; // Por clave de horario.
	std::optional<Eleccion> eleccion_;          // «Cambiar programa».
	QString nombreCanal_, usuarioCanal_;
	bool caducado_ = false;

	bool iniciado_ = false;
	bool trabajando_ = false;
	bool otraVez_ = false;
	bool canalLeido_ = false;
	bool puedeCrear_ = false;
	QStringList juntas_;
	std::function<void()> porEmitir_; // «Transmitir», esperando.
	QTimer plazoEmision_, mirarEnVivo_;
	bool crearAhora_ = false; // La vuelta en marcha puede crearla.
	bool alAire_ = false;
	QDateTime inicioEmision_;
	int miradas_ = 0;
	QString forzado_;    // Horario en que se pidió crear aunque haya otras.
	QString emitido_;    // Horario en que se transmitió.
	QString enVivoPermitido_; // La que la persona confirmó cambiar al aire.
	QString enVivo_;
	QList<Canal::Transmision> candidatas_;
	PasoCanal titulo_, miniatura_, permisoPaso_;
	// De la vuelta en marcha.
	QString flujo_;
	QList<Canal::Transmision> proximas_, vivas_;
	Canal::Ocurrencia enCurso_;
	Canal::Transmision puesta_;

	QString huella_;
	QDateTime ultimaVuelta_;
	qint64 desfaseS_ = 0; // Reloj del PC menos el de YouTube.
	int fallosSeguidos_ = 0;
	QTimer reloj_, reintento_;
};
