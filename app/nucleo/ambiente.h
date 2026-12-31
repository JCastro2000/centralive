#pragma once

#include <QJsonObject>

// El micrófono ambiente (docs/AUDIO.md, A1): sube mientras hay un himno puesto y baja al
// quitarlo. Aquí solo se hacen las cuentas; el motor pone el volumen.
struct AjustesAmbiente {
	bool automatico = true; // Falso: manda siempre el volumen del mezclador.
	// En decibelios; en «silencioDeAmbienteDb» no suena.
	int himnoDb = -6;
	int reposoDb = -60;
	int subidaMs = 1000;
	int bajadaMs = 2000;
	// Lo que espera antes de bajar, por si el himno vuelve enseguida.
	int retrasoBajadaMs = 1000;

	bool operator==(const AjustesAmbiente &) const = default;
	QJsonObject aJson() const;
	// Lo que falte o no valga queda como de fábrica.
	static AjustesAmbiente deJson(const QJsonObject &o);
};

inline constexpr int silencioDeAmbienteDb = -60;
// El volumen (de 0 a 1) que corresponde a esos decibelios.
double volumenDeAmbiente(int db);

class Ambiente {
public:
	// «Encendido» y «Apagado» son el botón para forzarlo.
	enum class Modo { Automatico, Encendido, Apagado };

	void ponerAjustes(const AjustesAmbiente &a) { ajustes_ = a; }
	const AjustesAmbiente &ajustes() const { return ajustes_; }
	Modo modo() const { return modo_; }
	// Cambiar de modo anula lo que hubiera movido el operador.
	void ponerModo(Modo modo);
	// El operador movió su volumen: manda él hasta el siguiente himno.
	void manda() { manual_ = true; }
	bool manual() const { return manual_; }

	// «himno» identifica el que está puesto; 0 si no hay ninguno. Devuelve el volumen que
	// toca ahora, o un número negativo si manda el volumen del mezclador. «operador» es ese
	// volumen: al volver a mandar el programa, la rampa parte de ahí y no salta.
	double mirar(qint64 ahora, qint64 himno, double operador = -1);
	bool sonandoHimno() const { return himno_ != 0; }

private:
	void irA(qint64 ahora, double objetivo, int ms);

	AjustesAmbiente ajustes_;
	Modo modo_ = Modo::Automatico;
	bool manual_ = false;
	qint64 himno_ = 0;
	qint64 quitadoEn_ = -1;
	double actual_ = -1; // Sin puesto todavía.
	double desde_ = 0, objetivo_ = 0;
	qint64 inicio_ = 0;
	int duracion_ = 0;
};
