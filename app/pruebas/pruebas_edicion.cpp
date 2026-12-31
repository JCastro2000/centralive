#include "comun.h"

namespace {

void probarAjustesYFiltros()
{
	Proyecto p;
	Entrada original = entrada(u"Cámara"_s, TipoContenido::Camara, u"disp"_s);
	original.contenido.ajustes = ajustesRaros();
	original.contenido.filtros = {{{}, u"Color"_s, u"color_filter"_s, true, ajustesRaros()},
								  {{}, u"Recorte"_s, u"crop_filter"_s, false, {}}};
	const QUuid a = p.agregar(original);
	const QList<Filtro> filtros = p.buscar(a)->contenido.filtros;
	COMPROBAR(!filtros[0].id.isNull() && !filtros[1].id.isNull() && filtros[0].id != filtros[1].id);
	COMPROBAR(filtros[0].nombre == u"Color"_s && filtros[1].nombre == u"Recorte"_s && !filtros[1].activo);

	// La copia desde la bóveda lleva lo mismo, con ids de filtro nuevos.
	const QUuid comp = p.agregar(entrada(u"c"_s, TipoContenido::Composicion));
	const QUuid pieza = p.agregarPiezaDesdeBoveda(comp, a);
	const QUuid segunda = p.agregarPiezaDesdeBoveda(comp, a);
	COMPROBAR(!pieza.isNull() && !segunda.isNull());
	if (pieza.isNull() || segunda.isNull())
		return;
	const Contenido copia = p.buscar(comp)->piezas[0].contenido;
	COMPROBAR(copia.ajustes == ajustesRaros() && copia.filtros.size() == 2);
	for (int i = 0; i < 2; ++i) {
		COMPROBAR(!copia.filtros[i].id.isNull() && copia.filtros[i].id != filtros[i].id);
		COMPROBAR(copia.filtros[i].id != p.buscar(comp)->piezas[1].contenido.filtros[i].id);
		COMPROBAR(copia.filtros[i].tipo == filtros[i].tipo && copia.filtros[i].ajustes == filtros[i].ajustes);
		COMPROBAR(copia.filtros[i].activo == filtros[i].activo);
	}
	COMPROBAR(p.buscar(a)->contenido.filtros == filtros);
	COMPROBAR(p.buscar(comp)->piezas[0].recorte == QMargins());

	// Ids de filtro repetidos: dentro de una entrada, entre entradas y en piezas.
	Entrada repetida = entrada(u"r"_s);
	repetida.contenido.filtros = {filtros[0]};
	COMPROBAR(p.agregar(repetida).isNull());
	const QUuid nuevo = QUuid::createUuid();
	repetida.contenido.filtros = {{nuevo, u"1"_s, u"t"_s, true, {}}, {nuevo, u"2"_s, u"t"_s, true, {}}};
	COMPROBAR(p.agregar(repetida).isNull() && p.entradas().size() == 2);
	Pieza cambiada = p.buscar(comp)->piezas[0];
	cambiada.contenido.filtros[0].id = filtros[0].id;
	COMPROBAR(!p.actualizarPieza(comp, cambiada));
	COMPROBAR(p.agregarPieza(comp, {{}, u"x"_s, {TipoContenido::Texto, u"x"_s, {}, {filtros[1]}}}).isNull());
	COMPROBAR(p.buscar(comp)->piezas.size() == 2 && p.buscar(comp)->piezas[0].contenido == copia);
	COMPROBAR(p.agregarPieza(comp, {pieza, u"x"_s, {}}).isNull()); // Id de pieza repetido.

	// Cambiar sin tocar los ids se acepta, y un filtro nuevo recibe id.
	cambiada = p.buscar(comp)->piezas[0];
	cambiada.contenido.filtros.append({{}, u"Nuevo"_s, u"t"_s, true, {}});
	COMPROBAR(p.actualizarPieza(comp, cambiada) && p.buscar(comp)->piezas[0].id == pieza);
	COMPROBAR(!p.buscar(comp)->piezas[0].contenido.filtros[2].id.isNull());
	Entrada editada = *p.buscar(a);
	editada.contenido.filtros.swapItemsAt(0, 1);
	COMPROBAR(p.actualizar(editada) && p.buscar(a)->contenido.filtros[0].id == filtros[1].id);

	// El recorte no puede ser negativo.
	cambiada = p.buscar(comp)->piezas[0];
	cambiada.recorte = {1, 2, 3, 4};
	COMPROBAR(p.actualizarPieza(comp, cambiada) && p.buscar(comp)->piezas[0].recorte == QMargins(1, 2, 3, 4));
	for (const QMargins &malo : {QMargins(-1, 0, 0, 0), QMargins(0, -1, 0, 0), QMargins(0, 0, -1, 0),
								 QMargins(0, 0, 0, -1)}) {
		cambiada.recorte = malo;
		COMPROBAR(!p.actualizarPieza(comp, cambiada));
		COMPROBAR(p.agregarPieza(comp, {{}, u"x"_s, {}, {0, 0, 1, 1}, true, malo}).isNull());
	}
}

void probarArrastreEnComposicion()
{
	Proyecto p;
	const QUuid comp = p.agregar(entrada(u"c"_s, TipoContenido::Composicion));
	const auto foto = p.agregarPiezaDesdeArchivo(comp, u"C:/Fotos/Niña.v2.JPG"_s, {1080, 1920});
	COMPROBAR(!foto.id.isNull() && foto.motivo.isEmpty() && p.entradas().size() == 1);
	const Pieza pieza = p.buscar(comp)->piezas[0];
	COMPROBAR(pieza.id == foto.id && pieza.nombre == u"Niña.v2"_s && pieza.visible);
	COMPROBAR(pieza.contenido.tipo == TipoContenido::Imagen && pieza.contenido.dato == u"C:/Fotos/Niña.v2.JPG"_s);
	COMPROBAR(pieza.rectangulo == QRect(656, 0, 608, 1080));

	for (const QSize &malo : {QSize(), QSize(0, 100), QSize(100, -1)}) {
		const auto video = p.agregarPiezaDesdeArchivo(comp, u"C:/v/a.mp4"_s, malo);
		COMPROBAR(!video.id.isNull());
		COMPROBAR(p.buscar(comp)->piezas.last().contenido.tipo == TipoContenido::Video);
		COMPROBAR(p.buscar(comp)->piezas.last().rectangulo == QRect(0, 0, 1920, 1080));
	}

	const auto rechazo = p.agregarPiezaDesdeArchivo(comp, u"C:/x/notas.txt"_s, {10, 10});
	COMPROBAR(rechazo.id.isNull() && rechazo.motivo == p.agregarArchivo(u"C:/x/notas.txt"_s).motivo);
	const QUuid texto = p.agregar(entrada(u"t"_s));
	for (const QUuid &destino : {texto, QUuid::createUuid()}) {
		const auto r = p.agregarPiezaDesdeArchivo(destino, u"C:/a.png"_s, {10, 10});
		COMPROBAR(r.id.isNull() && !r.motivo.isEmpty());
	}
	COMPROBAR(p.buscar(comp)->piezas.size() == 4 && p.entradas().size() == 2);
}

void probarTipos()
{
	Proyecto p;
	const auto tipoDe = [&p](const QString &ruta) { return p.buscar(p.agregarArchivo(ruta).id)->contenido.tipo; };
	for (const QString &extension : {u"mp3"_s, u"WAV"_s, u"m4a"_s, u"aac"_s, u"flac"_s, u"ogg"_s,
									 u"wma"_s, u"opus"_s, u"aif"_s, u"aiff"_s})
		COMPROBAR(tipoDe(u"C:/a/x."_s + extension) == TipoContenido::Audio);
	for (const QString &extension : {u"ts"_s, u"MTS"_s, u"m2ts"_s})
		COMPROBAR(tipoDe(u"C:/a/x."_s + extension) == TipoContenido::Video);
	for (const QString &extension : {u"pdf"_s, u"PPT"_s, u"pptx"_s})
		COMPROBAR(tipoDe(u"C:/a/x."_s + extension) == TipoContenido::Presentacion);

	// Varios a la vez: una entrada por archivo y los rechazados con motivo.
	Proyecto varios;
	const auto r = varios.agregarArchivos({u"C:/a/1.png"_s, u"C:/a/n.txt"_s, u"C:/a/2.mp3"_s, u"C:/a/m"_s});
	COMPROBAR(r.creadas.size() == 2 && varios.entradas().size() == 2);
	COMPROBAR(varios.posicion(r.creadas[0]) == 1 && varios.buscar(r.creadas[1])->nombre == u"2"_s);
	COMPROBAR(r.rechazados.size() == 2 && r.rechazados[0].ruta == u"C:/a/n.txt"_s &&
			  r.rechazados[1].ruta == u"C:/a/m"_s);
	COMPROBAR(!r.rechazados[0].motivo.isEmpty() && !r.rechazados[1].motivo.isEmpty());

	// Valores iniciales: solo las cámaras entran sin audio.
	for (int i = 0; i <= static_cast<int>(TipoContenido::EntradaAudio); ++i) {
		const auto tipo = static_cast<TipoContenido>(i);
		const Entrada e = nuevaEntrada(tipo, u"n"_s, u"d"_s);
		COMPROBAR(e.contenido.tipo == tipo && e.nombre == u"n"_s && e.contenido.dato == u"d"_s);
		COMPROBAR(e.contenido.audio == (tipo != TipoContenido::Camara && tipo != TipoContenido::CamaraRed &&
										 tipo != TipoContenido::EntradaAudio));
		COMPROBAR(e.contenido.volumen == 1.0 && e.contenido.retrasoAudioMs == 0 &&
				  e.contenido.inicioMs == 0 && e.contenido.finMs == 0 && !e.contenido.repetir && e.reproduccion == Reproduccion{});
	}
	const Reproduccion inicial;
	COMPROBAR(inicial.alTerminar == AlTerminar::UltimoCuadro && inicial.empezarAlLanzar &&
			  inicial.rebobinarAlSalir);

	// Límites de las opciones.
	const QUuid id = p.agregar(entrada(u"v"_s, TipoContenido::Video, u"C:/a.mp4"_s));
	const auto acepta = [&](auto alterar) {
		Entrada e = *p.buscar(id);
		alterar(e);
		return p.actualizar(e);
	};
	COMPROBAR(acepta([](Entrada &e) { e.contenido.volumen = 0; e.contenido.retrasoAudioMs = 5000; }));
	COMPROBAR(acepta([](Entrada &e) { e.contenido.volumen = 1; e.contenido.inicioMs = 500; }));
	COMPROBAR(acepta([](Entrada &e) { e.contenido.finMs = 501; }));
	const Entrada antes = *p.buscar(id);
	COMPROBAR(!acepta([](Entrada &e) { e.contenido.volumen = -0.01; }));
	COMPROBAR(!acepta([](Entrada &e) { e.contenido.volumen = 1.01; }));
	COMPROBAR(!acepta([](Entrada &e) { e.contenido.volumen = std::numeric_limits<double>::quiet_NaN(); }));
	COMPROBAR(!acepta([](Entrada &e) { e.contenido.retrasoAudioMs = -1; }));
	COMPROBAR(!acepta([](Entrada &e) { e.contenido.retrasoAudioMs = 5001; }));
	COMPROBAR(!acepta([](Entrada &e) { e.contenido.inicioMs = -1; }));
	COMPROBAR(!acepta([](Entrada &e) { e.contenido.finMs = 500; }));
	COMPROBAR(!acepta([](Entrada &e) { e.contenido.finMs = -1; }));
	COMPROBAR(!acepta([](Entrada &e) { e.contenido.elementos = {{u"a"_s}}; }));
	COMPROBAR(*p.buscar(id) == antes);

	// Al quitar la elegida como siguiente, la opción vuelve al último cuadro.
	const QUuid b = p.agregar(entrada(u"b"_s));
	const QUuid c = p.agregar(entrada(u"c"_s));
	COMPROBAR(acepta([&](Entrada &e) { e.reproduccion.alTerminar = AlTerminar::IrAEntrada; e.reproduccion.entradaSiguiente = b; }));
	// Editar la elegida no la quita.
	COMPROBAR(p.actualizar(*p.buscar(b)) && p.buscar(id)->reproduccion.entradaSiguiente == b);
	COMPROBAR(p.quitar(c) && p.buscar(id)->reproduccion.alTerminar == AlTerminar::IrAEntrada);
	COMPROBAR(p.quitar(b) && p.buscar(id)->reproduccion.alTerminar == AlTerminar::UltimoCuadro &&
			  p.buscar(id)->reproduccion.entradaSiguiente.isNull());
}

void probarEdicionDeEntradas()
{
	Proyecto p;
	Entrada comp = entrada(u"Comp"_s, TipoContenido::Composicion);
	comp.destinoHabitual = {SALA};
	comp.contenido.volumen = 0.5;
	comp.reproduccion.alTerminar = AlTerminar::Negro;
	comp.contenido.filtros = {{{}, u"f"_s, u"t"_s, true, ajustesRaros()}};
	comp.piezas = {{{}, u"pieza"_s, {TipoContenido::Texto, u"x"_s, ajustesRaros(), comp.contenido.filtros}}};
	const QUuid a = p.agregar(comp);
	const QUuid b = p.agregar(entrada(u"b"_s));

	const QUuid copia = p.duplicar(a);
	COMPROBAR(!copia.isNull() && p.posicion(copia) == 2 && p.posicion(b) == 3);
	const Entrada original = *p.buscar(a);
	Entrada doble = *p.buscar(copia);
	COMPROBAR(doble.nombre == u"Comp (copia)"_s && doble.piezas[0].id != original.piezas[0].id);
	COMPROBAR(doble.contenido.filtros[0].id != original.contenido.filtros[0].id);
	COMPROBAR(doble.piezas[0].contenido.filtros[0].id != original.piezas[0].contenido.filtros[0].id);
	// Igual en todo lo demás.
	doble.id = original.id;
	doble.nombre = original.nombre;
	doble.contenido.filtros[0].id = original.contenido.filtros[0].id;
	doble.piezas[0].id = original.piezas[0].id;
	doble.piezas[0].contenido.filtros[0].id = original.piezas[0].contenido.filtros[0].id;
	COMPROBAR(doble == original);
	const QUuid ultima = p.duplicar(b);
	COMPROBAR(p.posicion(ultima) == 4 && p.duplicar(QUuid::createUuid()).isNull() && p.entradas().size() == 4);

	// Copiar filtros: se añaden con id nuevos.
	const QUuid pieza = original.piezas[0].id;
	COMPROBAR(p.copiarFiltros(a, b) && p.buscar(b)->contenido.filtros.size() == 1);
	COMPROBAR(p.copiarFiltros(pieza, b) && p.buscar(b)->contenido.filtros.size() == 2);
	const QList<Filtro> puestos = p.buscar(b)->contenido.filtros;
	COMPROBAR(puestos[0].ajustes == ajustesRaros() && puestos[0].id != original.contenido.filtros[0].id &&
			  puestos[0].id != puestos[1].id);
	COMPROBAR(p.copiarFiltros(b, b) && p.buscar(b)->contenido.filtros.size() == 4);
	COMPROBAR(p.copiarFiltros(b, pieza) && p.buscar(a)->piezas[0].contenido.filtros.size() == 5);
	COMPROBAR(p.actualizar(*p.buscar(a)) && p.actualizar(*p.buscar(b))); // Sin ids repetidos.
	COMPROBAR(!p.copiarFiltros(a, QUuid::createUuid()) && !p.copiarFiltros(QUuid::createUuid(), a));

	// Reemplazar el archivo o dispositivo.
	Entrada foto = entrada(u"Mi foto"_s, TipoContenido::Imagen, u"C:/a/uno.png"_s);
	foto.destinoHabitual = {YT};
	foto.contenido.ajustes = ajustesRaros();
	foto.contenido.filtros = {{{}, u"f"_s, u"t"_s, true, {}}};
	const QUuid f = p.agregar(foto);
	Entrada esperada = *p.buscar(f);
	COMPROBAR(p.reemplazar(f, u"C:/b/dos.jpg"_s).isEmpty());
	esperada.contenido.dato = u"C:/b/dos.jpg"_s;
	COMPROBAR(*p.buscar(f) == esperada);
	COMPROBAR(p.reemplazar(f, u"C:/b/tres.mp4"_s).isEmpty() && p.buscar(f)->contenido.tipo == TipoContenido::Video);
	COMPROBAR(p.reemplazar(f, u"C:/b/dos.jpg"_s).isEmpty() && *p.buscar(f) == esperada);
	for (const QString &malo : {u"C:/b/x.mp3"_s, u"C:/b/x.pdf"_s, u"C:/b/x.txt"_s, QString()})
		COMPROBAR(!p.reemplazar(f, malo).isEmpty() && *p.buscar(f) == esperada);
	const QUuid audio = p.agregarArchivo(u"C:/a/x.mp3"_s).id;
	COMPROBAR(p.reemplazar(audio, u"C:/a/y.wav"_s).isEmpty());
	COMPROBAR(!p.reemplazar(audio, u"C:/a/y.mp4"_s).isEmpty());
	const QUuid camara = p.agregar(nuevaEntrada(TipoContenido::Camara, u"c"_s, u"usb-1"_s));
	COMPROBAR(p.reemplazar(camara, u"usb-2"_s).isEmpty() && p.buscar(camara)->contenido.dato == u"usb-2"_s);
	COMPROBAR(!p.buscar(camara)->contenido.audio);
	COMPROBAR(p.reemplazar(pieza, u"otro texto"_s).isEmpty() && p.buscar(a)->piezas[0].contenido.dato == u"otro texto"_s);
	const QUuid lista = p.agregar(entrada(u"l"_s, TipoContenido::Lista));
	COMPROBAR(!p.reemplazar(lista, u"C:/a.mp4"_s).isEmpty() && !p.reemplazar(a, u"x"_s).isEmpty());
	COMPROBAR(!p.reemplazar(QUuid::createUuid(), u"x"_s).isEmpty());
}

void probarArchivosQueFaltan()
{
	QTemporaryDir temporal;
	const QString raiz = temporal.path();
	for (const QString &carpeta : {u"/hay"_s, u"/busca/b"_s, u"/busca/a/honda"_s})
		COMPROBAR(QDir().mkpath(raiz + carpeta));
	escribir(raiz + u"/hay/esta.png"_s, "x");
	const QString esta = raiz + u"/hay/esta.png"_s;

	Proyecto p;
	const QUuid presente = p.agregarArchivo(esta).id;
	const QUuid video = p.agregarArchivo(u"C:/no/hay/Video.mp4"_s).id;
	const QUuid comp = p.agregar(entrada(u"c"_s, TipoContenido::Composicion));
	p.agregarPiezaDesdeArchivo(comp, u"C:/no/hay/foto.png"_s, {});
	p.agregarPiezaDesdeBoveda(comp, video);
	Entrada lista = entrada(u"l"_s, TipoContenido::Fotos);
	lista.contenido.elementos = {{u"C:/no/hay/1.png"_s}, {u"C:/no/hay/nunca.png"_s, false}, {esta}};
	const QUuid fotos = p.agregar(lista);
	p.agregar(entrada(u"cam"_s, TipoContenido::Camara, u"usb"_s));

	const QStringList faltan{u"C:/no/hay/Video.mp4"_s, u"C:/no/hay/foto.png"_s, u"C:/no/hay/1.png"_s,
							 u"C:/no/hay/nunca.png"_s};
	COMPROBAR(p.archivosQueFaltan() == faltan);
	const Proyecto antes = p;
	COMPROBAR(p.reubicar(raiz + u"/no existe"_s) == faltan && p == antes);

	// También en subcarpetas y sin mirar mayúsculas; gana el menos hondo.
	for (const QString &archivo : {u"/busca/b/video.MP4"_s, u"/busca/a/honda/video.mp4"_s,
								   u"/busca/a/honda/foto.png"_s, u"/busca/b/1.png"_s, u"/busca/a/1.png"_s,
								   u"/busca/a/esta.png"_s})
		escribir(raiz + archivo, "x");
	COMPROBAR(p.reubicar(raiz + u"/busca"_s) == QStringList{u"C:/no/hay/nunca.png"_s});
	const QString encontrado = raiz + u"/busca/b/video.MP4"_s;
	COMPROBAR(p.buscar(video)->contenido.dato == encontrado);
	COMPROBAR(p.buscar(comp)->piezas[0].contenido.dato == raiz + u"/busca/a/honda/foto.png"_s);
	COMPROBAR(p.buscar(comp)->piezas[1].contenido.dato == encontrado);
	const QList<Elemento> elementos = p.buscar(fotos)->contenido.elementos;
	COMPROBAR(elementos[0].ruta == raiz + u"/busca/a/1.png"_s); // Mismo nivel: por orden.
	COMPROBAR(elementos[1].ruta == u"C:/no/hay/nunca.png"_s && !elementos[1].activo);
	COMPROBAR(elementos[2].ruta == esta && p.buscar(presente)->contenido.dato == esta);
}

void probarHistorial()
{
	Proyecto p;
	Sesion s(p);
	Historial h(s);
	COMPROBAR(!h.puedeDeshacer() && !h.puedeRehacer() && h.nombreDeshacer().isEmpty());
	COMPROBAR(!h.deshacer().isEmpty() && !h.rehacer().isEmpty());

	// Ejecuta una acción y la anota.
	const auto hacer = [&](const QString &nombre, auto accion) {
		const Proyecto antes = p;
		accion();
		h.anotar(nombre, antes);
	};
	QUuid a, b;
	hacer(u"Agregar A"_s, [&] { a = p.agregar(entrada(u"A"_s)); });
	const Proyecto conA = p;
	hacer(u"Agregar B"_s, [&] { b = p.agregar(entrada(u"B"_s)); });
	const Proyecto conB = p;
	hacer(u"Nada"_s, [&] { p.renombrar(b, u"B"_s); });
	COMPROBAR(h.nombreDeshacer() == u"Agregar B"_s);

	int avisos = 0;
	s.alCambiar = [&avisos] { ++avisos; };
	COMPROBAR(h.deshacer().isEmpty() && p == conA && h.nombreRehacer() == u"Agregar B"_s &&
			  h.nombreDeshacer() == u"Agregar A"_s && avisos == 0);
	COMPROBAR(h.rehacer().isEmpty() && p == conB && !h.puedeRehacer() && h.nombreDeshacer() == u"Agregar B"_s);

	// El previo se vacía si su entrada deja de existir.
	s.ponerEnPrevio(b);
	avisos = 0;
	COMPROBAR(h.deshacer().isEmpty() && s.previo().isNull() && avisos == 1);

	// Una acción nueva borra lo rehacible.
	hacer(u"Renombrar"_s, [&] { p.renombrar(a, u"A2"_s); });
	COMPROBAR(!h.puedeRehacer() && !h.rehacer().isEmpty());

	// No se puede hacer desaparecer lo que está al aire.
	s.lanzar(a);
	s.ponerEnPrevio(a);
	COMPROBAR(h.deshacer().isEmpty() && p.buscar(a)->nombre == u"A"_s); // Sigue existiendo.
	COMPROBAR(s.alAire(YT) == a && s.alAire(SALA) == a && s.previo() == a);
	s.ponerNegro(YT, true);
	const Proyecto ahora = p;
	const QString motivo = h.deshacer(); // Quitaría A.
	COMPROBAR(motivo.contains(u"«A»"_s) && p == ahora && s.alAire(YT) == a && h.nombreDeshacer() == u"Agregar A"_s);
	s.vaciar(YT);
	COMPROBAR(h.deshacer().isEmpty() && p.entradas().isEmpty() && s.previo().isNull() && s.enNegro(YT));

	// Lo mismo al rehacer y con las salidas.
	QUuid patio, c;
	hacer(u"Agregar salida"_s, [&] { patio = p.agregarSalida(u"Patio"_s); });
	hacer(u"Agregar C"_s, [&] { c = p.agregar(entrada(u"C"_s)); });
	s.lanzar(c, {patio});
	COMPROBAR(!h.deshacer().isEmpty() && p.buscar(c));
	s.lanzar(c, {YT});
	s.vaciar(YT);
	COMPROBAR(h.nombreDeshacer() == u"Agregar C"_s && !h.deshacer().isEmpty());
	s.vaciar(patio);
	COMPROBAR(h.deshacer().isEmpty());
	s.ponerNegro(patio, true);
	COMPROBAR(h.deshacer().isEmpty() && !p.buscarSalida(patio) && !s.enNegro(patio)); // Vacía.
	COMPROBAR(h.rehacer().isEmpty() && p.buscarSalida(patio) && !s.enNegro(patio));
	const QUuid d = p.agregar(entrada(u"D"_s));
	s.lanzar(d, {patio});
	// Rehacer «Agregar C» haría desaparecer D, que no está en esa instantánea.
	COMPROBAR(h.rehacer().contains(u"«D»"_s) && p.buscar(d) && h.puedeRehacer());

	// Salida con algo al aire que desaparecería.
	Proyecto q;
	Sesion t(q);
	Historial k(t);
	const QUuid e = q.agregar(entrada(u"E"_s));
	const Proyecto sinSalida = q;
	const QUuid extra = q.agregarSalida(u"Atrio"_s);
	k.anotar(u"Salida"_s, sinSalida);
	t.lanzar(e, {extra});
	COMPROBAR(k.deshacer().contains(u"«Atrio»"_s) && q.buscarSalida(extra));

	// Como máximo 100.
	Proyecto r;
	Sesion u(r);
	Historial m(u);
	const QUuid x = r.agregar(entrada(u"0"_s));
	for (int i = 1; i <= 105; ++i) {
		const Proyecto antes = r;
		r.renombrar(x, QString::number(i));
		m.anotar(QString::number(i), antes);
	}
	int hechos = 0;
	while (m.puedeDeshacer() && m.deshacer().isEmpty())
		++hechos;
	COMPROBAR(hechos == 100 && r.buscar(x)->nombre == u"5"_s);
	while (m.puedeRehacer())
		m.rehacer();
	COMPROBAR(r.buscar(x)->nombre == u"105"_s);
}

} // namespace

void probarEdicion()
{
	probarAjustesYFiltros();
	probarArrastreEnComposicion();
	probarTipos();
	probarEdicionDeEntradas();
	probarArchivosQueFaltan();
	probarHistorial();
}
