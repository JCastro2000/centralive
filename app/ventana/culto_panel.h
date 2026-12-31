#pragma once

#include "automatizacion.h"
#include "biblia.h"
#include "culto_dialogos.h"
#include "foto.h"
#include "motor.h"
#include "sesion.h"

#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
#include <QWidget>

#include <functional>

class ControlPtz;
class PanelLateral;
class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QPushButton;
struct Dialogos;

// Lo que el panel necesita de la ventana.
struct EntornoCulto {
	Motor &motor;
	PanelLateral &lateral;
	const Dialogos &dialogos;
	std::function<const Proyecto &()> proyecto;
	std::function<Sesion &()> sesion;
	// Toda modificación del proyecto pasa por aquí.
	std::function<void(const QString &accion, const std::function<void(Proyecto &)> &)> cambiar;
	// Empieza o detiene la grabación; devuelve el motivo del fallo o vacío.
	std::function<QString(bool)> grabar;
	std::function<void(const QString &)> avisar;
	std::function<QJsonObject()> atajos;
	ControlPtz &camara;
	std::function<const Configuracion &()> configuracion;
	// Hace una acción del retorno del catálogo común; falso si está apagado.
	std::function<bool(const QString &accion)> retorno;
};

// La pestaña «Orden»: el orden del culto y las automatizaciones. Es además quien hace
// los pasos de estas; la cámara y el seguimiento se conectan en los miembros de «Mandos».
class PanelCulto : public QWidget, public Mandos {
public:
	explicit PanelCulto(EntornoCulto entorno);

	// Tras cualquier cambio de lo que hay o de lo que se ve.
	void refrescar();
	// Antes de cambiar de proyecto.
	void reiniciar();

	const Culto &culto() const { return culto_; }
	// Sin preguntar. Deja el cambio en el proyecto y en deshacer.
	void cambiarCulto(const QString &accion, const std::function<void(Culto &)> &modificar);

	// Al siguiente trozo o punto (1) o al anterior (-1).
	void avanzar(int sentido);
	void irA(int punto);
	// Vuelve a donde se estaba antes del último salto.
	void volver();
	// El punto en el que se está, desde 0; -1 si no ha empezado.
	int punto() const { return indice_; }
	int parte() const { return parte_; }
	// Verdadero si las teclas del mando son del orden: lo último que se puso fue suyo.
	bool manda();
	// Por qué ese punto no se puede lanzar, o vacío.
	QString falta(const Punto &punto);

	void ejecutar(const QUuid &automatizacion);
	void ejecutarCasilla(int casilla);
	void detener();
	bool corriendo() const { return ejecutor_.corriendo(); }
	// Hay una automatización en marcha que mueve o enseña la PTZ.
	bool usaCamara() const { return ejecutor_.usaCamara(); }
	// Para los teléfonos: lo mismo que se lee aquí.
	QString nombreDelPunto(const Punto &punto) const { return nombreDe(punto); }
	// «Himno, paso 2 de 5: …»; vacío si no corre ninguna.
	QString marcha() const;
	QString avisoVisible() const;

	// Agrega lo escrito a mano («Himno 25», «Juan 3:16», «Oración»).
	void agregarEscrito(const QString &texto);
	void agregar(const QList<Propuesta> &propuestas);
	void mover(int de, int a);
	void leerFoto(const QString &ruta, const QString &idioma = {});
	bool leyendo() const { return lector_.leyendo(); }
	void revisarTexto(const QString &texto);

	QString revisar(const Paso &paso) override;
	QString hacer(const Paso &paso) override;
	QString alAire() override;
	bool ptzAlAire() override;
	QString taparPtz() override;
	bool muestraPtz(const Paso &paso) override;

private:
	const Proyecto &proyecto() const { return entorno_.proyecto(); }
	const OrdenCulto *actual() const { return culto_.orden(culto_.actual); }
	const Punto *puntoEn(int i) const;
	void conectarCamara();
	// Apunta cuándo dejó la PTZ de estar al aire: su fundido todavía la enseña.
	void mirarPtz();
	QString arrancar(const QUuid &automatizacion);
	QString nombreDe(const Punto &punto) const;
	// En cuántos trozos se avanza dentro del punto.
	int partes(const Punto &punto) const;
	// Verdadero si se puso.
	bool poner(int indice, int parte);
	bool ponerParte(const Punto &punto, int parte);
	QList<std::pair<Cita, int>> trozosDe(const QString &cita) const;
	QString ponerCita(const QString &cita, int trozo, const QList<QUuid> &salidas);
	QString ponerHimno(int numero, int parte, const QList<QUuid> &salidas);
	QList<QUuid> salidasDe(DestinoCulto destino, const Destinos &habitual) const;
	QList<QUuid> salidasDeLetra(DestinoCulto destino) const;
	void ponerLetra(const Letra &letra, const QList<QUuid> &salidas);
	void quitarMiLetra();
	QUuid entradaDe(const Paso &paso) const;
	QString faltaEntrada(const QUuid &id) const;
	QString faltaAutomatizacion(const QUuid &id) const;
	int himnoPara(const Paso &paso) const;

	void listar();
	void pintar();
	void menuOrden();
	void menuPunto(int fila, const QPoint &donde);
	void editarOrden(const std::function<void(OrdenCulto &)> &modificar, const QString &accion);
	void nuevoOrden(const QUuid &origen);
	void ordenDeFila();
	void elegirFoto();
	void fotoLeida(const QString &ruta, const LecturaFoto &lectura);
	void revisarPropuestas(const QImage &foto, const QList<Propuesta> &propuestas);

	EntornoCulto entorno_;
	Culto culto_;
	QJsonObject leido_;
	Ejecutor ejecutor_;
	QElapsedTimer reloj_;
	QTimer pulso_;
	LectorFoto lector_;
	QList<QPointer<QDialog>> ventanas_;

	int indice_ = -1;
	int parte_ = 0;
	QUuid puntoId_;
	int antes_ = -1;
	// Lo que había al aire tras la última acción del orden, y la letra que puso.
	QString huellaPuesta_;
	Letra letra_;
	// El himno del punto para el que corre una automatización.
	int contexto_ = 0;
	DestinoCulto destinoContexto_ = DestinoCulto::Habitual;
	bool deOrden_ = false;
	bool habiaPtz_ = false;
	// Hasta cuándo se ve todavía la PTZ que salió, según «reloj_».
	qint64 salePtz_ = -1;

	QComboBox *ordenes_ = nullptr;
	QMenu *menu_ = nullptr;
	QLineEdit *campo_ = nullptr;
	QListWidget *lista_ = nullptr;
	QLabel *aviso_ = nullptr;
	QLabel *viene_ = nullptr;
	QLabel *roles_ = nullptr;
	QWidget *marcha_ = nullptr;
	QLabel *paso_ = nullptr;
	QPushButton *anterior_ = nullptr;
	QPushButton *siguiente_ = nullptr;
	QPushButton *volver_ = nullptr;
	QPushButton *acciones_ = nullptr;
	QString pintado_;
	QString botonesPintados_;
	bool listando_ = false;
};
