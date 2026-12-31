// La sesión con el retorno: sigue a la Sala y se separa cuando se le pide.

#include "comun.h"
#include "culto.h"
#include "sesion.h"

void probarRetorno()
{
	// Los pasos del retorno de una automatización se guardan por su nombre.
	Culto culto;
	Automatizacion auto1;
	auto1.id = QUuid::createUuid();
	auto1.nombre = u"Retorno"_s;
	for (const TipoPaso tipo : {TipoPaso::RetornoPrevio, TipoPaso::RetornoIgual, TipoPaso::RetornoNegro}) {
		Paso paso;
		paso.tipo = tipo;
		auto1.pasos.append(paso);
	}
	culto.automatizaciones.append(auto1);
	const Culto leido = Culto::deJson(culto.aJson());
	COMPROBAR(leido.automatizaciones.size() == 1 && leido.automatizaciones.first().pasos == auto1.pasos);

	Proyecto p;
	const QUuid a = p.agregar(entrada(u"A"_s)), b = p.agregar(entrada(u"B"_s)), c = p.agregar(entrada(u"C"_s));
	const QUuid video = p.agregar(entrada(u"V"_s, TipoContenido::Video, u"v.mp4"_s));
	const QUuid audio = p.agregar(entrada(u"S"_s, TipoContenido::Audio, u"s.mp3"_s));
	const QUuid R = Salidas::retorno;
	// No es una salida del proyecto y ninguna agregada puede usar su identificador.
	COMPROBAR(!p.buscarSalida(R) && p.agregarSalida(u"Otra"_s, R) != R);

	Sesion s(p);
	COMPROBAR(s.sigueYouTube(R) && !s.retornoDistinto() && s.alAire(R).isNull());
	COMPROBAR(s.todas().indexOf(R) == s.todas().indexOf(SALA) + 1);

	// En cadena: YouTube, la Sala que lo sigue y el retorno que sigue a la Sala.
	COMPROBAR(s.lanzar(a, {YT}) && s.alAire(SALA) == a && s.alAire(R) == a);
	COMPROBAR(s.lanzar(b, {SALA}) && s.alAire(YT) == a && s.alAire(R) == b);
	COMPROBAR(s.seguirYouTube(SALA, true) && s.alAire(R) == a);
	COMPROBAR(s.ponerNegro(SALA, true) && s.enNegro(R) && !s.negroPropio(R) && !s.retornoDistinto());
	COMPROBAR(s.ponerNegro(SALA, false) && !s.enNegro(R));
	COMPROBAR(s.vaciar(YT) && s.alAire(R).isNull());
	COMPROBAR(s.lanzar(a, AMBAS));

	// Solo al retorno: nada más cambia, ni el Previo.
	COMPROBAR(s.ponerEnPrevio(c));
	const int youtube = s.decisiones(YT), sala = s.decisiones(SALA);
	COMPROBAR(s.lanzar(c, {R}));
	COMPROBAR(s.alAire(R) == c && s.alAire(YT) == a && s.alAire(SALA) == a && s.previo() == c);
	COMPROBAR(s.retornoDistinto() && !s.sigueYouTube(R));
	COMPROBAR(s.decisiones(YT) == youtube && s.decisiones(SALA) == sala);
	COMPROBAR(s.enSalida(c));
	// Lo que vaya a la Sala no lo toca; ni su negro.
	COMPROBAR(s.lanzar(b, AMBAS) && s.alAire(R) == c);
	COMPROBAR(s.ponerNegro(SALA, true) && !s.enNegro(R) && s.ponerNegro(SALA, false));
	// Volver a igual: lo que haya en la Sala ahora.
	COMPROBAR(s.seguirYouTube(R, true) && s.alAire(R) == b && !s.retornoDistinto());

	// Retorno a negro siguiendo: está distinto aunque tenga lo mismo, y lanzar no lo quita.
	COMPROBAR(s.ponerNegro(R, true) && s.retornoDistinto() && s.enNegro(R) && !s.enNegro(SALA));
	COMPROBAR(s.lanzar(a, {SALA}) && s.enNegro(R) && s.alAire(R) == a);
	COMPROBAR(s.seguirYouTube(R, true) && !s.enNegro(R));

	// Un audio no va solo al retorno.
	COMPROBAR(!s.lanzar(audio, {R}) && !s.suena(audio) && s.alAire(R) == a);
	// Un video solo en el retorno no se pone a sonar.
	COMPROBAR(s.lanzar(video, {R}) && !s.suena(video));

	// Quitar de la bóveda algo que solo está en el retorno.
	COMPROBAR(s.quitar(video).contains(u"retorno"_s));
	const Proyecto sin = [&] {
		Proyecto q = p;
		q.quitar(video);
		return q;
	}();
	COMPROBAR(!s.restaurar(sin).isEmpty());
	// Al terminar el video, el retorno separado aplica lo suyo sin tocar la Sala.
	s.termino(video);
	COMPROBAR(s.alAire(SALA) == a);
	COMPROBAR(s.seguirYouTube(R, true) && s.quitar(video).isEmpty());

	// Sustituir en la Sala arrastra al retorno que la sigue, no al separado.
	COMPROBAR(!s.sustituir({SALA}, a, b).isEmpty() && s.alAire(R) == b);
}
