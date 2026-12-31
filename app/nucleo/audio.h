#pragma once

#include <QtGlobal>

// Cuentas de audio sin nada del motor.

// De amplitud (1 es el máximo) a dBFS, con suelo en «silencioDb».
inline constexpr double silencioDb = -120.0;
double aDb(double amplitud);
double deDb(double db);

// La vigilancia de la mesa (docs/AUDIO.md, A2). Se le pregunta a menudo con lo que se
// oyó desde la vez anterior.
class Vigilancia {
public:
	struct Tiempos {
		int sinSenalMs = 5000;   // Sin señal: se reinicia la entrada.
		int esperaAvisoMs = 4000; // Si tras reiniciar sigue igual, aviso.
		int reintentoMs = 10000; // Con el aviso puesto, cada cuánto se reinicia otra vez.
	};
	// Por qué no hay señal. «Bien» mientras no haya pasado el plazo.
	enum class Motivo { Bien, Ausente, Muda, Ceros, Baja };
	struct Muestra {
		bool presente = true; // El dispositivo está en el equipo.
		bool llego = false;   // Entregó audio.
		double pico = 0;      // Amplitud máxima de lo entregado.
	};

	void ponerTiempos(const Tiempos &t) { tiempos_ = t; }
	void ponerUmbralDb(double db) { umbralDb_ = db; }
	void reiniciar(qint64 ahora); // Empieza de cero, como recién puesta.
	// Devuelve verdadero si ahora hay que reiniciar la entrada.
	bool mirar(qint64 ahora, const Muestra &muestra);
	bool avisar() const { return avisar_; }
	// Todavía no ha llegado señal buena ni se ha dado por perdida.
	bool comprobando() const { return !visto_ && motivo_ == Motivo::Bien; }
	Motivo motivo() const { return motivo_; }
	// Desde que dejó de haber señal.
	qint64 sinSenalMs(qint64 ahora) const { return motivo_ == Motivo::Bien ? 0 : ahora - ultima_; }

private:
	Tiempos tiempos_;
	double umbralDb_ = -80;
	qint64 ultima_ = 0;     // Última señal buena.
	qint64 reiniciada_ = -1;
	// Cuándo entregó algo y cuándo algo distinto de cero, para saber qué está pasando.
	qint64 llegada_ = 0;
	qint64 conAlgo_ = 0;
	bool visto_ = false;
	bool avisar_ = false;
	Motivo motivo_ = Motivo::Bien;
};
