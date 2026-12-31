#pragma once

#include <QHash>
#include <QJsonObject>
#include <QString>

#include <optional>

// Teclado MIDI o botonera: qué nota o mando hace qué. La asignación es
// {«nota:1:60»: «lanzar», «mando:1:7»: «volumen:general»} y va en la configuración.
struct MensajeMidi {
	enum class Tipo { Nota, Mando };
	Tipo tipo = Tipo::Nota;
	int canal = 1; // De 1 a 16.
	int numero = 0;
	int valor = 0; // De 0 a 127; una nota soltada es 0.
	bool operator==(const MensajeMidi &) const = default;

	// De las tres letras como las entrega Windows; vacío si no es nota ni mando.
	static std::optional<MensajeMidi> de(quint32 crudo);
	QString clave() const;
};

// «nota 60 (canal 1)».
QString nombreDeClaveMidi(const QString &clave);
// Las acciones que mueven un volumen: solo admiten un mando con recorrido.
bool esVolumenMidi(const QString &accion);
// La clave que ya tiene esa acción, o vacío.
QString claveMidiDe(const QJsonObject &asignacion, const QString &accion);
// Cada acción tiene una sola clave y cada clave una sola acción.
void asignarMidi(QJsonObject &asignacion, const QString &clave, const QString &accion);
void quitarMidi(QJsonObject &asignacion, const QString &accion);

struct OrdenMidi {
	QString accion;
	double volumen = -1; // De 0 a 1 en las de volumen; si no, -1.
};

class LectorMidi {
public:
	// Los botones actúan al pulsar (una nota, o un mando que pasa de la mitad); al
	// soltar no hacen nada.
	std::optional<OrdenMidi> leer(const QJsonObject &asignacion, const MensajeMidi &mensaje);

private:
	QHash<QString, int> ultimos_;
};
