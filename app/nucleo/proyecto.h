#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QMargins>
#include <QRect>
#include <QSet>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QUuid>

#include <functional>

enum class TipoContenido {
	Camara,
	Video,
	Imagen,
	Texto,
	Himnos,
	Composicion,
	Fotos, // En secuencia.
	Lista, // De videos o audios.
	Audio,
	Color,
	Pantalla,
	Ventana,
	Web,
	CuentaRegresiva,
	Reloj,
	Titulo,
	Presentacion,
	CamaraRed,
	EntradaAudio,
};

// Extensiones, en minúsculas y sin punto, que se reconocen para ese tipo.
const QStringList &extensiones(TipoContenido tipo);
// «dato» es la ruta de un archivo.
bool esArchivo(TipoContenido tipo);
// Lleva varios archivos en «elementos».
bool tieneElementos(TipoContenido tipo);
// El programa decide cuándo se reproduce.
bool esReproducible(TipoContenido tipo);

struct Salida {
	QUuid id;
	QString nombre;
	bool operator==(const Salida &) const = default;
};

// Las dos salidas que existen siempre.
namespace Salidas {

inline constexpr QUuid youtube{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
inline constexpr QUuid sala{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2};
// La pantalla que ve el escenario. No está en la lista de salidas del proyecto: es de
// este PC, y la sesión y el motor la tienen siempre.
inline constexpr QUuid retorno{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3};

} // namespace Salidas

// Ids de salida.
using Destinos = QSet<QUuid>;

struct Filtro {
	QUuid id;
	QString nombre;
	QString tipo;
	bool activo = true;
	QJsonObject ajustes;
	bool operator==(const Filtro &) const = default;
};

// Un archivo de una lista o de una secuencia de fotos.
struct Elemento {
	QString ruta;
	bool activo = true;
	bool operator==(const Elemento &) const = default;
};

// Los ajustes con cada texto pasado por «cambiar», también los anidados.
QJsonObject cambiandoTextos(const QJsonObject &ajustes, const std::function<QString(const QString &)> &cambiar);

// A dónde va el sonido de algo. Con «Mesa» no entra en la transmisión: vuelve en la
// mezcla de la mesa.
enum class Recorrido { Transmision, Mesa, Ambos };

struct Contenido {
	TipoContenido tipo = TipoContenido::Texto;
	// Ruta, identificador de dispositivo o texto, según el tipo.
	QString dato;
	// Opciones de la fuente tal como las entiende el motor; aquí no se interpretan.
	QJsonObject ajustes;
	// En el orden en que se aplican.
	QList<Filtro> filtros;
	// Solo en fotos y listas, en orden.
	QList<Elemento> elementos;
	// Sonido y tiempo van con el contenido para que pasen a las piezas. En una
	// composición, los de la entrada son el control general.
	bool audio = true;
	double volumen = 1.0; // De 0 a 1.
	Recorrido recorrido = Recorrido::Transmision;
	bool mono = false;
	double balance = 0.5; // 0 izquierda, 1 derecha.
	int retrasoAudioMs = 0;
	int inicioMs = 0;
	int finMs = 0; // 0 es hasta el final; si no, mayor que inicioMs.
	// En bucle: nunca termina.
	bool repetir = false;
	bool operator==(const Contenido &) const = default;
};

struct Pieza {
	QUuid id;
	QString nombre;
	Contenido contenido;
	// En píxeles del lienzo de 1920x1080.
	QRect rectangulo{0, 0, 1920, 1080};
	bool visible = true;
	// Lo que se corta por cada lado; nunca negativo.
	QMargins recorte;
	// En grados, de 0 a 359, alrededor del centro del rectángulo.
	int giro = 0;
	bool volteoHorizontal = false;
	bool volteoVertical = false;
	// No se puede mover ni cambiar de tamaño con el ratón.
	bool bloqueada = false;
	// El contenido llena el rectángulo aunque se deforme.
	bool estirar = false;
	bool operator==(const Pieza &) const = default;
};

enum class AlTerminar { UltimoCuadro, VolverAnterior, IrAEntrada, Negro };

struct Reproduccion {
	AlTerminar alTerminar = AlTerminar::UltimoCuadro;
	// Solo se usa con IrAEntrada.
	QUuid entradaSiguiente;
	bool empezarAlLanzar = true;
	bool rebobinarAlSalir = true;
	bool operator==(const Reproduccion &) const = default;
};

inline constexpr int retrasoAudioMaximoMs = 5000;

struct Entrada {
	QUuid id;
	QString nombre;
	Contenido contenido;
	// Nunca vacío.
	Destinos destinoHabitual{Salidas::youtube, Salidas::sala};
	Reproduccion reproduccion;
	// Solo en composiciones. La primera tapa a las siguientes.
	QList<Pieza> piezas;
	bool operator==(const Entrada &) const = default;
};

// Sin imagen: audios, entradas de audio y listas que solo tienen audios.
bool soloAudio(const Contenido &contenido);

// Entrada con los valores iniciales de su tipo: las cámaras entran sin audio,
// porque el sonido viene de la mesa.
Entrada nuevaEntrada(TipoContenido tipo, const QString &nombre, const QString &dato = {});

struct Rechazo {
	QString ruta;
	QString motivo;
};

struct ResultadoVarios {
	QList<QUuid> creadas;
	QList<Rechazo> rechazados;
};

struct ResultadoCreacion {
	QUuid id;       // Nulo si se rechazó.
	QString motivo; // Vacío si se creó.
};

// La bóveda y las salidas. Las posiciones empiezan en 1 y son el número visible.
class Proyecto {
public:
	const QList<Entrada> &entradas() const { return entradas_; }
	// Los punteros dejan de valer al modificar el proyecto.
	const Entrada *buscar(const QUuid &id) const;
	int posicion(const QUuid &id) const; // 0 si no existe.

