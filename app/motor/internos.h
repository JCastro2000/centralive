#pragma once

#include <obs.h>

#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

// Lo que comparten las partes del motor.

inline QByteArray utf8(const QString &texto)
{
	return texto.toUtf8();
}

inline obs_data_t *aDatos(const QJsonObject &objeto)
{
	const QByteArray json = QJsonDocument(objeto).toJson(QJsonDocument::Compact);
	obs_data_t *datos = obs_data_create_from_json(json.constData());
	return datos ? datos : obs_data_create();
}

struct Contenido;
// Los ajustes de la fuente de navegador, siempre sin permisos sobre el programa.
obs_data_t *ajustesWeb(const Contenido &contenido);
// El servicio propio con el que las salidas de libobs saben a dónde enviar.
void registrarServicio();
// Barras, rejilla, bordes y círculo para ajustar un proyector.
QImage imagenDePrueba(int ancho, int alto);
// El tamaño con el que se arman las escenas.
void tamanoBase(uint32_t ancho, uint32_t alto);
