#pragma once

#include <QList>
#include <QString>

struct gs_texture;

// Capturar una pantalla o una ventana. Son fuentes propias sobre libobs: el módulo
// win-capture de OBS descarga archivos y escribe en ProgramData al cargarse.

struct Dispositivo {
	QString nombre;
	QString id;
};

inline constexpr auto tipoFuentePantalla = "transmision_pantalla";
inline constexpr auto tipoFuenteVentana = "transmision_ventana";

// Una vez, con libobs ya arrancado.
void registrarCapturas();
// Las pantallas; el id es su identificador de aparato.
QList<Dispositivo> pantallasDelPc();
// Las ventanas abiertas de otros programas; el id es «título\nclase\nprograma».
QList<Dispositivo> ventanasAbiertas();
bool hayPantalla(const QString &id);
bool hayVentana(const QString &id);

// Dibuja una captura girada 0, 90, 180 o 270 grados; «hdr» la baja a lo normal.
void dibujarCaptura(struct gs_texture *textura, int grados, bool hdr);

// Para las pruebas.
int capturasVivas();
int capturasLiberadasFueraDeHilo();
double milisegundosEnBuscar(const QString &id);