	// La entrada de audio que es la mesa de sonido; nulo si no se ha dicho.
	QUuid mesa() const { return mesa_; }
	void ponerMesa(const QUuid &id) { mesa_ = id; }
	// La entrada de audio del micrófono ambiente; nulo si no hay.
	QUuid ambiente() const { return ambiente_; }
	void ponerAmbiente(const QUuid &id) { ambiente_ = id; }
	// Lo marca el operador: se quita el silencio con que entra todo micrófono, pero con el
	// volumen a cero, para que solo suene cuando lo suba el automático o él mismo.
	void marcarAmbiente(const QUuid &id)
	{
		ambiente_ = id;
		if (const Entrada *e = buscar(id); e && !e->contenido.audio) {
			Entrada puesta = *e;
			puesta.contenido.audio = true;
			puesta.contenido.volumen = 0;
			actualizar(puesta);
		}
	}
	// Qué entrada es la imagen de la cámara PTZ y cuál la cámara general; nulo si no se
	// ha dicho.
	QUuid camaraPtz() const { return camaraPtz_; }
	QUuid camaraGeneral() const { return camaraGeneral_; }
	void ponerCamaraPtz(const QUuid &id) { camaraPtz_ = id; }
	void ponerCamaraGeneral(const QUuid &id) { camaraGeneral_ = id; }
	// El control de toda la transmisión.
	double volumenGeneral() const { return volumenGeneral_; }
	bool generalSilenciado() const { return generalSilenciado_; }
	void ponerGeneral(double volumen, bool silenciado)
	{
		volumenGeneral_ = volumen;
		generalSilenciado_ = silenciado;
	}

	// El orden del culto, los roles y las automatizaciones, tal como los escribe «Culto»:
	// aquí no se interpretan.
	const QJsonObject &culto() const { return culto_; }
	void ponerCulto(const QJsonObject &culto) { culto_ = culto; }

