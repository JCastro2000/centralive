#pragma once

#include <QString>

// Un secreto cifrado con DPAPI: solo lo puede leer este usuario de Windows en este PC.
// Con «clave» vacía se borra el archivo. Devuelve el motivo del fallo, o vacío.
QString guardarClave(const QString &ruta, const QString &clave);
// Lo mismo para guardarlo dentro de otro archivo, como texto. Vacío si falla.
QString cifrarTexto(const QString &texto);
QString descifrarTexto(const QString &cifrado);
// Vacía si no hay o no se puede descifrar; en el segundo caso «ilegible» queda cierto.
QString leerClave(const QString &ruta, bool *ilegible = nullptr);
