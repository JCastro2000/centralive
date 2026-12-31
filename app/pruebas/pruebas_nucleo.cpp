#include "comun.h"
#include "atajos.h"
#include "configuracion.h"
#include "informe.h"

#include <QTemporaryDir>

void probarAnteriores();
void probarLetras();
void probarRetorno();

namespace {

void probarBoveda()
{
	Proyecto p;
	const QUuid a = p.agregar(entrada(u"Cámara general"_s, TipoContenido::Camara, u"disp-1"_s));
	const QUuid b = p.agregar(entrada(u"Bienvenida"_s));
	const QUuid c = p.agregar(entrada(u"Composición"_s, TipoContenido::Composicion));
	COMPROBAR(!a.isNull() && !b.isNull() && !c.isNull() && a != b);
	COMPROBAR(p.posicion(a) == 1 && p.posicion(b) == 2 && p.posicion(c) == 3);
	COMPROBAR(p.posicion(QUuid::createUuid()) == 0);
	COMPROBAR(p.renombrar(b, u"Saludo"_s) && p.buscar(b)->nombre == u"Saludo"_s);
	COMPROBAR(p.mover(c, 1) && p.posicion(c) == 1 && p.posicion(a) == 2 && p.posicion(b) == 3);
	COMPROBAR(!p.mover(c, 0) && !p.mover(c, 4) && p.posicion(c) == 1);

	Entrada repetida = entrada(u"Repetida"_s);
	repetida.id = a;
	COMPROBAR(p.agregar(repetida).isNull() && p.entradas().size() == 3);

	Entrada cambiada = *p.buscar(a);
	cambiada.destinoHabitual = Destinos{SALA};
	cambiada.contenido.repetir = true;
	cambiada.contenido.audio = false;
	COMPROBAR(p.actualizar(cambiada) && *p.buscar(a) == cambiada && p.posicion(a) == 2);
	cambiada.piezas.append(Pieza{});
	COMPROBAR(!p.actualizar(cambiada) && p.buscar(a)->piezas.isEmpty());

	// Piezas
	const QUuid texto = p.agregarPieza(c, {{}, u"Rótulo"_s, {TipoContenido::Texto, u"Hola"_s}});
	const QUuid camara = p.agregarPiezaDesdeBoveda(c, a, QRect(10, 20, 640, 360));
	COMPROBAR(!texto.isNull() && !camara.isNull() && camara != a);
	COMPROBAR(p.buscar(c)->piezas.size() == 2 && p.entradas().size() == 3);
	COMPROBAR(p.buscar(c)->piezas[1].contenido == p.buscar(a)->contenido);
	COMPROBAR(p.buscar(c)->piezas[1].rectangulo == QRect(10, 20, 640, 360));
	COMPROBAR(p.buscar(texto) == nullptr);
	COMPROBAR(p.moverPieza(c, camara, 1) && p.buscar(c)->piezas[0].id == camara);
	COMPROBAR(!p.moverPieza(c, camara, 3) && !p.moverPieza(c, camara, 0));
	COMPROBAR(p.renombrarPieza(c, camara, u"Púlpito"_s) &&
			  p.buscar(c)->piezas[0].nombre == u"Púlpito"_s);
	Pieza oculta = p.buscar(c)->piezas[0];
	oculta.visible = false;
	COMPROBAR(p.actualizarPieza(c, oculta) && !p.buscar(c)->piezas[0].visible);
	oculta.contenido.tipo = TipoContenido::Composicion;
	COMPROBAR(!p.actualizarPieza(c, oculta));

	const QUuid otra = p.agregar(entrada(u"Otra"_s, TipoContenido::Composicion));
	COMPROBAR(p.agregarPiezaDesdeBoveda(c, otra).isNull());
	COMPROBAR(p.agregarPieza(c, {{}, u"x"_s, {TipoContenido::Composicion, {}}}).isNull());
	COMPROBAR(p.agregarPieza(b, {}).isNull()); // b no es composición.
	Entrada anidada = entrada(u"Anidada"_s, TipoContenido::Composicion);
	anidada.piezas.append(Pieza{{}, u"x"_s, {TipoContenido::Composicion, {}}});
	COMPROBAR(p.agregar(anidada).isNull());

	// La pieza no depende de la entrada original.
	COMPROBAR(p.quitar(a) && !p.buscar(a));
	COMPROBAR(p.buscar(c)->piezas[0].contenido.dato == u"disp-1"_s);
	COMPROBAR(p.quitarPieza(c, texto) && p.buscar(c)->piezas.size() == 1);
	COMPROBAR(!p.quitarPieza(c, texto) && !p.quitar(a));
}

void probarArchivos()
{
	Proyecto p;
	const auto foto = p.agregarArchivo(u"C:/Fotos del año/Reunión jóvenes.v2.JPG"_s);
	COMPROBAR(!foto.id.isNull() && foto.motivo.isEmpty());
	COMPROBAR(p.buscar(foto.id)->nombre == u"Reunión jóvenes.v2"_s);
	COMPROBAR(p.buscar(foto.id)->contenido.tipo == TipoContenido::Imagen);
	COMPROBAR(p.buscar(foto.id)->contenido.dato == u"C:/Fotos del año/Reunión jóvenes.v2.JPG"_s);

	const auto video = p.agregarArchivo(u"C:/v/Anuncio.Mp4"_s);
	COMPROBAR(p.buscar(video.id)->contenido.tipo == TipoContenido::Video);

	for (const QString &ruta : {u"C:/x/notas.txt"_s, u"C:/x/sin_extension"_s}) {
		const auto rechazo = p.agregarArchivo(ruta);
		COMPROBAR(rechazo.id.isNull() && !rechazo.motivo.isEmpty());
	}
	COMPROBAR(p.entradas().size() == 2);
}

void probarSesion()
{
	Proyecto p;
	const QUuid a = p.agregar(entrada(u"A"_s));
	const QUuid b = p.agregar(entrada(u"B"_s));
	const QUuid c = p.agregar(entrada(u"C"_s));
	Sesion s(p);
	int avisos = 0;
	s.alCambiar = [&avisos] { ++avisos; };
	// Ejecuta una operación y devuelve cuántas veces avisó.
	const auto avisa = [&avisos](auto operacion) {
		const int antes = avisos;
		operacion();
		return avisos - antes;
	};

	COMPROBAR(s.previo().isNull() && s.alAire(YT).isNull() && s.alAire(SALA).isNull());
	COMPROBAR(s.sigueYouTube(SALA) && !s.enNegro(YT) && !s.enNegro(SALA));
	COMPROBAR(avisa([&] { s.lanzarPrevio(); }) == 0 && !s.lanzarPrevio());
	COMPROBAR(!s.ponerEnPrevio(QUuid::createUuid()) && !s.lanzar(QUuid::createUuid()) &&
			  !s.lanzar(QUuid()) && avisos == 0);

	COMPROBAR(avisa([&] { s.ponerEnPrevio(a); }) == 1 && s.previo() == a && s.alAire(YT).isNull());
	COMPROBAR(avisa([&] { s.ponerEnPrevio(a); }) == 0);

	// Primer lanzamiento desde previo: no había nada, el previo queda vacío.
	COMPROBAR(avisa([&] { s.lanzarPrevio(); }) == 1);
	COMPROBAR(s.alAire(YT) == a && s.alAire(SALA) == a && s.previo().isNull());

	// Intercambio como en vMix.
	s.ponerEnPrevio(b);
	COMPROBAR(avisa([&] { s.lanzar(b, Destinos{YT}); }) == 1);
	COMPROBAR(s.alAire(YT) == b && s.alAire(SALA) == b && s.previo() == a);

	// La misma entrada en previo y al aire: no cambia nada.
	s.ponerEnPrevio(b);
	COMPROBAR(avisa([&] { s.lanzarPrevio(); }) == 0 && s.previo() == b && s.alAire(YT) == b);

	// Lanzar algo que no está en previo no lo toca.
	COMPROBAR(avisa([&] { s.lanzar(c, Destinos{YT}); }) == 1 && s.previo() == b);

	// Ambas no cambia el modo.
	s.lanzar(a, AMBAS);
	COMPROBAR(s.alAire(YT) == a && s.alAire(SALA) == a && s.sigueYouTube(SALA));

	// Solo a la sala: independiente, y no mueve el previo.
	s.ponerEnPrevio(c);
	COMPROBAR(avisa([&] { s.lanzar(c, Destinos{SALA}); }) == 1);
	COMPROBAR(!s.sigueYouTube(SALA) && s.alAire(SALA) == c && s.alAire(YT) == a && s.previo() == c);
	s.lanzar(b, Destinos{YT});
	COMPROBAR(s.alAire(YT) == b && s.alAire(SALA) == c);
	s.lanzar(a, AMBAS);
	COMPROBAR(s.alAire(YT) == a && s.alAire(SALA) == a && !s.sigueYouTube(SALA));

	// Al activar «sigue» la sala toma lo de YouTube al momento.
	s.lanzar(c, Destinos{SALA});
	COMPROBAR(avisa([&] { s.seguirYouTube(SALA, true); }) == 1 && s.alAire(SALA) == a);
	COMPROBAR(avisa([&] { s.seguirYouTube(SALA, true); }) == 0);

	// Negro independiente, también siguiendo.
	COMPROBAR(avisa([&] { s.ponerNegro(SALA, true); }) == 1);
	COMPROBAR(s.enNegro(SALA) && !s.enNegro(YT) && s.sigueYouTube(SALA));
	COMPROBAR(avisa([&] { s.ponerNegro(SALA, true); }) == 0);
	s.seguirYouTube(SALA, false);
	s.seguirYouTube(SALA, true);
	COMPROBAR(s.enNegro(SALA));
	s.ponerNegro(YT, true);
	s.lanzar(b, Destinos{YT});
	COMPROBAR(!s.enNegro(YT) && !s.enNegro(SALA) && s.alAire(SALA) == b);

	// Relanzar lo mismo solo para salir del negro.
	s.ponerNegro(YT, true);
	COMPROBAR(avisa([&] { s.lanzar(b, Destinos{YT}); }) == 1 && !s.enNegro(YT));

	// Independiente: lanzar a una salida no toca el negro de la otra.
	s.seguirYouTube(SALA, false);
	s.ponerNegro(YT, true);
	s.ponerNegro(SALA, true);
	s.lanzar(a, Destinos{YT});
	COMPROBAR(!s.enNegro(YT) && s.enNegro(SALA));
	s.ponerNegro(YT, true);
	s.lanzar(c, Destinos{SALA});
	COMPROBAR(s.enNegro(YT) && !s.enNegro(SALA));

	// Destino habitual.
	Entrada deSala = *p.buscar(b);
	deSala.destinoHabitual = Destinos{SALA};
	p.actualizar(deSala);
	s.seguirYouTube(SALA, true);
	s.lanzar(b);
	COMPROBAR(s.alAire(SALA) == b && s.alAire(YT) == a && !s.sigueYouTube(SALA));
	s.lanzar(c); // C va a ambas.
	COMPROBAR(s.alAire(SALA) == c && s.alAire(YT) == c);

	// Quitar.
	s.lanzar(b, Destinos{SALA});
	s.ponerEnPrevio(a);
	COMPROBAR(avisa([&] { COMPROBAR(!s.quitar(c).isEmpty()); }) == 0 && p.buscar(c)); // En YouTube.
	COMPROBAR(!s.quitar(b).isEmpty() && p.buscar(b)); // En la sala.
	s.ponerNegro(SALA, true);
	COMPROBAR(!s.quitar(b).isEmpty()); // En negro sigue al aire.
	COMPROBAR(avisa([&] { COMPROBAR(s.quitar(a).isEmpty()); }) == 1);
	COMPROBAR(!p.buscar(a) && s.previo().isNull());
	const QUuid d = p.agregar(entrada(u"D"_s));
	s.ponerEnPrevio(c);
	COMPROBAR(avisa([&] { COMPROBAR(s.quitar(d).isEmpty()); }) == 0 && s.previo() == c);
	COMPROBAR(!s.quitar(d).isEmpty());
}

void probarEncajar()
{
	COMPROBAR(encajar({1920, 1080}) == QRect(0, 0, 1920, 1080));
	COMPROBAR(encajar({640, 360}) == QRect(0, 0, 1920, 1080));
	COMPROBAR(encajar({1080, 1920}) == QRect(656, 0, 608, 1080)); // Vertical.
	COMPROBAR(encajar({4000, 3000}) == QRect(240, 0, 1440, 1080));
	COMPROBAR(encajar({3000, 1000}) == QRect(0, 220, 1920, 640));
	COMPROBAR(encajar({100, 100}, {200, 400}) == QRect(0, 100, 200, 200));
	COMPROBAR(encajar({1000000, 1}) == QRect(0, 539, 1920, 1));
	COMPROBAR(encajar({1, 1000000}) == QRect(959, 0, 1, 1080));
	COMPROBAR(encajar({2000000000, 2000000000}) == QRect(420, 0, 1080, 1080));
	for (const QSize &malo : {QSize(0, 100), QSize(100, 0), QSize(-1, 100), QSize(100, -1), QSize()}) {
		COMPROBAR(encajar(malo).isEmpty());
		COMPROBAR(encajar({100, 100}, malo).isEmpty());
	}
}

void probarSalidas()
{
	Proyecto p;
	COMPROBAR(p.salidas().size() == 2 && p.salidas()[0].id == YT && p.salidas()[1].id == SALA);
	COMPROBAR(p.salidas()[0].nombre == u"YouTube"_s && p.salidas()[1].nombre == u"Sala"_s);
	COMPROBAR(!YT.isNull() && !SALA.isNull() && YT != SALA);

	const QUuid patio = p.agregarSalida(u"Patio"_s);
	const QUuid cuna = p.agregarSalida(u"Sala cuna"_s);
	COMPROBAR(!patio.isNull() && !cuna.isNull() && patio != cuna && p.salidas().size() == 4);
	COMPROBAR(p.agregarSalida(u"x"_s, patio).isNull() && p.agregarSalida(u"x"_s, YT).isNull());
	COMPROBAR(p.salidas().size() == 4);
	COMPROBAR(p.renombrarSalida(patio, u"Atrio"_s) && p.buscarSalida(patio)->nombre == u"Atrio"_s);
	COMPROBAR(!p.renombrarSalida(YT, u"x"_s) && !p.renombrarSalida(SALA, u"x"_s));
	COMPROBAR(!p.renombrarSalida(QUuid::createUuid(), u"x"_s) && !p.renombrarSalida(QUuid(), u"x"_s));
	COMPROBAR(!p.quitarSalida(YT) && !p.quitarSalida(SALA) && !p.quitarSalida(QUuid::createUuid()));
	COMPROBAR(p.salidas().size() == 4 && p.buscarSalida(YT) && p.buscarSalida(SALA));

	// Destino habitual: predeterminado, nunca vacío y solo salidas que existen.
	const QUuid a = p.agregar(entrada(u"A"_s));
	COMPROBAR(p.buscar(a)->destinoHabitual == AMBAS);
	Entrada mala = entrada(u"Mala"_s);
	mala.destinoHabitual = {};
	COMPROBAR(p.agregar(mala).isNull());
	mala.destinoHabitual = {YT, QUuid::createUuid()};
	COMPROBAR(p.agregar(mala).isNull() && p.entradas().size() == 1);
	Entrada cambiada = *p.buscar(a);
	cambiada.destinoHabitual = {};
	COMPROBAR(!p.actualizar(cambiada));
	cambiada.destinoHabitual = {QUuid::createUuid()};
	COMPROBAR(!p.actualizar(cambiada) && p.buscar(a)->destinoHabitual == AMBAS);

	// Al quitar una salida desaparece de los destinos; sin ninguno, vuelve a YouTube y Sala.
	cambiada.destinoHabitual = {patio};
	COMPROBAR(p.actualizar(cambiada));
	Entrada varias = entrada(u"B"_s);
	varias.destinoHabitual = {SALA, patio, cuna};
	const QUuid b = p.agregar(varias);
	COMPROBAR(p.quitarSalida(patio) && p.salidas().size() == 3 && !p.buscarSalida(patio));
	COMPROBAR(p.buscar(a)->destinoHabitual == AMBAS);
	COMPROBAR(p.buscar(b)->destinoHabitual == Destinos{SALA, cuna});
	COMPROBAR(!p.quitarSalida(patio));
}

void probarSesionConVariasSalidas()
{
	Proyecto p;
	const QUuid patio = p.agregarSalida(u"Patio"_s);
	const QUuid a = p.agregar(entrada(u"A"_s));
	const QUuid b = p.agregar(entrada(u"B"_s));
	const QUuid c = p.agregar(entrada(u"C"_s));
	Sesion s(p);
	int avisos = 0;
	s.alCambiar = [&avisos] { ++avisos; };
	const auto avisa = [&avisos](auto operacion) {
		const int antes = avisos;
		operacion();
		return avisos - antes;
	};

	// Tres salidas: las extras empiezan independientes y vacías.
	COMPROBAR(s.alAire(patio).isNull() && !s.enNegro(patio) && !s.sigueYouTube(patio));
	COMPROBAR(!s.sigueYouTube(YT) && s.sigueYouTube(SALA));
	s.lanzar(a, Destinos{YT});
	COMPROBAR(s.alAire(SALA) == a && s.alAire(patio).isNull());

	// YouTube no puede seguirse; las salidas que no existen se ignoran.
	const QUuid nada = QUuid::createUuid();
	COMPROBAR(avisa([&] {
		COMPROBAR(!s.seguirYouTube(YT, true) && !s.seguirYouTube(YT, false));
		COMPROBAR(!s.seguirYouTube(nada, true) && !s.ponerNegro(nada, true));
	}) == 0);
	COMPROBAR(!s.sigueYouTube(YT) && !s.enNegro(nada) && s.alAire(nada).isNull());

	// Destino vacío o con alguna salida inexistente: no cambia nada.
	s.ponerEnPrevio(b);
	COMPROBAR(avisa([&] {
		COMPROBAR(!s.lanzar(b, Destinos{}));
		COMPROBAR(!s.lanzar(b, Destinos{nada}));
		COMPROBAR(!s.lanzar(b, Destinos{YT, patio, nada}));
	}) == 0);
	COMPROBAR(s.alAire(YT) == a && s.alAire(patio).isNull() && s.previo() == b);

	// Poner y quitar negro donde ya estaba así no avisa.
	COMPROBAR(avisa([&] { s.ponerNegro(patio, false); s.seguirYouTube(patio, false); }) == 0);

	// Una extra en el destino junto a YouTube la recibe sin cambiar de modo.
	s.ponerNegro(patio, true);
	COMPROBAR(avisa([&] { s.lanzar(b, Destinos{YT, patio}); }) == 1);
	COMPROBAR(s.alAire(YT) == b && s.alAire(patio) == b && s.alAire(SALA) == b);
	COMPROBAR(!s.enNegro(patio) && !s.sigueYouTube(patio) && s.sigueYouTube(SALA));
	COMPROBAR(s.previo() == a);

	// Sin YouTube en el destino, una extra que seguía queda independiente.
	s.seguirYouTube(patio, true);
	COMPROBAR(s.alAire(patio) == b && s.sigueYouTube(patio));
	s.lanzar(c, Destinos{patio});
	COMPROBAR(!s.sigueYouTube(patio) && s.sigueYouTube(SALA));
	COMPROBAR(s.alAire(patio) == c && s.alAire(SALA) == b && s.alAire(YT) == b && s.previo() == a);

	// Varias sin YouTube: todas independientes, con un solo aviso.
	s.seguirYouTube(patio, true);
	COMPROBAR(avisa([&] { s.lanzar(c, Destinos{SALA, patio}); }) == 1);
	COMPROBAR(!s.sigueYouTube(SALA) && !s.sigueYouTube(patio));
	COMPROBAR(s.alAire(SALA) == c && s.alAire(patio) == c && s.alAire(YT) == b);

	// Cuatro salidas, una agregada con la sesión en marcha.
	const QUuid cuna = p.agregarSalida(u"Sala cuna"_s);
	COMPROBAR(s.alAire(cuna).isNull() && !s.sigueYouTube(cuna) && !s.enNegro(cuna));
	s.seguirYouTube(cuna, true);
	COMPROBAR(s.alAire(cuna) == b);
	s.ponerNegro(cuna, true);
	s.ponerNegro(SALA, true);
	s.ponerNegro(patio, true);
	// YouTube lleva a las que siguen y las saca del negro; las demás no se tocan.
	s.lanzar(a, Destinos{YT});
	COMPROBAR(s.alAire(cuna) == a && !s.enNegro(cuna));
	COMPROBAR(s.alAire(SALA) == c && s.enNegro(SALA) && s.alAire(patio) == c && s.enNegro(patio));

	// Lanzar a una extra que no está en el destino habitual de nadie no mueve el previo.
	s.ponerEnPrevio(b);
	s.lanzar(b, Destinos{patio});
	COMPROBAR(s.previo() == b && s.alAire(YT) == a && !s.enNegro(patio) && s.enNegro(SALA));

	// Destino habitual con extras.
	Entrada deExtras = *p.buscar(c);
	deExtras.destinoHabitual = {patio, cuna};
	COMPROBAR(p.actualizar(deExtras) && s.lanzar(c));
	COMPROBAR(s.alAire(patio) == c && s.alAire(cuna) == c && !s.sigueYouTube(cuna));
	COMPROBAR(s.alAire(YT) == a);

	// Una entrada al aire solo en una extra no se puede quitar, ni en negro.
	s.lanzar(b, Destinos{patio});
	s.lanzar(a, Destinos{YT, SALA, cuna});
	s.ponerNegro(patio, true);
	COMPROBAR(avisa([&] { COMPROBAR(!s.quitar(b).isEmpty()); }) == 0 && p.buscar(b));

	// Quitar salidas.
	COMPROBAR(avisa([&] {
		COMPROBAR(s.quitarSalida(YT).contains(u"YouTube"_s));
		COMPROBAR(!s.quitarSalida(SALA).isEmpty());
		COMPROBAR(!s.quitarSalida(nada).isEmpty());
		COMPROBAR(s.quitarSalida(patio).contains(u"Patio"_s)); // En negro sigue al aire.
		COMPROBAR(!s.quitarSalida(cuna).isEmpty());
	}) == 0);
	COMPROBAR(p.salidas().size() == 4);

	const QUuid vacia = p.agregarSalida(u"Vacía"_s);
	s.ponerNegro(vacia, true);
	COMPROBAR(avisa([&] { COMPROBAR(s.quitarSalida(vacia).isEmpty()); }) == 1);
	COMPROBAR(!p.buscarSalida(vacia) && !s.enNegro(vacia) && p.salidas().size() == 4);
	COMPROBAR(!s.quitarSalida(vacia).isEmpty());
	// Sin nada que cambiar en la sesión no hay aviso.
	const QUuid otra = p.agregarSalida(u"Otra"_s);
	Entrada soloOtra = *p.buscar(c);
	soloOtra.destinoHabitual = {otra};
	p.actualizar(soloOtra);
	COMPROBAR(avisa([&] { COMPROBAR(s.quitarSalida(otra).isEmpty()); }) == 0);
	COMPROBAR(p.buscar(c)->destinoHabitual == AMBAS);
}

void probarVaciar()
{
	Proyecto p;
	const QUuid a = p.agregar(entrada(u"a"_s));
	const QUuid extra = p.agregarSalida(u"Patio"_s);
	Sesion s(p);
	int avisos = 0;
	s.alCambiar = [&avisos] { ++avisos; };

	// Nada que vaciar: no avisa.
	COMPROBAR(s.vaciar(YT) && avisos == 0);
	COMPROBAR(!s.vaciar(QUuid::createUuid()) && avisos == 0);

	// Vaciar YouTube vacía a la sala que lo sigue, no a la extra independiente.
	COMPROBAR(s.lanzar(a, {YT, extra}));
	avisos = 0;
	COMPROBAR(s.vaciar(YT) && avisos == 1);
	COMPROBAR(s.alAire(YT).isNull() && s.alAire(SALA).isNull() && s.alAire(extra) == a);
	COMPROBAR(s.sigueYouTube(SALA));

	// La extra se puede quitar una vez vacía; después también la entrada.
	COMPROBAR(!s.quitarSalida(extra).isEmpty() && !s.quitar(a).isEmpty());
	COMPROBAR(s.vaciar(extra) && s.quitarSalida(extra).isEmpty());

	// Vaciar solo la sala no toca YouTube y conserva el negro.
	COMPROBAR(s.lanzar(a, {YT}) && s.ponerNegro(SALA, true) && s.vaciar(SALA));
	COMPROBAR(s.alAire(YT) == a && s.alAire(SALA).isNull());
	COMPROBAR(!s.sigueYouTube(SALA) && s.enNegro(SALA));
	COMPROBAR(s.vaciar(YT) && s.quitar(a).isEmpty());
}

} // namespace

