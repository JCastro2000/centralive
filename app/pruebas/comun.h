#pragma once

#include "almacen.h"
#include "encajar.h"
#include "historial.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <atomic>
#include <cstdio>

using namespace Qt::StringLiterals;

inline int comprobaciones = 0;
inline int fallos = 0;
// Para decir dónde se quedó una prueba que no termina.
inline std::atomic<int> ultimaLinea = 0;

inline void comprobar(bool correcto, const char *texto, const char *archivo, int linea)
{
	++comprobaciones;
	ultimaLinea = linea;
	if (correcto)
		return;
	++fallos;
	std::printf("FALLO en %s, línea %d: %s\n", archivo, linea, texto);
}

#define COMPROBAR(...) comprobar((__VA_ARGS__), #__VA_ARGS__, __FILE__, __LINE__)

inline constexpr auto YT = Salidas::youtube;
inline constexpr auto SALA = Salidas::sala;
inline const Destinos AMBAS{YT, SALA};

inline Entrada entrada(const QString &nombre, TipoContenido tipo = TipoContenido::Texto,
					   const QString &dato = {})
{
	Entrada e;
	e.nombre = nombre;
	e.contenido = {tipo, dato};
	return e;
}

inline void escribir(const QString &ruta, const QByteArray &datos)
{
	QFile archivo(ruta);
	COMPROBAR(archivo.open(QIODevice::WriteOnly));
	archivo.write(datos);
}

inline QByteArray leer(const QString &ruta)
{
	QFile archivo(ruta);
	return archivo.open(QIODevice::ReadOnly) ? archivo.readAll() : QByteArray();
}

inline QStringList copiasDe(const QString &carpeta)
{
	return QDir(carpeta + u"/copias"_s).entryList(QDir::Files, QDir::Name);
}

inline QJsonObject ajustesRaros()
{
	return {{u"clave que nadie conoce"_s, u"año ñandú «ü» \n"_s},
			{u"anidado"_s, QJsonObject{{u"lista"_s, QJsonArray{1, QJsonValue(), true, QJsonObject{{u"é"_s, -0.5}}}},
									   {u"vacío"_s, QJsonObject{}}}},
			{u"tope"_s, qint64(9007199254740992)},
			{u"impar"_s, qint64(9007199254740991)},
			{u"negativo"_s, qint64(-9007199254740991)}};
}

inline Proyecto proyectoCompleto(const QString &medio)
{
	Proyecto p;
	Entrada video = entrada(u"Video «niños»"_s, TipoContenido::Video, medio);
	video.destinoHabitual = Destinos{YT};
	video.contenido.audio = false;
	video.contenido.volumen = 0.25;
	video.contenido.retrasoAudioMs = 120;
	video.contenido.inicioMs = 1000;
	video.contenido.finMs = 9000;
	video.contenido.repetir = true;
	video.reproduccion = {AlTerminar::Negro, {}, false, false};
	p.agregar(video);
	p.agregar(entrada(u"Cámara"_s, TipoContenido::Camara, u"usb#vid_1"_s));
	p.agregar(entrada(u"Himnos"_s, TipoContenido::Himnos, u"25"_s));
	Entrada comp = entrada(u"Composición"_s, TipoContenido::Composicion);
	comp.destinoHabitual = Destinos{SALA};
	comp.piezas = {{{}, u"Fondo"_s, {TipoContenido::Imagen, medio}, {-10, 5, 800, 600}, false},
				   {{}, u"Texto"_s, {TipoContenido::Texto, u"línea 1\nlínea 2"_s}}};
	p.agregar(comp);

	const QUuid patio = p.agregarSalida(u"Patio «niños»"_s);
	p.agregarSalida(u"Sala cuna"_s);
	Entrada ajustada = entrada(u"Ajustada"_s, TipoContenido::Composicion);
	ajustada.destinoHabitual = {patio, YT};
	ajustada.contenido.ajustes = ajustesRaros();
	ajustada.contenido.filtros = {{{}, u"Uno"_s, u"tipo_a"_s, false, ajustesRaros()},
								  {{}, u"Dos"_s, u"tipo_b"_s, true, {}}};
	ajustada.piezas = {{{}, u"Recortada"_s, {TipoContenido::Video, medio, ajustesRaros(), ajustada.contenido.filtros},
						{0, 0, 100, 100}, true, {1, 2, 3, 4}}};
	for (Filtro &filtro : ajustada.piezas[0].contenido.filtros)
		filtro.ajustes = {{u"propio"_s, true}};
	p.agregar(ajustada);
	return p;
}

void probarBibliaSqlite();
void probarVisca();
void probarEdicion();
void probarGuardado();
void probarReproduccion();
void probarLienzo();
