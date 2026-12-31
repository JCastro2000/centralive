#pragma once

#include "accesos.h"
#include "recibidos.h"

#include <QJsonObject>
#include <QUuid>

// Lo único que la página de los teléfonos puede pedirle al programa. Todo se llama en
// el hilo de la ventana, con el permiso ya comprobado por el servidor.

struct Resultado {
	bool bien = true;
	QString mensaje; // Para quien lo pidió, también si salió bien.
};

class MandosRemotos {
public:
	virtual ~MandosRemotos() = default;
	// Lo que ese nivel puede ver: lo que está al aire y, para Operador, la bóveda.
	virtual QJsonObject estado(Acceso nivel) = 0;
	virtual QJsonObject consultar(const QString &consulta, const QString &texto) = 0;
	virtual QByteArray miniatura(const QUuid &entrada) = 0; // JPEG; vacía si no hay.
	virtual Resultado ordenar(const QString &orden, const QJsonObject &datos, const QString &quien) = 0;
	// Algo que llegó y va a «Recibidos». El archivo ya está comprobado.
	virtual Resultado recibir(const Recibido &recibido) = 0;
	// Entró, salió o se expulsó a alguien.
	virtual void conectadosCambiaron() {}
};