void probarConfiguracionGuardada()
{
	Configuracion c;
	c.servicio = u"personalizado"_s;
	c.servidor = u"srt://10.0.0.1:9000"_s;
	c.cuadros = 60;
	c.ajustesCodificador = QJsonObject{{u"bitrate"_s, 4500}};
	c.logos = QJsonObject{{u"x"_s, u"logo.png"_s}};
	COMPROBAR(Configuracion::deJson(c.aJson()) == c);
	COMPROBAR(Configuracion::deJson({}) == Configuracion());
	COMPROBAR(destinoDe(c, u"k"_s).protocolo == u"SRT"_s);
	const DestinoEmision youtube = destinoDe(Configuracion(), u"k"_s);
	COMPROBAR(youtube.protocolo == u"RTMPS"_s && youtube.clave == u"k"_s);
	c.servidor = u"http://ejemplo"_s;
	COMPROBAR(destinoDe(c, u"k"_s).protocolo.isEmpty());

	// Restablecer una sección no toca las otras.
	c.restablecer(u"video"_s);
	COMPROBAR(c.cuadros == 30 && c.servicio == u"personalizado"_s);
	for (const QString &seccion : Configuracion::secciones())
		c.restablecer(seccion);
	COMPROBAR(c == Configuracion());

	QTemporaryDir carpeta;
	Perfiles perfiles(carpeta.path());
	COMPROBAR(perfiles.activo() == u"Predeterminado"_s && perfiles.cargar() == Configuracion());
	c.cuadros = 25;
	COMPROBAR(perfiles.crear(u"Domingo"_s, c).isEmpty());
	COMPROBAR(perfiles.activo() == u"Domingo"_s && Perfiles(carpeta.path()).cargar().cuadros == 25);
	COMPROBAR(!perfiles.crear(u"domingo"_s, c).isEmpty() && !perfiles.crear(u"..\\x"_s, c).isEmpty());
	COMPROBAR(!perfiles.importar(carpeta.path() + u"/no-existe.json"_s).isEmpty());
}

