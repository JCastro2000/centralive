#pragma once

#include <QLocalServer>
#include <QLockFile>

#include <functional>
#include <memory>

// Una sola copia del programa por carpeta de configuración.
class Instancia {
public:
	explicit Instancia(const QString &configuracion);
	// Falso si ya hay otra: se le ha pedido que venga al frente.
	bool principal() const { return principal_; }
	// Otra copia se intentó abrir.
	std::function<void()> alLlamar;

private:
	std::unique_ptr<QLockFile> cerrojo_;
	QLocalServer servidor_;
	bool principal_ = false;
};
