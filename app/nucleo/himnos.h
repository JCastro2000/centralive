#pragma once

#include <QHash>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

#include <optional>

struct Himno {
	int numero = 0;
	QString titulo;
	QString autor;
	// Como en el archivo: cada una es lo que se ve de una vez.
	QStringList diapositivas;
	bool operator==(const Himno &) const = default;
};

struct Parte {
	QString nombre; // «Estrofa 1 · primera parte», «Coro».
	QString texto;  // Sin el número de estrofa; dos líneas como mucho.
};

// Las partes en el orden en que se cantan. La estrofa es la que lleva «1.» delante y lo
// que le sigue; el coro, lo que se repite o dice «coro».
QList<Parte> partesDe(const Himno &himno);

// Sin tildes, mayúsculas ni signos y con un solo espacio: para buscar.
QString sinAdornos(const QString &texto);

// El JSON del himnario. Vacío y el motivo si no vale.
QList<Himno> leerHimnario(const QByteArray &datos, QString *motivo);

// El himnario importado, con lo que se ha cambiado desde el programa guardado aparte:
// el archivo importado no se toca.
class Himnario {
public:
	// «carpeta» es la de los datos del programa.
	explicit Himnario(const QString &carpeta);
	int cuantos() const { return int(himnos_.size()); }
	// Copia el archivo a la carpeta de datos. Devuelve el motivo del fallo o vacío.
	QString importar(const QString &ruta);
	const Himno *buscar(int numero) const;
	// Los números que casan: primero el número exacto, luego el título y luego la letra.
	QList<int> buscar(const QString &texto, int maximo = 60) const;
	// El número que seguiría al último.
	int siguienteNumero() const;
	// Si se ha corregido o quitado uno del original.
	bool cambiado(int numero) const { return cambios_.contains(numero) && original_.contains(numero); }
	bool quitado(int numero) const { return cambios_.contains(numero) && !cambios_.value(numero); }
	// Devuelven el motivo del fallo o vacío.
	QString guardar(const Himno &himno);
	QString quitar(int numero);
	QString volverAlOriginal(int numero);
	// Lo que pasó al abrir, si algo no se pudo leer.
	QString aviso() const { return aviso_; }

private:
	struct Indice {
		QString titulo;
		QString letra;
	};
	void cargar();
	void componer();
	// Si no se puede guardar, lo cambiado vuelve a ser «antes».
	QString escribirCambios(const QMap<int, std::optional<Himno>> &antes);

	QString carpeta_;
	QString aviso_;
	QHash<int, Himno> original_;
	// Sin valor: quitado.
	QMap<int, std::optional<Himno>> cambios_;
	QMap<int, Himno> himnos_;
	QMap<int, Indice> indice_;
};
