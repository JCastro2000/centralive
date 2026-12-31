#pragma once

#include "seguimiento.h"

#include <memory>

// Las personas de una imagen, con YOLOX sobre ONNX Runtime. Usa la tarjeta gráfica con
// DirectML y, si no se puede, el procesador con pocos hilos.
class Detector {
public:
	// Nulo si el modelo no se puede cargar.
	static std::unique_ptr<Detector> cargar(const QString &modelo, bool tarjeta, int hilos = 2);
	~Detector();
	bool usaTarjeta() const;
	// Imagen BGRA. Las cajas van de 0 a 1; sin número ni color.
	QList<Seguimiento::Persona> buscar(const uchar *bgra, int ancho, int alto, int paso);

private:
	struct Dentro;
	explicit Detector(std::unique_ptr<Dentro> dentro);
	std::unique_ptr<Dentro> d_;
};
