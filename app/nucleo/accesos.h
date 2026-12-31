#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

// Quién puede entrar desde un teléfono y qué puede pedir. Sin red: la hora se la dan.

enum class Acceso { Ninguno = 0, Ayudante = 1, Operador = 2 };

QString nombreDeNivel(Acceso nivel);
// Lo mínimo que hace falta para esa orden o consulta; Ninguno si no existe (se rechaza).
Acceso nivelDeOrden(const QString &orden);
Acceso nivelDeConsulta(const QString &consulta);
// El nombre que escribe quien entra: corto, en una línea y sin caracteres de control.
QString nombreLimpioDePersona(const QString &nombre);
// Una clave nueva al azar, sin letras que se confundan (l, 1, o, 0).
QString claveNueva(int largo = 8);
// Vacío si las dos valen; si no, por qué.
QString motivoDeClaves(const QString &ayudante, const QString &operador);

struct Conectado {
	quint64 id = 0;
	QString nombre;
	QString ip;
	Acceso nivel = Acceso::Ninguno;
	qint64 vistoMs = 0; // La última petición.
};

class Accesos {
public:
	static constexpr int claveMinima = 6;
	static constexpr int intentosPorEquipo = 5;
	static constexpr qint64 esperaMs = 5 * 60 * 1000;
	static constexpr qint64 duracionMs = 12 * 60 * 60 * 1000;
	static constexpr int sesionesMaximas = 40;
	// Entre todos los equipos, en diez minutos: quien cambia de dirección tampoco adivina.
	static constexpr int intentosEnTotal = 40;

	struct Resultado {
		QString ficha; // Vacía si no entró.
		Acceso nivel = Acceso::Ninguno;
		QString motivo;
		int estado = 200; // El de HTTP.
	};

	// Cambiar las claves cierra las sesiones.
	void ponerClaves(const QString &ayudante, const QString &operador);
	Resultado entrar(const QString &ip, const QString &clave, const QString &nombre, qint64 ahora);
	// Nulo si la ficha no existe, caducó o es de otro equipo.
	const Conectado *sesion(const QByteArray &ficha, const QString &ip, qint64 ahora);
	void salir(const QByteArray &ficha);

	QList<Conectado> conectados(qint64 ahora);
	void expulsar(quint64 id);
	void bloquear(const QString &ip);
	void desbloquear(const QString &ip) { bloqueados_.removeAll(ip); }
	bool bloqueado(const QString &ip) const { return bloqueados_.contains(ip); }
	QStringList bloqueados() const { return bloqueados_; }

private:
	struct Intentos {
		int fallos = 0;
		qint64 hasta = 0;
		qint64 ultimo = 0;
	};
	QString ayudante_, operador_;
	QHash<QByteArray, Conectado> sesiones_;
	QHash<QString, Intentos> intentos_;
	QList<qint64> recientes_;
	QStringList bloqueados_;
	quint64 siguiente_ = 0;
};
