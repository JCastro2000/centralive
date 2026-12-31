#include "letras.h"

#include <algorithm>

using namespace Qt::StringLiterals;

QJsonObject EstiloLetra::aJson() const
{
	return {{u"franja"_s, franja},         {u"fuente"_s, fuente},
			{u"tamano"_s, tamano},         {u"negrita"_s, negrita},
			{u"color"_s, color},           {u"contorno"_s, contorno},
			{u"sombra"_s, sombra},         {u"posicion"_s, posicion},
			{u"margen"_s, margen},         {u"fondo"_s, fondo},
			{u"colorFondo"_s, colorFondo}, {u"archivoFondo"_s, archivoFondo},
			{u"opacidad"_s, opacidad},     {u"referencia"_s, referencia}};
}

EstiloLetra EstiloLetra::deJson(const QJsonObject &o, EstiloLetra e)
{
	const auto numero = [&o](const QString &clave, int &valor, int minimo, int maximo) {
		valor = std::clamp(o.value(clave).toInt(valor), minimo, maximo);
	};
	e.franja = o.value(u"franja"_s).toBool(e.franja);
	e.fuente = o.value(u"fuente"_s).toString(e.fuente);
	numero(u"tamano"_s, e.tamano, 30, 200);
	e.negrita = o.value(u"negrita"_s).toBool(e.negrita);
	e.color = o.value(u"color"_s).toString(e.color);
	numero(u"contorno"_s, e.contorno, 0, 12);
	e.sombra = o.value(u"sombra"_s).toBool(e.sombra);
	e.posicion = o.value(u"posicion"_s).toString(e.posicion);
	numero(u"margen"_s, e.margen, 0, 400);
	e.fondo = o.value(u"fondo"_s).toString(e.fondo);
	e.colorFondo = o.value(u"colorFondo"_s).toString(e.colorFondo);
	e.archivoFondo = o.value(u"archivoFondo"_s).toString(e.archivoFondo);
	numero(u"opacidad"_s, e.opacidad, 0, 100);
	e.referencia = o.value(u"referencia"_s).toBool(e.referencia);
	return e;
}

EstiloLetra EstiloLetra::deFabrica(bool youtube)
{
	EstiloLetra e;
	if (youtube) {
		e.franja = true;
		e.tamano = 56;
		e.margen = 60;
		e.colorFondo = u"#101820"_s;
		e.posicion = u"abajo"_s;
		e.referencia = false;
	}
	return e;
}
