#pragma once

#include "proyecto.h"

#include <functional>

struct ResultadoGuardado {
	bool correcto = false;
	QString motivo;
};

struct ResultadoCarga {
	bool correcto = false;
	Proyecto proyecto;
	// Si no es correcto, por qué. Si se usó una copia, aviso para el operador.
	QString motivo;
	QString copiaUsada; // Ruta de la copia; vacía si se cargó el archivo.
};

// El proyecto en disco, con las versiones anteriores en la subcarpeta «copias».
namespace Almacen {

inline constexpr int version = 1;
inline constexpr int copiasConservadas = 10;

ResultadoGuardado guardar(const Proyecto &proyecto, const QString &ruta);
ResultadoCarga cargar(const QString &ruta);

struct ResultadoLlevar {
	bool correcto = false;
	bool cancelado = false;
	QString motivo;
	QString archivo; // El proyecto ya copiado.
	int copiados = 0;
	qint64 bytes = 0;
	QStringList faltan; // Los que no estaban y no se pudieron llevar.
};

// Copia el proyecto y todos sus archivos a una carpeta nueva dentro de «destino»,
// para abrirlo en otro computador. Nunca escribe encima de algo que ya estaba.
// «libre» son los bytes disponibles allí. «seguir» se consulta mientras copia: si
// devuelve false se cancela y se borra solo la carpeta que creó esta copia.
ResultadoLlevar llevar(const Proyecto &proyecto, const QString &destino, const QString &nombre, qint64 libre,
					   const std::function<bool()> &seguir = {});

} // namespace Almacen
