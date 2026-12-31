#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>

// El canal de YouTube sin red ni pantalla: programas regulares, título, horarios, qué
// transmisión se toca y qué hay que escribir en ella.
namespace Canal {

struct Programa {
	QString id;
	QString nombre;        // El que va en el título.
	int dia = 6;           // 1 lunes … 7 domingo.
	QTime hora{10, 0};
	int antesMin = 180;    // Desde cuánto antes se prepara.
	int despuesMin = 120;  // Hasta cuánto después de la hora.
	QString miniatura;     // Archivo dentro de la carpeta de miniaturas.
	QString privacidad = QStringLiteral("public"); // «unlisted» o «private».
	QString descripcion;
	// Solo el programa especial, que se elige a mano.
	bool especial = false;
	QString tituloEntero; // Escrito entero; vacío: con el formato.
	QDate fecha;          // Preparado para ese día; sin ella, vale al elegirlo.
	bool conHora = false;
	bool usado = false;   // Su transmisión ya pasó.

	bool operator==(const Programa &) const = default;
	// Solo se usa con nombre y miniatura.
	bool completo() const
	{
		return !(nombre.trimmed().isEmpty() && (!especial || tituloEntero.trimmed().isEmpty())) &&
			   !miniatura.isEmpty();
	}
	QJsonObject aJson() const;
	static Programa deJson(const QJsonObject &objeto);
};

struct Ajustes {
	QList<Programa> programas;
	QList<Programa> especiales; // Los últimos, para reutilizarlos; el más nuevo primero.
	static constexpr int especialesRecordados = 8;
	QString formato = QStringLiteral("{programa} - {fecha}");
	QString fecha = QStringLiteral("dd-MM-yyyy");
	bool preparar = false;  // «Preparar YouTube al abrir».
	bool alTransmitir = true; // Sin ninguna en espera: crearla al transmitir.
	bool paraNinos = false; // Lo que se declara a YouTube al crear.
	// Cuándo se ve la lista al abrir: «auto», «siempre», «toca» o «nunca».
	QString mostrar = QStringLiteral("auto");

	bool operator==(const Ajustes &) const = default;
	static Ajustes deFabrica(); // Los tres programas, sin nombre ni miniatura.
	QJsonObject aJson() const;
	static Ajustes deJson(const QJsonObject &objeto);
	const Programa *programa(const QString &id) const;
};

// «Sábado en la mañana».
QString etiqueta(const Programa &p);
QString nombreDelDia(int dia);

struct FormatoFecha {
	QString id;
	QString ejemplo;
};
QList<FormatoFecha> formatosDeFecha();
QString escribirFecha(const QDate &fecha, const QString &formato);
QString titulo(const QString &formato, const QString &programa, const QDate &fecha, const QString &formatoFecha);
// El de un programa en esa fecha.
QString tituloDe(const Ajustes &a, const Programa &p, const QDate &fecha);
// Por qué YouTube no admitiría ese título, o vacío.
QString revisarTitulo(const QString &titulo);

// Una vez concreta de un programa: cuándo empieza y entre qué horas se prepara.
struct Ocurrencia {
	QString programa;
	QDate fecha;
	QDateTime inicio, desde, hasta;
	// Elegida a mano fuera de horario: nada se crea ni se cambia solo.
	bool fueraDeHorario = false;

	bool contiene(const QDateTime &ahora) const { return ahora >= desde && ahora <= hasta; }
	// Lo que se recuerda de una transmisión va con su horario, no con el programa.
	QString clave() const { return fecha.toString(Qt::ISODate) + u' ' + inicio.time().toString(QStringLiteral("HH:mm")); }
};

// La de ese programa en ese día, con las horas en la zona de «zona».
Ocurrencia ocurrencia(const Programa &p, const QDate &fecha, const QDateTime &zona);
// Las de ayer, hoy y mañana de los programas completos.
QList<Ocurrencia> cercanas(const Ajustes &a, const QDateTime &ahora);
// El especial preparado para hoy que manda ahora, si lo hay. Gana al regular.
std::optional<Ocurrencia> especialDeHoy(const Ajustes &a, const QDateTime &ahora);
// La que toca preparar ahora por día y hora; si se cruzan, la de hora más próxima. Solo
// programas regulares: un especial nunca sale de aquí.
std::optional<Ocurrencia> enHorario(const Ajustes &a, const QDateTime &ahora);
// Si hoy hay algún programa completo.
bool hoyToca(const Ajustes &a, const QDateTime &ahora);
// La siguiente que empezará a prepararse.
std::optional<Ocurrencia> siguiente(const Ajustes &a, const QDateTime &ahora);

struct Transmision {
	QString id, titulo, descripcion, categoria, privacidad, estado, flujo;
	QDateTime inicio, fin;
	QDateTime empezo; // Cuándo salió al aire.
	bool enVivo() const { return estado == u"live" || estado == u"liveStarting"; }
	bool proxima() const
	{
		return estado == u"created" || estado == u"ready" || estado == u"testing" || estado == u"testStarting";
	}
	// «Emitir ahora» en Studio deja una sin hora, o con una de relleno.
	bool sinHora() const { return !inicio.isValid() || inicio.date().year() < 2000; }
	static Transmision deJson(const QJsonObject &recurso);
};

struct Eleccion {
	enum class Tipo { Ninguna, Una, Dudosa };
	Tipo tipo = Tipo::Ninguna;
	// Con «Una», la primera; con «Dudosa», entre las que hay que elegir.
	QList<Transmision> candidatas;
	// Si no hay ninguna del horario: las próximas sin hora o con una ya pasada. Solo se
	// ofrecen; nunca se eligen solas.
	QList<Transmision> sueltas;
};

// Solo las próximas vinculadas a «flujo» y programadas dentro del horario; con varias,
// la más cercana a la hora, y si dos quedan casi igual, hay que preguntar.
Eleccion elegirTransmision(const QList<Transmision> &proximas, const QString &flujo, const Ocurrencia &oc,
						   const QList<Ocurrencia> &otras, const QDateTime &ahora = {});

// Lo que se recuerda de la transmisión de un horario.
struct Recuerdo {
	QString transmision;
	bool elegida = false; // La escogió el operador en la lista.
	QString tituloManual, miniaturaManual; // Puestos en el programa para hoy.
	bool tituloRestaurado = false; // El manual es «Volver al anterior»: solo para esa transmisión.
	QString tituloAntes, tituloEnviado, tituloPuesto; // Puesto: confirmado al releer.
	bool respetarTitulo = false; // Lo cambiaron en YouTube.
	// El que había antes de que el programa escribiera por primera vez.
	bool escrito = false;
	QString tituloOriginal;
	QString miniaturaPuesta; // Huella de la que ya se subió.
	QDateTime horaTitulo, horaMiniatura;
	// Una creación pedida, por si la respuesta se perdió.
	QString creandoTitulo;
	QDateTime creandoInicio;
	bool creada = false;

	QJsonObject aJson() const;
	static Recuerdo deJson(const QJsonObject &objeto);
};

enum class Accion { Escribir, YaEsta, Respetar };
// Qué hacer con un título que ahora es «actual» y debería ser «deseado».
Accion queHacerConElTitulo(const Recuerdo &r, const QString &actual, const QString &deseado);

} // namespace Canal
