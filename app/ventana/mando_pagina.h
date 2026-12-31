#pragma once

#include <QJsonObject>

class QWidget;
class Ventana;

// La página «Control de juego» de Configuración. «mando» es el de la copia que espera a
// Aplicar; lo que se enseña a un control se guarda en el momento.
QWidget *crearPaginaMando(Ventana &ventana, QJsonObject &mando);
