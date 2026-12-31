#pragma once

#include "atajos.h"
#include "camara.h"
#include "direcciones.h"
#include "motor.h"

#include <QColor>
#include <QKeySequence>

#include <functional>

class QWidget;
struct Portapapeles;

// Todo lo que pregunta el programa. Las pruebas cambian estas funciones para
// contestar sin nadie delante; las que se dejan como están son las del sistema.
struct MonitorDelPc {
	QString id;
	QString nombre;
	bool principal = false;
};

struct Dialogos {
	Dialogos();

	// Devuelve el índice del botón elegido; -1 si se cerró con Escape.
	std::function<int(QWidget *, const QString &titulo, const QString &texto, const QStringList &botones)> elegir;
	std::function<QStringList(QWidget *, const QString &titulo, const QString &filtro)> abrirArchivos;
	std::function<QString(QWidget *, const QString &titulo, const QString &filtro)> abrirArchivo;
	std::function<QString(QWidget *, const QString &titulo, const QString &ruta, const QString &filtro)> guardarArchivo;
	std::function<QString(QWidget *, const QString &titulo, const QString &actual)> carpeta;
	// Vacío si se cancela.
	std::function<QString(QWidget *, const QString &titulo, const QString &actual, bool variasLineas)> texto;
	// No válido si se cancela.
	std::function<QColor(QWidget *, const QString &titulo, const QColor &actual)> color;
	std::function<void(const QString &ruta)> mostrarEnCarpeta;
	// Atajos globales de Windows.
	std::function<RegistroGlobal(quintptr ventana, int id, const QKeySequence &teclas)> registrarGlobal;
	std::function<void(quintptr ventana, int id)> quitarGlobal;
	// Se llama desde el hilo de la copia en cada parte; las pruebas lo usan para detenerla.
	std::function<void()> alCopiarParte;
	std::function<QList<Motor::Camara>()> camaras;
	// A qué direcciones pregunta «Buscar cámara».
	std::function<QList<DestinoPtz>()> direccionesCamara;
	std::function<QList<Motor::Camara>()> pantallas;
	std::function<QList<Motor::Camara>()> ventanas;
	std::function<QList<Motor::Camara>()> microfonos;
	std::function<QList<Motor::Camara>()> salidasDeAudio;
	// Los monitores de este PC, para el asistente y la vista de entradas.
	std::function<QList<MonitorDelPc>()> monitores;
	// Para el asistente: referencia nueva a una fuente suelta de ese aparato, o nulo.
	std::function<obs_source_t *(const QString &id)> abrirCamara;
	std::function<obs_source_t *(const QString &tipo, const QString &id)> abrirMicrofono;
	// Llama a «listo» cuando sepa si el servidor de emisión contesta, sin detener la
	// ventana mientras tanto.
	std::function<void(const QString &servidor, int puerto, std::function<void(bool)> listo)> probarConexion;
	// Bytes libres en el disco de esa carpeta.
	std::function<qint64(const QString &carpeta)> discoLibre;

	// Las redes del equipo, para elegir la dirección de los teléfonos.
	std::function<QList<Red>()> redes;
	// Lo que haya copiado, para pegarlo en «Recibidos».
	std::function<Portapapeles()> portapapeles;
	std::function<void(const QString &texto)> copiar;

	// Verdadero si se contesta que sí.
	bool confirmar(QWidget *parent, const QString &titulo, const QString &texto, const QString &si) const;
	void informar(QWidget *parent, const QString &titulo, const QString &texto) const;
};

// «Videos (*.mp4 …)», con las extensiones que admite el núcleo.
QString filtroDeArchivos(TipoContenido tipo);

// Los botones de los ajustes que abren otra ventana. Cambian «contenido».
struct MasAjustes {
	std::function<void(QWidget *, Contenido &)> filtros;
	std::function<void(QWidget *, Contenido &)> opciones;
};

// Ajustes de una entrada. Devuelve verdadero si se aceptó; «entrada» queda cambiada.
bool editarEntrada(QWidget *parent, const Proyecto &proyecto, const Dialogos &dialogos, Entrada &entrada,
				   const MasAjustes &mas = {});

// Devuelve verdadero si hay que buscarlos en una carpeta.
bool mostrarFaltantes(QWidget *parent, const QStringList &rutas);
