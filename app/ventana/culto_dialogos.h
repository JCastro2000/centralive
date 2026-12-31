#pragma once

#include "automatizacion.h"
#include "atajos.h"
#include "lectura_programa.h"
#include "proyecto.h"

#include <QDialog>
#include <QImage>

#include <functional>

// Las ventanas del orden del culto. Ninguna es modal: el programa se sigue manejando
// mientras están abiertas, y nada cambia hasta aceptar.

// Lo leído de una foto (o de un texto, sin imagen) para corregirlo, con la foto al lado
// y lo dudoso marcado. «aceptar» recibe solo lo marcado.
QDialog *revisarPrograma(QWidget *parent, const QImage &foto, const QList<Propuesta> &propuestas,
						 const TituloDeHimno &titulo, std::function<void(const QList<Propuesta> &)> aceptar);

QDialog *pegarPrograma(QWidget *parent, std::function<void(const QString &)> leer);

QDialog *asignarRoles(QWidget *parent, const Proyecto &proyecto, const QUuid &pantalla,
					  std::function<void(const QUuid &ptz, const QUuid &general, const QUuid &pantalla)> guardar);

QDialog *editarAutomatizaciones(QWidget *parent, const Proyecto &proyecto, const Culto &culto,
								const Mandos &mandos, const QJsonObject &atajos,
								std::function<void(const QList<Automatizacion> &)> guardar);

// «Lanzar la cámara general en YouTube», «Esperar 2 s»…
QString describirPaso(const Paso &paso, const Proyecto &proyecto, const Culto &culto);
QString nombreDeDestino(DestinoCulto destino);
