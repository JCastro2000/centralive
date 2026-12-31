#pragma once

#include <QByteArray>

// Comprueba una firma ECDSA P-256 con SHA-256 usando Windows (BCrypt). La clave pública
// son los 64 bytes X e Y, y la firma los 64 de r y s, las dos en Base64. Falso ante
// cualquier cosa que no encaje, también si no hay clave.
bool firmaValida(const QByteArray &datos, const QByteArray &firmaBase64, const QByteArray &claveBase64);
