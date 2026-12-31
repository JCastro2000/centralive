#pragma once

#include <QString>

#include <optional>

// A dónde puede apuntar una entrada de página web: una dirección http o https, o un
// archivo de este PC. Nada más: ni «chrome:», «javascript:» ni la puerta a los archivos
// que el módulo de OBS abre en «http://absolute/».
struct DireccionWeb {
	QString valor; // La dirección, o la ruta completa del archivo.
	bool local = false;
};

std::optional<DireccionWeb> direccionWeb(const QString &texto, QString *motivo = nullptr);
// Lo que se le da al navegador: un archivo va como «file:», sin permiso para leer otros.
QString urlDeNavegador(const QString &valor);