	const QList<Salida> &salidas() const { return salidas_; }
	const Salida *buscarSalida(const QUuid &id) const;
	// No vacío y solo con salidas que existen.
	bool destinoValido(const Destinos &destino) const;
	// Con id nulo se genera. Devuelve un id nulo si ya existe.
	QUuid agregarSalida(const QString &nombre, QUuid id = {});
	// Solo las extras: YouTube y Sala no cambian.
	bool renombrarSalida(const QUuid &id, const QString &nombre);
	// Desde la ventana se usa Sesion::quitarSalida, que protege lo que está al aire.
	bool quitarSalida(const QUuid &id);

	// Los id nulos se generan. Devuelve un id nulo si la entrada no es válida.
	QUuid agregar(Entrada entrada);
	ResultadoCreacion agregarArchivo(const QString &ruta);
	// Una entrada por archivo.
	ResultadoVarios agregarArchivos(const QStringList &rutas);
	bool actualizar(const Entrada &entrada);
	bool renombrar(const QUuid &id, const QString &nombre);
	bool mover(const QUuid &id, int nuevaPosicion);
	// Desde la ventana se usa Sesion::quitar, que protege lo que está al aire.
	// Las que iban a ella al terminar vuelven al último cuadro.
	bool quitar(const QUuid &id);
	// La copia queda justo después. Devuelve un id nulo si no existe.
	QUuid duplicar(const QUuid &id);

	// «origen» y «destino» son ids de entradas o de piezas. Los filtros se añaden.
	bool copiarFiltros(const QUuid &origen, const QUuid &destino);
	// Cambia el archivo o dispositivo de una entrada o pieza conservando lo demás.
	// Devuelve el motivo del rechazo, o vacío si se cambió.
	QString reemplazar(const QUuid &id, const QString &dato);
	// Rutas de entradas, piezas y elementos que no están en el disco, sin repetir.
	QStringList archivosQueFaltan() const;
	// Busca por nombre, también en subcarpetas. Devuelve las que siguen faltando.
	QStringList reubicar(const QString &carpeta);

	// La ruta relativa leída de un archivo que no apareció, para no perderla al
	// guardar en otra carpeta. Va por ruta absoluta: al cambiarla deja de usarse.
	void recordarRelativa(const QString &ruta, const QString &relativa) { relativas_.insert(ruta, relativa); }
	QString relativaRecordada(const QString &ruta) const { return relativas_.value(ruta); }

	QUuid agregarPieza(const QUuid &idComposicion, Pieza pieza);
	QUuid agregarPiezaDesdeBoveda(const QUuid &idComposicion, const QUuid &idEntrada,
								  const QRect &rectangulo = {0, 0, 1920, 1080});
	// «tamano» es el de la imagen o el video; si no es válido, la pieza ocupa todo el lienzo.
	ResultadoCreacion agregarPiezaDesdeArchivo(const QUuid &idComposicion, const QString &ruta,
											   const QSize &tamano);
	bool actualizarPieza(const QUuid &idComposicion, const Pieza &pieza);
	bool renombrarPieza(const QUuid &idComposicion, const QUuid &idPieza, const QString &nombre);
	bool moverPieza(const QUuid &idComposicion, const QUuid &idPieza, int nuevaPosicion);
	bool quitarPieza(const QUuid &idComposicion, const QUuid &idPieza);

	bool operator==(const Proyecto &) const = default;

private:
	Entrada *editable(const QUuid &id);
	// De una entrada o de una pieza.
	Contenido *contenidoDe(const QUuid &id);
	bool idEnUso(const QUuid &id) const;

	QList<Entrada> entradas_;
	QHash<QString, QString> relativas_;
	QUuid mesa_;
	QUuid ambiente_;
	QUuid camaraPtz_;
	QUuid camaraGeneral_;
	double volumenGeneral_ = 1.0;
	bool generalSilenciado_ = false;
	QJsonObject culto_;
	QList<Salida> salidas_{{Salidas::youtube, QStringLiteral("YouTube")},
						   {Salidas::sala, QStringLiteral("Sala")}};
};
