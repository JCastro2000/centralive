#include "ambiente.h"

#include "audio.h"

#include <algorithm>

using namespace Qt::StringLiterals;

QJsonObject AjustesAmbiente::aJson() const
{
	return {{u"automatico"_s, automatico}, {u"himnoDb"_s, himnoDb},   {u"reposoDb"_s, reposoDb},
			{u"subidaMs"_s, subidaMs},     {u"bajadaMs"_s, bajadaMs}, {u"retrasoBajadaMs"_s, retrasoBajadaMs}};
}

AjustesAmbiente AjustesAmbiente::deJson(const QJsonObject &o)
{
	AjustesAmbiente a;
	const auto numero = [&o](const QString &clave, int &valor, int minimo, int maximo) {
		if (o.value(clave).isDouble())
			valor = std::clamp(o.value(clave).toInt(valor), minimo, maximo);
	};
	a.automatico = o.value(u"automatico"_s).toBool(a.automatico);
	numero(u"himnoDb"_s, a.himnoDb, silencioDeAmbienteDb, 0);
	numero(u"reposoDb"_s, a.reposoDb, silencioDeAmbienteDb, 0);
	numero(u"subidaMs"_s, a.subidaMs, 0, 10000);
	numero(u"bajadaMs"_s, a.bajadaMs, 0, 10000);
	numero(u"retrasoBajadaMs"_s, a.retrasoBajadaMs, 0, 30000);
	return a;
}

double volumenDeAmbiente(int db)
{
	return db <= silencioDeAmbienteDb ? 0.0 : std::min(1.0, deDb(db));
}

void Ambiente::ponerModo(Modo modo)
{
	modo_ = modo;
	manual_ = false;
}

void Ambiente::irA(qint64 ahora, double objetivo, int ms)
{
	if (objetivo == objetivo_)
		return;
	desde_ = actual_;
	objetivo_ = objetivo;
	inicio_ = ahora;
	duracion_ = ms;
}

double Ambiente::mirar(qint64 ahora, qint64 himno, double operador)
{
	// Antes de devolver el mando: lo último que puso el operador.
	if (operador >= 0 && (manual_ || (modo_ == Modo::Automatico && !ajustes_.automatico))) {
		actual_ = operador;
		objetivo_ = -1;
	}
	// Un himno nuevo devuelve el mando a la automatización.
	if (himno && himno != himno_)
		manual_ = false;
	if (himno) {
		quitadoEn_ = -1;
	} else if (himno_ && quitadoEn_ < 0) {
		quitadoEn_ = ahora;
	}
	// Mientras espera para bajar, sigue contando como puesto.
	if (himno || (quitadoEn_ >= 0 && ahora - quitadoEn_ >= ajustes_.retrasoBajadaMs)) {
		himno_ = himno;
		quitadoEn_ = -1;
	}

	const double reposo = volumenDeAmbiente(ajustes_.reposoDb);
	const double alto = volumenDeAmbiente(ajustes_.himnoDb);
	if (manual_ || (modo_ == Modo::Automatico && !ajustes_.automatico)) {
		return -1;
	}
	const bool arriba = modo_ == Modo::Encendido || (modo_ == Modo::Automatico && himno_);
	const double quiero = modo_ == Modo::Apagado ? 0.0 : arriba ? alto : reposo;
	if (actual_ < 0) {
		actual_ = objetivo_ = arriba ? reposo : quiero;
	}
	irA(ahora, quiero, quiero > actual_ ? ajustes_.subidaMs : ajustes_.bajadaMs);
	const double parte = duracion_ > 0 ? std::clamp(double(ahora - inicio_) / duracion_, 0.0, 1.0) : 1.0;
	actual_ = desde_ + (objetivo_ - desde_) * parte;
	if (parte >= 1.0 || objetivo_ == actual_)
		actual_ = objetivo_;
	return actual_;
}
