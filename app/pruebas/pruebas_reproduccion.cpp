#include "comun.h"

namespace {

using Avisos = QStringList;

// Anota en orden las órdenes al motor y los cambios, con el nombre de cada entrada.
void vigilar(Sesion &s, Avisos &avisos)
{
	s.alCambiar = [&avisos] { avisos.append(u"cambio"_s); };
	s.alReproducir = [&s, &avisos](const QUuid &id, Orden orden) {
		const QString verbo = orden == Orden::Reproducir ? u"+"_s
							  : orden == Orden::Pausar   ? u"="_s
														 : u"-"_s;
		avisos.append(verbo + s.proyecto().buscar(id)->nombre);
	};
}

QUuid video(Proyecto &p, const QString &nombre, AlTerminar alTerminar = AlTerminar::UltimoCuadro,
			const QUuid &siguiente = {})
{
	Entrada e = entrada(nombre, TipoContenido::Video, u"C:/v.mp4"_s);
	e.reproduccion.alTerminar = alTerminar;
	e.reproduccion.entradaSiguiente = siguiente;
	return p.agregar(e);
}

void probarOrdenes()
{
	Proyecto p;
	const QUuid extra = p.agregarSalida(u"Patio"_s);
	const QUuid a = video(p, u"a"_s);
	const QUuid b = video(p, u"b"_s);
	const QUuid texto = p.agregar(entrada(u"t"_s));
	Sesion s(p);
	Avisos v;
	vigilar(s, v);
	const auto tras = [&v](auto operacion) {
		v.clear();
		operacion();
		return v;
	};

	COMPROBAR(tras([&] { s.ponerEnPrevio(a); }) == Avisos{u"cambio"_s});
	COMPROBAR(tras([&] { s.lanzar(a, {YT}); }) == Avisos{u"+a"_s, u"cambio"_s});
	// Seguir al aire en otra salida, relanzar y ponerse en negro no dan órdenes.
	COMPROBAR(tras([&] { s.lanzar(a, {extra}); }) == Avisos{u"cambio"_s});
	COMPROBAR(tras([&] { s.lanzar(a, {YT}); }).isEmpty());
	COMPROBAR(tras([&] { s.ponerNegro(YT, true); }) == Avisos{u"cambio"_s});
	COMPROBAR(tras([&] { s.ponerNegro(YT, false); }) == Avisos{u"cambio"_s});
	COMPROBAR(tras([&] { s.vaciar(extra); }) == Avisos{u"cambio"_s});
	// Salida antes que entrada, y las dos antes del cambio.
	COMPROBAR(tras([&] { s.lanzar(b, {YT}); }) == Avisos{u"-a"_s, u"+b"_s, u"cambio"_s});
	COMPROBAR(tras([&] { s.lanzar(texto, {YT}); }) == Avisos{u"-b"_s, u"cambio"_s});
	COMPROBAR(tras([&] { s.lanzar(a, {extra}); }) == Avisos{u"+a"_s, u"cambio"_s});
	COMPROBAR(tras([&] { s.seguirYouTube(extra, true); }) == Avisos{u"-a"_s, u"cambio"_s});
	s.lanzar(a, {YT});
	COMPROBAR(tras([&] { s.vaciar(YT); }) == Avisos{u"-a"_s, u"cambio"_s});

	// Sin empezar solo, y conservando la posición.
	Entrada quieto = *p.buscar(a);
	quieto.reproduccion.empezarAlLanzar = false;
	quieto.reproduccion.rebobinarAlSalir = false;
	p.actualizar(quieto);
	COMPROBAR(tras([&] { s.lanzar(a, {YT}); }) == Avisos{u"cambio"_s});
	COMPROBAR(tras([&] { s.vaciar(YT); }) == Avisos{u"=a"_s, u"cambio"_s});

	// Qué tipos se reproducen.
	for (int i = 0; i <= static_cast<int>(TipoContenido::EntradaAudio); ++i) {
		const auto tipo = static_cast<TipoContenido>(i);
		if (tipo == TipoContenido::Composicion)
			continue;
		const QUuid id = p.agregar(entrada(u"x"_s, tipo));
		const bool reproducible = tipo == TipoContenido::Video || tipo == TipoContenido::Audio ||
								  tipo == TipoContenido::Lista || tipo == TipoContenido::Fotos ||
								  tipo == TipoContenido::CuentaRegresiva;
		COMPROBAR(tras([&] { s.lanzar(id, {YT}); }).contains(u"+x"_s) == reproducible);
		const bool audio = tipo == TipoContenido::Audio;
		COMPROBAR(tras([&] { audio ? s.detenerAudio(id) : s.vaciar(YT); }).contains(u"-x"_s) == reproducible);
	}

	// Composición: según sus piezas visibles.
	const QUuid comp = p.agregar(entrada(u"c"_s, TipoContenido::Composicion));
	p.agregarPieza(comp, {{}, u"texto"_s, {TipoContenido::Texto, u"x"_s}});
	const QUuid pieza = p.agregarPiezaDesdeBoveda(comp, b);
	COMPROBAR(tras([&] { s.lanzar(comp, {YT}); }) == Avisos{u"+c"_s, u"cambio"_s});
	COMPROBAR(tras([&] { s.vaciar(YT); }) == Avisos{u"-c"_s, u"cambio"_s});
	Pieza oculta = p.buscar(comp)->piezas[1];
	oculta.visible = false;
	p.actualizarPieza(comp, oculta);
	COMPROBAR(!pieza.isNull() && tras([&] { s.lanzar(comp, {YT}); }) == Avisos{u"cambio"_s});
	// Al salir cuentan también las ocultas.
	COMPROBAR(tras([&] { s.vaciar(YT); }) == Avisos{u"-c"_s, u"cambio"_s});

	// Ocultar el video con la composición al aire no lo deja sonando al salir.
	oculta.visible = true;
	p.actualizarPieza(comp, oculta);
	s.lanzar(comp, {YT});
	oculta.visible = false;
	p.actualizarPieza(comp, oculta);
	COMPROBAR(tras([&] { s.vaciar(YT); }) == Avisos{u"-c"_s, u"cambio"_s});
	// Sin piezas reproducibles no hay órdenes.
	p.quitarPieza(comp, pieza);
	COMPROBAR(tras([&] { s.lanzar(comp, {YT}); }) == Avisos{u"cambio"_s});
	COMPROBAR(tras([&] { s.vaciar(YT); }) == Avisos{u"cambio"_s});
}

void probarTermino()
{
	Proyecto p;
	const QUuid extra = p.agregarSalida(u"Patio"_s);
	const QUuid camara = p.agregar(nuevaEntrada(TipoContenido::Camara, u"cam"_s));
	const QUuid otraCamara = p.agregar(nuevaEntrada(TipoContenido::Camara, u"cam2"_s));
	const QUuid ultimo = video(p, u"ultimo"_s);
	const QUuid repite = video(p, u"repite"_s);
	const QUuid vuelve = video(p, u"vuelve"_s, AlTerminar::VolverAnterior);
	const QUuid negro = video(p, u"negro"_s, AlTerminar::Negro);
	const QUuid va = video(p, u"va"_s, AlTerminar::IrAEntrada, camara);
	Sesion s(p);
	Avisos v;
	vigilar(s, v);
	const auto tras = [&v](auto operacion) {
		v.clear();
		operacion();
		return v;
	};

	// Último cuadro y repetir no cambian nada.
	for (const QUuid &id : {ultimo, repite}) {
		s.lanzar(camara, AMBAS);
		s.lanzar(id, AMBAS);
		COMPROBAR(tras([&] { s.termino(id); }).isEmpty() && s.alAire(YT) == id && s.alAire(SALA) == id);
	}

	// Sin anterior no pasa nada.
	s.vaciar(YT);
	s.lanzar(vuelve, {YT});
	COMPROBAR(tras([&] { s.termino(vuelve); }).isEmpty() && s.alAire(YT) == vuelve);

	// Cada salida vuelve a lo suyo; la sala que sigue refleja a YouTube. El previo no se toca.
	s.lanzar(camara, {YT});
	s.lanzar(otraCamara, {extra});
	s.ponerEnPrevio(ultimo);
	s.lanzar(vuelve, {YT, extra});
	COMPROBAR(tras([&] { s.termino(vuelve); }) == Avisos{u"-vuelve"_s, u"cambio"_s});
	COMPROBAR(s.alAire(YT) == camara && s.alAire(SALA) == camara && s.alAire(extra) == otraCamara);
	COMPROBAR(s.sigueYouTube(SALA) && s.previo() == ultimo);
	// Ya no está al aire: se ignora. Lo que no existe también.
	COMPROBAR(tras([&] { s.termino(vuelve); }).isEmpty());
	COMPROBAR(tras([&] { s.termino(QUuid::createUuid()); s.termino(QUuid()); }).isEmpty());

	// El anterior ya quitado: se queda.
	const QUuid pasajera = p.agregar(entrada(u"pasajera"_s));
	s.lanzar(pasajera, {YT});
	s.lanzar(vuelve, {YT});
	COMPROBAR(s.quitar(pasajera).isEmpty());
	COMPROBAR(tras([&] { s.termino(vuelve); }).isEmpty() && s.alAire(YT) == vuelve);

	// Negro: solo donde está, sin órdenes, y quien sigue también.
	s.vaciar(extra);
	s.lanzar(otraCamara, {extra});
	s.lanzar(negro, {YT});
	COMPROBAR(tras([&] { s.termino(negro); }) == Avisos{u"cambio"_s});
	COMPROBAR(s.enNegro(YT) && s.enNegro(SALA) && !s.enNegro(extra) && s.alAire(YT) == negro);
	COMPROBAR(tras([&] { s.termino(negro); }).isEmpty());

	// Sala independiente: cada una lo suyo.
	s.lanzar(camara, {SALA});
	s.lanzar(vuelve, {SALA});
	s.lanzar(otraCamara, {YT});
	s.termino(vuelve);
	COMPROBAR(s.alAire(SALA) == camara && s.alAire(YT) == otraCamara && !s.sigueYouTube(SALA));

	// Una salida en negro por el operador no se destapa sola.
	s.lanzar(vuelve, {SALA});
	s.ponerNegro(SALA, true);
	s.termino(vuelve);
	COMPROBAR(s.alAire(SALA) == camara && s.enNegro(SALA));

	// Ir a otra entrada; una orden de entrada como cualquiera.
	s.seguirYouTube(SALA, true);
	s.ponerNegro(SALA, false);
	s.vaciar(extra);
	s.lanzar(va, {YT});
	COMPROBAR(tras([&] { s.termino(va); }) == Avisos{u"-va"_s, u"cambio"_s});
	COMPROBAR(s.alAire(YT) == camara && s.alAire(SALA) == camara && s.sigueYouTube(SALA));

	// Sin siguiente válida: nada. Ni a sí misma.
	Entrada cambiada = *p.buscar(va);
	for (const QUuid &siguiente : {QUuid(), QUuid::createUuid(), va}) {
		cambiada.reproduccion.entradaSiguiente = siguiente;
		p.actualizar(cambiada);
		s.lanzar(va, {YT});
		COMPROBAR(tras([&] { s.termino(va); }).isEmpty() && s.alAire(YT) == va);
	}

	// Seguir y la sala: sigue reflejando aunque antes tuviera otra cosa.
	s.lanzar(otraCamara, {SALA});
	s.lanzar(camara, {YT});
	s.lanzar(vuelve, {YT});
	s.seguirYouTube(SALA, true);
	s.termino(vuelve);
	COMPROBAR(s.alAire(SALA) == camara && s.alAire(YT) == camara);
}

void probarBucles()
{
	Proyecto p;
	const QUuid camara = p.agregar(nuevaEntrada(TipoContenido::Camara, u"cam"_s));
	const QUuid a = video(p, u"a"_s, AlTerminar::VolverAnterior);
	const QUuid b = video(p, u"b"_s, AlTerminar::VolverAnterior);
	Sesion s(p);
	Avisos v;
	vigilar(s, v);

	// Dos que vuelven: B devuelve a A y ahí se detiene.
	s.lanzar(a, {YT});
	s.lanzar(b, {YT});
	v.clear();
	s.termino(b);
	COMPROBAR(v == Avisos{u"-b"_s, u"+a"_s, u"cambio"_s} && s.alAire(YT) == a);
	v.clear();
	s.termino(a);
	COMPROBAR(v.isEmpty() && s.alAire(YT) == a && s.alAire(SALA) == a);
	// Un lanzamiento del operador vuelve a dar anterior.
	s.lanzar(b, {YT});
	s.termino(b);
	COMPROBAR(s.alAire(YT) == a);

	// A va a B y B vuelve: no regresa a A, sino a lo que había antes de A.
	const QUuid vuelta = video(p, u"vuelta"_s, AlTerminar::VolverAnterior);
	const QUuid intro = video(p, u"intro"_s, AlTerminar::IrAEntrada, vuelta);
	s.lanzar(camara, {YT});
	s.lanzar(intro, {YT});
	s.termino(intro);
	COMPROBAR(s.alAire(YT) == vuelta);
	s.termino(vuelta);
	COMPROBAR(s.alAire(YT) == camara);

	// Sin nada antes de la primera, la segunda se queda.
	s.vaciar(YT);
	s.lanzar(intro, {YT});
	s.termino(intro);
	s.termino(vuelta);
	COMPROBAR(s.alAire(YT) == vuelta);

	// Si lo de antes era la propia segunda, tampoco hay anterior.
	s.lanzar(intro, {YT});
	s.termino(intro);
	v.clear();
	s.termino(vuelta);
	COMPROBAR(v.isEmpty() && s.alAire(YT) == vuelta);
}

void probarSonidoPorContenido()
{
	Proyecto p;
	const QUuid camara = p.agregar(nuevaEntrada(TipoContenido::Camara, u"cam"_s));
	const QUuid red = p.agregar(nuevaEntrada(TipoContenido::CamaraRed, u"red"_s));
	Entrada v = entrada(u"v"_s, TipoContenido::Video, u"C:/v.mp4"_s);
	v.contenido.volumen = 0.3;
	v.contenido.retrasoAudioMs = 200;
	v.contenido.inicioMs = 1000;
	v.contenido.finMs = 2000;
	v.contenido.repetir = true;
	const QUuid video = p.agregar(v);

	// En una composición cada pieza conserva su sonido y su recorte.
	const QUuid comp = p.agregar(nuevaEntrada(TipoContenido::Composicion, u"c"_s));
	for (const QUuid &id : {camara, red, video})
		COMPROBAR(!p.agregarPiezaDesdeBoveda(comp, id).isNull());
	const QList<Pieza> piezas = p.buscar(comp)->piezas;
	COMPROBAR(!piezas[0].contenido.audio && !piezas[1].contenido.audio);
	COMPROBAR(piezas[2].contenido == p.buscar(video)->contenido);
	// El control general de la composición es aparte.
	COMPROBAR(p.buscar(comp)->contenido.audio && p.buscar(comp)->contenido.volumen == 1.0);
	COMPROBAR(!p.agregarPiezaDesdeArchivo(comp, u"C:/a.mp4"_s, {}).id.isNull());
	const Contenido arrastrado = p.buscar(comp)->piezas.last().contenido;
	COMPROBAR(arrastrado.audio && arrastrado.volumen == 1.0 && !arrastrado.repetir && arrastrado.finMs == 0);

	// Las piezas se validan igual que las entradas.
	const auto acepta = [&](auto alterar) {
		Pieza pieza = p.buscar(comp)->piezas[2];
		alterar(pieza.contenido);
		return p.actualizarPieza(comp, pieza);
	};
	COMPROBAR(acepta([](Contenido &c) { c.volumen = 0; c.retrasoAudioMs = 5000; }));
	const Entrada antes = *p.buscar(comp);
	COMPROBAR(!acepta([](Contenido &c) { c.volumen = 1.5; }));
	COMPROBAR(!acepta([](Contenido &c) { c.volumen = -1; }));
	COMPROBAR(!acepta([](Contenido &c) { c.retrasoAudioMs = -1; }));
	COMPROBAR(!acepta([](Contenido &c) { c.retrasoAudioMs = 5001; }));
	COMPROBAR(!acepta([](Contenido &c) { c.inicioMs = -1; }));
	COMPROBAR(!acepta([](Contenido &c) { c.finMs = 1000; }));
	COMPROBAR(*p.buscar(comp) == antes);

	// Y se guardan.
	QTemporaryDir temporal;
	const QString ruta = temporal.path() + u"/p.json"_s;
	COMPROBAR(Almacen::guardar(p, ruta).correcto);
	COMPROBAR(Almacen::cargar(ruta).proyecto.entradas() == p.entradas());
}

void probarRepetir()
{
	Proyecto p;
	const QUuid camara = p.agregar(nuevaEntrada(TipoContenido::Camara, u"cam"_s));
	const QUuid fondo = video(p, u"fondo"_s, AlTerminar::IrAEntrada, camara);
	const QUuid cancion = p.agregar(nuevaEntrada(TipoContenido::Audio, u"m"_s, u"C:/m.mp3"_s));
	for (const QUuid &id : {fondo, cancion}) {
		Entrada e = *p.buscar(id);
		e.contenido.repetir = true;
		p.actualizar(e);
	}
	Sesion s(p);
	Avisos v;
	vigilar(s, v);
	s.lanzar(fondo, {YT});
	s.lanzar(cancion);
	v.clear();
	s.termino(fondo);
	s.termino(cancion);
	COMPROBAR(v.isEmpty() && s.alAire(YT) == fondo && s.suena(cancion));

	Entrada sinRepetir = *p.buscar(fondo);
	sinRepetir.contenido.repetir = false;
	p.actualizar(sinRepetir);
	s.termino(fondo);
	COMPROBAR(s.alAire(YT) == camara);

	// Una cuenta regresiva empieza al lanzarla y al llegar a cero pasa sola a la cámara.
	Entrada cuenta = nuevaEntrada(TipoContenido::CuentaRegresiva, u"cuenta"_s);
	cuenta.reproduccion = {AlTerminar::IrAEntrada, camara};
	const QUuid id = p.agregar(cuenta);
	v.clear();
	s.lanzar(id, {YT});
	s.termino(id);
	COMPROBAR(v == Avisos{u"+cuenta"_s, u"cambio"_s, u"-cuenta"_s, u"cambio"_s} && s.alAire(YT) == camara);
}

void probarAudios()
{
	Proyecto p;
	const QUuid patio = p.agregarSalida(u"Patio"_s);
	const QUuid a = p.agregar(nuevaEntrada(TipoContenido::Audio, u"a"_s, u"C:/a.mp3"_s));
	const QUuid b = p.agregar(nuevaEntrada(TipoContenido::Audio, u"b"_s, u"C:/b.mp3"_s));
	const QUuid mesa = p.agregar(nuevaEntrada(TipoContenido::EntradaAudio, u"mesa"_s, u"usb"_s));
	Entrada l = nuevaEntrada(TipoContenido::Lista, u"lista"_s);
	l.contenido.elementos = {{u"C:/1.MP3"_s}, {u"C:/2.wav"_s, false}};
	const QUuid lista = p.agregar(l);
	const QUuid camara = p.agregar(nuevaEntrada(TipoContenido::Camara, u"cam"_s));
	const QUuid clip = video(p, u"clip"_s);

	// Qué es solo audio.
	COMPROBAR(soloAudio(p.buscar(a)->contenido) && soloAudio(p.buscar(mesa)->contenido) &&
			  soloAudio(p.buscar(lista)->contenido));
	COMPROBAR(!soloAudio(p.buscar(clip)->contenido) && !soloAudio(p.buscar(camara)->contenido));
	l.contenido.elementos = {};
	COMPROBAR(!soloAudio(l.contenido));
	l.contenido.elementos = {{u"C:/1.mp3"_s}, {u"C:/v.mp4"_s, false}};
	COMPROBAR(!soloAudio(l.contenido));
	l.contenido.tipo = TipoContenido::Fotos;
	l.contenido.elementos = {{u"C:/1.mp3"_s}};
	COMPROBAR(!soloAudio(l.contenido));

	Sesion s(p);
	Avisos v;
	vigilar(s, v);
	const auto tras = [&v](auto operacion) {
		v.clear();
		operacion();
		return v;
	};
	s.lanzar(camara, {YT});
	s.ponerNegro(YT, true);
	s.lanzar(clip, {patio});
	s.ponerEnPrevio(camara);

	// Lanzar un audio no toca salidas, previo, modos ni negros.
	COMPROBAR(tras([&] { COMPROBAR(s.lanzar(a)); }) == Avisos{u"+a"_s, u"cambio"_s});
	COMPROBAR(tras([&] { COMPROBAR(s.lanzar(lista, {SALA, patio})); }) == Avisos{u"+lista"_s, u"cambio"_s});
	COMPROBAR(s.alAire(YT) == camara && s.alAire(SALA) == camara && s.alAire(patio) == clip);
	COMPROBAR(s.previo() == camara && s.sigueYouTube(SALA) && s.enNegro(YT));
	COMPROBAR(s.suena(a) && s.suena(lista) && !s.suena(b) && !s.suena(camara));
	COMPROBAR(tras([&] { COMPROBAR(s.lanzar(a)); }).isEmpty());
	COMPROBAR(!s.lanzar(a, Destinos{}));
	// Ni previo ni entrada de audio.
	COMPROBAR(tras([&] {
		COMPROBAR(!s.ponerEnPrevio(a) && !s.ponerEnPrevio(lista) && !s.ponerEnPrevio(mesa));
		COMPROBAR(!s.lanzar(mesa) && !s.lanzar(mesa, {YT}));
	}).isEmpty());
	COMPROBAR(s.previo() == camara && !s.suena(mesa));

	// No se puede hacer desaparecer lo que suena.
	COMPROBAR(s.quitar(a).contains(u"sonando"_s) && p.buscar(a));
	Proyecto sinA = p;
	sinA.quitar(a);
	COMPROBAR(s.restaurar(sinA).contains(u"sonando"_s) && p.buscar(a));
	// Silenciar o cambiar el volumen no afecta.
	Entrada callada = *p.buscar(a);
	callada.contenido.audio = false;
	callada.contenido.volumen = 0;
	COMPROBAR(p.actualizar(callada) && s.suena(a));

	COMPROBAR(tras([&] { COMPROBAR(s.detenerAudio(a)); }) == Avisos{u"-a"_s, u"cambio"_s});
	COMPROBAR(tras([&] { COMPROBAR(!s.detenerAudio(a) && !s.detenerAudio(camara)); }).isEmpty());
	Entrada conserva = *p.buscar(lista);
	conserva.reproduccion.rebobinarAlSalir = false;
	conserva.reproduccion.empezarAlLanzar = false;
	p.actualizar(conserva);
	COMPROBAR(tras([&] { s.detenerAudio(lista); }) == Avisos{u"=lista"_s, u"cambio"_s});
	// Lanzar un audio siempre lo hace sonar.
	COMPROBAR(tras([&] { s.lanzar(lista); }) == Avisos{u"+lista"_s, u"cambio"_s});
	s.detenerAudio(lista);
	COMPROBAR(s.quitar(lista).isEmpty());

	// Al terminar sale de «sonando»; solo sigue con otro audio.
	const auto alTerminar = [&](AlTerminar opcion, const QUuid &siguiente) {
		Entrada e = *p.buscar(a);
		e.reproduccion.alTerminar = opcion;
		e.reproduccion.entradaSiguiente = siguiente;
		p.actualizar(e);
		s.detenerAudio(a);
		s.detenerAudio(b);
		s.lanzar(a);
		return tras([&] { s.termino(a); });
	};
	const Avisos soloFin{u"-a"_s, u"cambio"_s};
	for (const AlTerminar opcion : {AlTerminar::UltimoCuadro, AlTerminar::VolverAnterior, AlTerminar::Negro}) {
		COMPROBAR(alTerminar(opcion, b) == soloFin && !s.suena(a) && !s.suena(b));
		COMPROBAR(s.alAire(YT) == camara && s.alAire(patio) == clip && !s.enNegro(patio));
	}
	for (const QUuid &siguiente : {camara, clip, mesa, a, QUuid()})
		COMPROBAR(alTerminar(AlTerminar::IrAEntrada, siguiente) == soloFin && s.alAire(YT) == camara);
	COMPROBAR(alTerminar(AlTerminar::IrAEntrada, b) == Avisos{u"-a"_s, u"+b"_s, u"cambio"_s} && s.suena(b));
	// Lo que no suena ni está al aire se ignora.
	COMPROBAR(tras([&] { s.termino(a); }).isEmpty());

	// De un video a un audio: la imagen no cambia y el audio suena.
	s.detenerAudio(b);
	Entrada conAudio = *p.buscar(clip);
	conAudio.reproduccion.alTerminar = AlTerminar::IrAEntrada;
	conAudio.reproduccion.entradaSiguiente = b;
	p.actualizar(conAudio);
	s.lanzar(clip, {YT});
	COMPROBAR(tras([&] { s.termino(clip); }) == Avisos{u"+b"_s, u"cambio"_s});
	COMPROBAR(s.alAire(YT) == clip && s.alAire(SALA) == clip && s.suena(b));
	COMPROBAR(tras([&] { s.termino(clip); }).isEmpty());
	// Hacia una entrada de audio no pasa nada.
	s.detenerAudio(b);
	conAudio.reproduccion.entradaSiguiente = mesa;
	p.actualizar(conAudio);
	COMPROBAR(tras([&] { s.termino(clip); }).isEmpty() && s.alAire(YT) == clip);
	// Si el video no está al aire, tampoco.
	conAudio.reproduccion.entradaSiguiente = b;
	p.actualizar(conAudio);
	s.vaciar(YT);
	s.vaciar(patio);
	COMPROBAR(tras([&] { s.termino(clip); }).isEmpty() && !s.suena(b));
}

void probarSalirDelPrevio()
{
	Proyecto p;
	const QUuid patio = p.agregarSalida(u"Patio"_s);
	const QUuid a = video(p, u"a"_s);
	const QUuid b = video(p, u"b"_s);
	const QUuid t = p.agregar(entrada(u"t"_s));
	const QUuid comp = p.agregar(entrada(u"c"_s, TipoContenido::Composicion));
	Pieza oculta{{}, u"v"_s, p.buscar(a)->contenido};
	oculta.visible = false;
	p.agregarPieza(comp, oculta);
	Sesion s(p);
	Avisos v;
	vigilar(s, v);
	const auto tras = [&v](auto operacion) {
		v.clear();
		operacion();
		return v;
	};

	COMPROBAR(tras([&] { s.ponerEnPrevio(a); }) == Avisos{u"cambio"_s});
	COMPROBAR(tras([&] { s.ponerEnPrevio(a); }).isEmpty());
	COMPROBAR(tras([&] { s.ponerEnPrevio(t); }) == Avisos{u"=a"_s, u"cambio"_s});
	COMPROBAR(tras([&] { s.ponerEnPrevio(comp); }) == Avisos{u"cambio"_s});
	COMPROBAR(tras([&] { s.ponerEnPrevio(a); }) == Avisos{u"=c"_s, u"cambio"_s});
	// Del previo al aire: solo reproducir.
	COMPROBAR(tras([&] { s.lanzarPrevio(); }) == Avisos{u"+a"_s, u"cambio"_s});
	// Al aire y en previo: dejar el previo no la para.
	s.ponerEnPrevio(a);
	COMPROBAR(tras([&] { s.ponerEnPrevio(t); }) == Avisos{u"cambio"_s});
	// Sale del aire y pasa a previo: solo la orden de salida.
	s.ponerEnPrevio(b);
	COMPROBAR(tras([&] { s.lanzarPrevio(); }) == Avisos{u"-a"_s, u"+b"_s, u"cambio"_s} && s.previo() == a);
	// Sigue preparada aunque se lance a otra salida y se vacíe.
	s.ponerEnPrevio(a);
	COMPROBAR(tras([&] { s.lanzar(a, {patio}); }) == Avisos{u"+a"_s, u"cambio"_s});
	s.vaciar(patio);
	// En previo y al aire: no se pausa hasta salir del aire.
	s.ponerEnPrevio(b);
	COMPROBAR(tras([&] { s.ponerEnPrevio(t); }) == Avisos{u"cambio"_s});
	s.ponerEnPrevio(b);
	s.vaciar(YT);
	COMPROBAR(tras([&] { s.ponerEnPrevio(t); }) == Avisos{u"=b"_s, u"cambio"_s});
	// Quitada de la bóveda no hay a quién dar la orden.
	s.ponerEnPrevio(a);
	COMPROBAR(tras([&] { COMPROBAR(s.quitar(a).isEmpty()); }) == Avisos{u"cambio"_s});
}

// Lanzar de nuevo algo que terminó lo empieza otra vez; si no terminó, sigue donde estaba.
void probarRelanzar()
{
	Proyecto p;
	const QUuid a = video(p, u"a"_s);
	const QUuid negro = video(p, u"n"_s, AlTerminar::Negro);
	Entrada parado = entrada(u"p"_s, TipoContenido::Video, u"C:/v.mp4"_s);
	parado.reproduccion.empezarAlLanzar = false;
	const QUuid quieto = p.agregar(parado);
	const QUuid sonido = p.agregar(entrada(u"s"_s, TipoContenido::Audio, u"C:/s.mp3"_s));
	Sesion s(p);
	Avisos v;
	vigilar(s, v);
	QSet<QUuid> terminadas;
	s.alRelanzar = [&](const QUuid &id) {
		if (!terminadas.remove(id))
			return false;
		v.append(u"|"_s + s.proyecto().buscar(id)->nombre);
		return true;
	};
	const auto termina = [&](const QUuid &id) {
		terminadas.insert(id);
		s.termino(id);
		v.clear();
	};
	const auto tras = [&v](auto operacion) {
		v.clear();
		operacion();
		return v;
	};

	s.lanzar(a, {YT});
	COMPROBAR(tras([&] { s.lanzar(a, {YT}); }).isEmpty());
	termina(a);
	COMPROBAR(tras([&] { s.lanzar(a, {YT}); }) == Avisos{u"|a"_s, u"+a"_s});
	s.lanzar(negro, {YT});
	termina(negro);
	COMPROBAR(s.enNegro(YT));
	COMPROBAR(tras([&] { s.lanzar(negro, {YT}); }) == Avisos({u"|n"_s, u"cambio"_s, u"+n"_s}));
	COMPROBAR(!s.enNegro(YT));
	// Sin «empezar al lanzar» queda al principio y en pausa.
	s.lanzar(quieto, {YT});
	termina(quieto);
	COMPROBAR(tras([&] { s.lanzar(quieto, {YT}); }) == Avisos{u"|p"_s});
	// Fuera del aire la orden de empezar es la de siempre, una sola.
	termina(a);
	COMPROBAR(tras([&] { s.lanzar(a, {YT}); }).count(u"+a"_s) == 1);
	s.lanzar(sonido);
	termina(sonido);
	COMPROBAR(tras([&] { s.lanzar(sonido); }).count(u"+s"_s) == 1);
}

} // namespace

void probarReproduccion()
{
	probarSonidoPorContenido();
	probarRepetir();
	probarAudios();
	probarSalirDelPrevio();
	probarOrdenes();
	probarTermino();
	probarBucles();
	probarRelanzar();
}
