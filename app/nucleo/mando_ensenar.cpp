#include "mando_ensenar.h"

#include <QStringList>

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace Qt::StringLiterals;

namespace Mando {

const QList<Ensenanza::Paso> &Ensenanza::pasos()
{
	static const QList<Paso> lista{
		{"leftx", "Mueve la palanca izquierda hacia la DERECHA."},
		{"lefty", "Mueve la palanca izquierda hacia ABAJO."},
		{"rightx", "Mueve la palanca derecha hacia la DERECHA."},
		{"righty", "Mueve la palanca derecha hacia ABAJO."},
		{"lefttrigger", "Aprieta el gatillo IZQUIERDO hasta el fondo."},
		{"righttrigger", "Aprieta el gatillo DERECHO hasta el fondo."},
		{"a", "Pulsa el botón de ABAJO de los cuatro (A o cruz)."},
		{"b", "Pulsa el botón de la DERECHA de los cuatro (B o círculo)."},
		{"x", "Pulsa el botón de la IZQUIERDA de los cuatro (X o cuadrado)."},
		{"y", "Pulsa el botón de ARRIBA de los cuatro (Y o triángulo)."},
		{"leftshoulder", "Pulsa el botón superior izquierdo (L1 o LB)."},
		{"rightshoulder", "Pulsa el botón superior derecho (R1 o RB)."},
		{"back", "Pulsa Select, Share o Vista."},
		{"start", "Pulsa Start, Options o Menú."},
		{"leftstick", "Aprieta la palanca izquierda como un botón."},
		{"rightstick", "Aprieta la palanca derecha como un botón."},
		{"dpup", "Pulsa la cruceta hacia ARRIBA."},
		{"dpdown", "Pulsa la cruceta hacia ABAJO."},
		{"dpleft", "Pulsa la cruceta hacia la IZQUIERDA."},
		{"dpright", "Pulsa la cruceta hacia la DERECHA."}};
	return lista;
}

void Ensenanza::empezar(const Crudo &reposo)
{
	reposo_ = reposo;
	hechos_ = QList<QString>(pasos().size());
	paso_ = 0;
	soltar_ = false;
	boton_ = -1;
}

bool Ensenanza::libre(const Crudo &c) const
{
	for (qsizetype i = 0; i < c.ejes.size(); ++i)
		if (std::abs(c.ejes[i] - reposo_.ejes.value(i)) > 8000)
			return false;
	for (const int s : c.sombreros)
		if (s)
			return false;
	return !c.botones.contains(true);
}

void Ensenanza::avanzar(const QString &elemento)
{
	hechos_[paso_++] = elemento;
	soltar_ = true;
	boton_ = -1;
}

bool Ensenanza::mirar(const Crudo &c, qint64 ms)
{
	if (terminado())
		return false;
	if (soltar_) {
		soltar_ = !libre(c);
		return false;
	}
	const char *clave = pasos().at(paso_).clave;
	const bool palanca = !std::strcmp(clave, "leftx") || !std::strcmp(clave, "lefty") ||
						 !std::strcmp(clave, "rightx") || !std::strcmp(clave, "righty");
	const bool gatillo = std::strstr(clave, "trigger") != nullptr;
	// Cada cosa del control vale para un solo paso, sin mirar el sentido.
	const auto sinSigno = [](QString e) {
		e.remove(u'~');
		e.remove(u'+');
		e.remove(u'-');
		return e;
	};
	const auto usado = [this, &sinSigno](const QString &e) {
		return std::any_of(hechos_.cbegin(), hechos_.cbegin() + paso_,
						   [&](const QString &h) { return sinSigno(h) == sinSigno(e); });
	};

	// El eje que más se ha movido.
	int eje = -1, cambio = 16000;
	for (qsizetype i = 0; i < c.ejes.size(); ++i) {
		const int d = std::abs(c.ejes[i] - reposo_.ejes.value(i));
		if (d > cambio) {
			cambio = d;
			eje = int(i);
		}
	}
	if (eje >= 0) {
		const int base = reposo_.ejes.value(eje);
		const bool sube = c.ejes[eje] > base;
		QString elemento = u"a%1"_s.arg(eje);
		if (palanca) {
			// Los dos sentidos son el mismo eje: con «~» va al revés.
			if (!sube)
				elemento += u'~';
		} else if (std::abs(base) < 16000) {
			elemento = (sube ? u"+"_s : u"-"_s) + elemento;
		} else if (!sube) {
			elemento += u'~';
		}
		// Un eje con dos gatillos (uno hacia cada lado) vale para los dos.
		const bool otraMitad = gatillo && std::abs(base) < 16000 && !hechos_.mid(0, paso_).contains(elemento);
		if (usado(elemento) && !otraMitad)
			return false;
		avanzar(elemento);
		return true;
	}
	if (palanca)
		return false;
	for (qsizetype i = 0; i < c.sombreros.size(); ++i) {
		const int s = c.sombreros[i];
		if (s != 1 && s != 2 && s != 4 && s != 8)
			continue;
		const QString elemento = u"h%1.%2"_s.arg(i).arg(s);
		if (usado(elemento))
			return false;
		avanzar(elemento);
		return true;
	}
	int pulsado = -1;
	for (qsizetype i = 0; i < c.botones.size(); ++i)
		if (c.botones[i] && !usado(u"b%1"_s.arg(i))) {
			pulsado = int(i);
			break;
		}
	if (pulsado != boton_) {
		boton_ = pulsado;
		desde_ = ms;
	}
	if (pulsado < 0 || (gatillo && ms - desde_ < botonMs))
		return false;
	avanzar(u"b%1"_s.arg(pulsado));
	return true;
}

void Ensenanza::saltar()
{
	if (!terminado())
		avanzar({});
}

void Ensenanza::atras()
{
	if (paso_ > 0) {
		hechos_[--paso_].clear();
		soltar_ = true;
		boton_ = -1;
	}
}

int Ensenanza::ensenadas() const
{
	return int(std::ranges::count_if(hechos_, [](const QString &s) { return !s.isEmpty(); }));
}

QString Ensenanza::asignacion(const QString &guid, const QString &nombre) const
{
	if (!ensenadas())
		return {};
	QString limpio = nombre;
	limpio.replace(u',', u' ');
	QStringList partes{guid, limpio};
	const QList<Paso> &lista = pasos();
	for (qsizetype i = 0; i < lista.size(); ++i)
		if (!hechos_.value(i).isEmpty())
			partes.append(QString::fromLatin1(lista[i].clave) + u':' + hechos_[i]);
	partes.append(u"platform:Windows"_s);
	return partes.join(u',') + u',';
}

} // namespace Mando
