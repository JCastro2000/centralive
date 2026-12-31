#pragma once

#include "atajos.h"

#include <QKeySequence>
#include <QObject>
#include <QPushButton>

#include <functional>

class QMainWindow;

struct AccionTeclado {
	QString id;
	QString nombre;
};

// Todo lo que admite un atajo, en el orden en que se enseña.
QList<AccionTeclado> accionesDeTeclado();
QString nombreDeAccion(const QString &id);
// «Ctrl+Mayús+A», «Espacio»…
QString nombreDeTeclas(const QString &teclas);
// Las teclas de una pulsación, como se guardan; vacío si solo son modificadores.
QString teclasDe(const class QKeyEvent &evento);

// Escucha el teclado de la ventana y los atajos globales de Windows. No actúa mientras
// se escribe en un campo ni con un diálogo o un menú abiertos, y mantener una tecla no
// repite nada.
class Teclado : public QObject {
public:
	// Registro de atajos globales: se puede sustituir.
	using Registrar = std::function<RegistroGlobal(int id, const QKeySequence &teclas)>;
	using Quitar = std::function<void(int id)>;

	explicit Teclado(QMainWindow &ventana);
	~Teclado() override;

	// Falso si la pantalla que se ve no admite esa acción.
	std::function<bool(const QString &accion)> admite;
	std::function<void(const QString &accion)> ejecutar;

	// Un atajo global que no quedó puesto, y por qué. «NoVale»: el perfil lo trae con
	// teclas que no se admiten en segundo plano y ni se intenta.
	enum class Fallo { Ninguno, Ocupado, Rechazado, NoVale };
	// Pone los atajos del perfil. Devuelve las acciones cuyo atajo global no se pudo
	// registrar.
	QStringList poner(const QJsonObject &cambios, const Registrar &registrar, const Quitar &quitar);
	// Si ese atajo global está registrado.
	bool global(const QString &accion, const QString &teclas) const;
	Fallo fallo(const QString &accion, const QString &teclas) const;
	// Ha llegado el atajo global «id».
	void pulsadoGlobal(int id);
	void soltarGlobales();

protected:
	bool eventFilter(QObject *objeto, QEvent *evento) override;

private:
	bool puede(const QString &accion) const;

	QMainWindow &ventana_;
	QJsonObject cambios_;
	struct Global {
		QString accion;
		QString teclas;
	};
	QHash<int, Global> globales_;
	QHash<QString, Fallo> fallos_; // Por «acción teclas».
	Quitar quitar_;
};

// Un botón que, al pulsarlo, recoge la siguiente combinación de teclas. Escape cancela.
class CapturaTeclas : public QPushButton {
public:
	CapturaTeclas(const QString &teclas, std::function<void(const QString &)> alCapturar);

protected:
	bool event(QEvent *evento) override;
	void focusOutEvent(QFocusEvent *evento) override;

private:
	void terminar();

	const QString teclas_;
	std::function<void(const QString &)> alCapturar_;
	bool capturando_ = false;
};

// La lista de atajos, para consultarla.
class QDialog *listaDeAtajos(QWidget *parent, const QJsonObject &cambios);

// Los atajos globales de Windows. «ventana» es su identificador nativo.
RegistroGlobal registrarAtajoGlobal(quintptr ventana, int id, const QKeySequence &teclas);
void quitarAtajoGlobal(quintptr ventana, int id);
// El id del atajo global que trae ese mensaje de Windows, o -1.
int atajoGlobalDe(const void *mensaje);
