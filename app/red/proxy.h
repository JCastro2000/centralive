#pragma once

#include <QHostAddress>
#include <QList>
#include <QThread>

#include <functional>

class ParteProxy;

// Un paso intermedio en 127.0.0.1 por el que sale yt-dlp. Mira a qué dirección va cada
// conexión, también las redirecciones, y no deja llegar a equipos de la red local.
class ProxyFiltro {
public:
	// «permitida» y «puertoPermitido» las cambian las pruebas, que no salen de 127.0.0.1.
	explicit ProxyFiltro(std::function<bool(const QHostAddress &)> permitida = {},
						 std::function<bool(int)> puertoPermitido = {},
						 std::function<QList<QHostAddress>(const QString &)> resolver = {});
	~ProxyFiltro();

	// «http://127.0.0.1:puerto», o vacío si no se pudo abrir.
	QString direccion() const { return direccion_; }

private:
	QThread hilo_;
	ParteProxy *parte_ = nullptr;
	QString direccion_;
};
