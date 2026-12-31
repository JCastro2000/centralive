#pragma once

#include <QHash>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

#include <optional>

namespace Libros {

constexpr int cuantos = 66;
// Del 1 al 66.
QString nombre(int libro);
int capitulos(int libro);
// Los nombres y abreviaturas en español con los que se puede citar.
QStringList abreviaturas(int libro);
// El libro de ese nombre, abreviatura, código (OSIS, USFM) o nombre en inglés; 0 si no
// hay ninguno o hay varios que empiezan así.
int buscar(const QString &texto);

} // namespace Libros

struct Cita {
	int libro = 0;
	int capitulo = 1;
	int versiculo = 1;
	int hasta = 0; // 0: un solo versículo o el capítulo entero. Menor que versiculo: al revés.
	bool operator==(const Cita &) const = default;
};

// «Juan 3:16», «Sal 23:1-4», «1 co 13», «jn 3 16». Sin valor si no es una cita.
std::optional<Cita> leerCita(const QString &texto);
// Con «hasta» mayor que el versículo, «Juan 3:3-4».
QString nombreDeCita(int libro, int capitulo, int versiculo, int hasta = 0);

struct Biblia {
	using Capitulo = QMap<int, QString>;
	using Libro = QMap<int, Capitulo>;
	QString nombre;
	QMap<int, Libro> libros;
	// Los versículos que vienen juntos («3-4»): su texto está en el primero y aquí el
	// último, por clave().
	QHash<int, int> unidos;
	// Libros del archivo importado que no se reconocieron y quedan fuera.
	QStringList omitidos;

	static int clave(int libro, int capitulo, int versiculo)
	{
		return libro * 1000000 + capitulo * 1000 + versiculo;
	}
	// El versículo bajo el que está el texto de ese: él mismo o el primero de los unidos;
	// 0 si no está.
	int comienzo(int libro, int capitulo, int versiculo) const;
	// El último que abarca el que empieza ahí.
	int fin(int libro, int capitulo, int versiculo) const
	{
		return unidos.value(clave(libro, capitulo, versiculo), versiculo);
	}
	// El último del capítulo.
	int ultimo(int libro, int capitulo) const;

	bool hay(const Cita &cita) const;
	QString texto(int libro, int capitulo, int versiculo) const;
	int versiculos() const;
	// El versículo que sigue (1) o antecede (-1), cruzando capítulo y libro; falso en los
	// extremos.
	bool mover(Cita &cita, int sentido) const;
	// Los que contienen todo lo escrito, sin tildes ni mayúsculas.
	QList<Cita> buscar(const QString &texto, int maximo = 60) const;
	// Lo que falta: libros, capítulos y saltos en la numeración de los versículos.
	QStringList faltas() const;

	QByteArray aJson() const;
	static std::optional<Biblia> deJson(const QByteArray &datos);

private:
	// Sin adornos, para buscar; se llena a la primera búsqueda.
	mutable QList<std::pair<Cita, QString>> indice_;
};

// Parte un texto largo sin cortar palabras, mejor tras un signo.
QStringList trocear(const QString &texto, int maximo = 190);

// Lee Zefania, OpenSong, OSIS, USFM o USX (lo dice el contenido). Varios archivos son
// libros sueltos de la misma Biblia. El archivo no es de fiar: tiene límites de tamaño y
// profundidad y no se expanden entidades. Sin valor y el motivo si no vale.
std::optional<Biblia> importarBiblia(const QStringList &rutas, QString *motivo);

// Las Biblias instaladas en la carpeta de datos del programa.
class Biblias {
public:
	explicit Biblias(const QString &carpeta);
	QStringList nombres() const;
	// Nulo si no existe o está dañada.
	const Biblia *abrir(const QString &nombre);
	// Con el mismo nombre, la sustituye. Devuelve el motivo del fallo o vacío.
	QString guardar(Biblia biblia);
	void quitar(const QString &nombre);
	// El nombre tal como se guarda: sin nada que sirva para salirse de la carpeta.
	static QString nombreLimpio(const QString &nombre);

private:
	QString ruta(const QString &nombre) const;
	QString carpeta_;
	QString abierta_;
	Biblia biblia_;
};