void probarAtajosEInforme()
{
	QJsonObject cambios;
	COMPROBAR(Atajos::de(cambios, u"lanzar"_s) == QList<Atajo>{{u"Space"_s}});
	COMPROBAR(Atajos::de(cambios, u"previo:12"_s) == QList<Atajo>{{u"F12"_s}});
	COMPROBAR(Atajos::de(cambios, u"previo:13"_s).isEmpty());
	// Transmitir y grabar no traen tecla.
	COMPROBAR(Atajos::de(cambios, u"transmitir"_s).isEmpty() && Atajos::de(cambios, u"grabar"_s).isEmpty());
	// Quitar el de fábrica se recuerda; volver a ponerlo no deja rastro.
	Atajos::poner(cambios, u"lanzar"_s, {});
	COMPROBAR(cambios.contains(u"lanzar"_s) && Atajos::de(cambios, u"lanzar"_s).isEmpty());
	Atajos::poner(cambios, u"lanzar"_s, {{u"Space"_s}});
	COMPROBAR(cambios.isEmpty());
	Atajos::poner(cambios, u"grabar"_s, {{u"Ctrl+G"_s, true}, {u"F1"_s}});
	const QStringList acciones{u"grabar"_s, u"previo:1"_s};
	COMPROBAR(Atajos::usadoPor(cambios, acciones, u"ctrl+g"_s, u"previo:1"_s) == u"grabar"_s);
	COMPROBAR(Atajos::usadoPor(cambios, acciones, u"F1"_s, u"grabar"_s) == u"previo:1"_s);
	COMPROBAR(Atajos::usadoPor(cambios, acciones, u"F9"_s, {}).isEmpty());
	Configuracion c;
	c.atajos = cambios;
	COMPROBAR(Configuracion::deJson(c.aJson()) == c);
	c.restablecer(u"atajos"_s);
	COMPROBAR(c.atajos.isEmpty());

	const Informe::Privado privado{{u"Secreto Largo"_s, u"Secreto"_s, u"ñandú rojo"_s, u"ab"_s},
								   u"C:/Users/fulanito"_s, u"fulanito"_s};
	const QString limpio = Informe::limpiar(
		u"secreto largo | SECRETO | %C3%B1and%C3%BA%20rojo | C:\\Users\\fulanito\\a | c:/users/otro/b | "
		u"C:\\\\Users\\\\fulanito | rtsp://u:p@10.0.0.4/x | 192.168.1.20:554 | hola de fulanito | ab 33.0.3"_s,
		privado);
	COMPROBAR(limpio == u"<oculto> | <oculto> | <oculto> | ~\\a | ~/b | ~ | <dirección> | <ip> | hola de <usuario> | ab 33.0.3"_s);

	// En segundo plano, nunca una tecla suelta.
	for (const char *si : {"Ctrl+K", "Alt+Space", "Meta+P", "Ctrl+Shift+Del", "Ctrl++", "F1", "F12", "Shift+F24"})
		COMPROBAR(Atajos::valeEnSegundoPlano(QString::fromLatin1(si)));
	for (const char *no : {"Space", "K", "Del", "Shift+K", "Shift+Space", "F", "F25", "+", ""})
		COMPROBAR(!Atajos::valeEnSegundoPlano(QString::fromLatin1(no)));

	const QString registro = Informe::limpiarRegistro(
		u"[Media Source 'Los niños' video']: settings:\n\tinput: G:\\Mi unidad\\Boda de Ana.v2.mp4\n"
		"source 'Ana' (text_gdiplus) to scene 'Culto'\n"
		"C:/Programa/core/obs-x264/obs-x264.dll: 0x1\n"
		"abre D:\\Sermones de Ana (0x80070002)\n"
		"\\\\equipo\\carpeta de Ana\\x.wav\n"
		"Device 'Altavoces' invalidated.  Retrying (source: Ana)"_s,
		{}, u"C:\\Programa"_s);
	COMPROBAR(registro == u"[Media Source '<oculto>']: settings:\n\tinput: <ruta>.mp4\n"
						  "source '<oculto>' (text_gdiplus)\n"
						  "C:/Programa/core/obs-x264/obs-x264.dll: 0x1\n"
						  "abre <ruta> (0x80070002)\n"
						  "<ruta>.wav\n"
						  "Device 'Altavoces' invalidated.  Retrying (source: <oculto>)"_s);

	// El ZIP: firmas, nombres y tamaños. Que se abre lo comprueba «tar» en las de la ventana.
	const QByteArray zip = Informe::zip({{u"a.txt"_s, QByteArray(5000, 'x')}, {u"vacío.log"_s, {}}});
	COMPROBAR(zip.startsWith("PK\x03\x04") && zip.size() < 400);
	COMPROBAR(zip.mid(zip.size() - 22, 4) == "PK\x05\x06" && zip.at(zip.size() - 12) == 2);
}

int main()
{
	probarConfiguracionGuardada();
	probarAtajosEInforme();
	probarBoveda();
	probarArchivos();
	probarSesion();
	probarSalidas();
	probarSesionConVariasSalidas();
	probarVaciar();
	probarRetorno();
	probarEncajar();
	probarEdicion();
	probarGuardado();
	probarReproduccion();
	probarLienzo();
	probarLetras();
	probarBibliaSqlite();
	probarVisca();
	probarAnteriores();

	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
