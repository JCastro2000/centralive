#include "comun.h"

namespace {

void probarGuardadoYCopias()
{
	QTemporaryDir temporal;
	const QString carpeta = temporal.path() + u"/Culto año ñandú"_s;
	const QString ruta = carpeta + u"/mi bóveda.json"_s;
	COMPROBAR(QDir().mkpath(carpeta + u"/medios de vídeo"_s));
	const QString medio = carpeta + u"/medios de vídeo/canción.mp4"_s;
	escribir(medio, "x");

	Proyecto p = proyectoCompleto(medio);
	COMPROBAR(Almacen::guardar(p, ruta).correcto);
	COMPROBAR(copiasDe(carpeta).isEmpty());
	const auto carga = Almacen::cargar(ruta);
	COMPROBAR(carga.correcto && carga.copiaUsada.isEmpty() && carga.motivo.isEmpty());
	COMPROBAR(carga.proyecto == p);
	COMPROBAR(p.entradas().size() == 5 && carga.proyecto.salidas() == p.salidas());
	const QJsonObject cargados = carga.proyecto.entradas().last().contenido.ajustes;
	COMPROBAR(cargados == ajustesRaros());
	COMPROBAR(cargados[u"tope"_s].toInteger() == 9007199254740992);
	COMPROBAR(cargados[u"impar"_s].toInteger() == 9007199254740991);
	COMPROBAR(cargados[u"negativo"_s].toInteger() == -9007199254740991);
	const QByteArray datos = leer(ruta);
	// Guardar lo cargado da el mismo archivo.
	COMPROBAR(Almacen::guardar(carga.proyecto, carpeta + u"/igual.json"_s).correcto);
	COMPROBAR(leer(carpeta + u"/igual.json"_s) == datos);
	COMPROBAR(datos.contains("\"version\": 1") && datos.contains("Cámara"));
	COMPROBAR(datos.contains("\"datoRelativo\": \"medios de vídeo/canción.mp4\""));

	// Quince guardados seguidos: caen en el mismo segundo.
	const QUuid primera = p.entradas().first().id;
	for (int i = 1; i <= 15; ++i) {
		p.renombrar(primera, u"v%1"_s.arg(i));
		COMPROBAR(Almacen::guardar(p, ruta).correcto);
	}
	const QStringList copias = copiasDe(carpeta);
	COMPROBAR(copias.size() == 10);
	// Quedan las 10 más recientes: la anterior al guardado 15 es v14, la más vieja v5.
	COMPROBAR(leer(carpeta + u"/copias/"_s + copias.first()).contains("\"v5\""));
	COMPROBAR(leer(carpeta + u"/copias/"_s + copias.last()).contains("\"v14\""));

	// Dañado, truncado, vacío, con bytes nulos y con contenido no válido.
	const QByteArray bueno = leer(ruta);
	QByteArray conNulos = bueno;
	conNulos[conNulos.indexOf("v15")] = '\0';
	const QList<QByteArray> danados{"basura",
									bueno.left(bueno.size() / 2),
									QByteArray(),
									QByteArray(bueno.size(), '\0'),
									conNulos,
									bueno + QByteArray(8, '\0'),
									"[1,2]",
									"{\"version\": 1}",
									"{\"version\": \"1\", \"entradas\": []}",
									"{\"version\": 1, \"entradas\": []}",
									"{\"version\": 1, \"salidas\": 5, \"entradas\": []}",
									QByteArray(100000, '[')};
	for (const QByteArray &malo : danados) {
		escribir(ruta, malo);
		const auto r = Almacen::cargar(ruta);
		COMPROBAR(r.correcto && !r.motivo.isEmpty() && r.copiaUsada.endsWith(copias.last()));
		COMPROBAR(r.proyecto.entradas().value(0).nombre == u"v14"_s);
		COMPROBAR(leer(ruta) == malo); // Cargar no modifica nada.
	}

	// Guardar sobre un archivo dañado no lo mete en las copias.
	escribir(ruta, "basura");
	COMPROBAR(Almacen::guardar(p, ruta).correcto);
	COMPROBAR(copiasDe(carpeta) == copias);
	COMPROBAR(Almacen::cargar(ruta).proyecto == p);

	// Una copia dañada se salta y se usa la siguiente válida.
	escribir(carpeta + u"/copias/"_s + copias.last(), "basura");
	escribir(ruta, "basura");
	const auto salto = Almacen::cargar(ruta);
	COMPROBAR(salto.correcto && salto.proyecto.entradas().value(0).nombre == u"v13"_s);

	// Si el archivo falta, también se recurre a las copias.
	COMPROBAR(QFile::remove(ruta));
	const auto falta = Almacen::cargar(ruta);
	COMPROBAR(falta.correcto && !falta.copiaUsada.isEmpty() && !falta.motivo.isEmpty());

	// Versión más nueva: se rechaza y no se toca nada, ni al guardar.
	const QByteArray futuro = "{\"version\": 2, \"otraCosa\": true}";
	escribir(ruta, futuro);
	const QStringList antes = copiasDe(carpeta);
	const auto nueva = Almacen::cargar(ruta);
	COMPROBAR(!nueva.correcto && !nueva.motivo.isEmpty() && nueva.proyecto.entradas().isEmpty());
	const auto guardado = Almacen::guardar(p, ruta);
	COMPROBAR(!guardado.correcto && !guardado.motivo.isEmpty());
	COMPROBAR(leer(ruta) == futuro && copiasDe(carpeta) == antes);

	// Las copias de otro proyecto de la misma carpeta no se mezclan.
	const QString otro = carpeta + u"/otro.json"_s;
	escribir(otro, "basura");
	const auto sinCopias = Almacen::cargar(otro);
	COMPROBAR(!sinCopias.correcto && !sinCopias.motivo.isEmpty());
	COMPROBAR(!Almacen::cargar(carpeta + u"/no existe.json"_s).correcto);
}

void probarValidacion()
{
	QTemporaryDir temporal;
	const QString ruta = temporal.path() + u"/validación.json"_s;
	COMPROBAR(Almacen::guardar(proyectoCompleto(u"C:/no/existe.mp4"_s), ruta).correcto);
	const QJsonObject bueno = QJsonDocument::fromJson(leer(ruta)).object();

	// Escribe una variante del proyecto y comprueba que se rechaza.
	const auto rechaza = [&](auto alterar) {
		QJsonArray entradas = bueno[u"entradas"_s].toArray();
		alterar(entradas);
		QJsonObject raiz = bueno;
		raiz[u"entradas"_s] = entradas;
		escribir(ruta, QJsonDocument(raiz).toJson());
		const auto r = Almacen::cargar(ruta);
		return !r.correcto && !r.motivo.isEmpty();
	};
	const auto cambiar = [](QJsonArray &entradas, int i, const QString &clave, QJsonValue valor) {
		QJsonObject e = entradas[i].toObject();
		e[clave] = valor;
		entradas[i] = e;
	};
	const auto cambiarPieza = [](QJsonArray &entradas, const QString &clave, QJsonValue valor) {
		QJsonObject e = entradas[3].toObject();
		QJsonArray piezas = e[u"piezas"_s].toArray();
		QJsonObject pieza = piezas[0].toObject();
		pieza[clave] = valor;
		piezas[0] = pieza;
		e[u"piezas"_s] = piezas;
		entradas[3] = e;
	};

	COMPROBAR(!rechaza([](QJsonArray &) {}));
	COMPROBAR(rechaza([&](QJsonArray &e) { cambiar(e, 1, u"id"_s, e[0].toObject()[u"id"_s]); }));
	COMPROBAR(rechaza([&](QJsonArray &e) { cambiarPieza(e, u"id"_s, e[0].toObject()[u"id"_s]); }));
	COMPROBAR(rechaza([&](QJsonArray &e) { cambiar(e, 0, u"id"_s, u"no es un id"_s); }));
	COMPROBAR(rechaza([&](QJsonArray &e) { cambiar(e, 0, u"tipo"_s, u"holograma"_s); }));
	COMPROBAR(rechaza([&](QJsonArray &e) { cambiar(e, 0, u"destino"_s, u"luna"_s); }));
	COMPROBAR(rechaza([&](QJsonArray &e) { cambiar(e, 0, u"audio"_s, u"sí"_s); }));
	COMPROBAR(rechaza([&](QJsonArray &e) { cambiar(e, 0, u"piezas"_s, e[3].toObject()[u"piezas"_s]); }));
	COMPROBAR(rechaza([&](QJsonArray &e) { cambiarPieza(e, u"tipo"_s, u"composicion"_s); }));
	COMPROBAR(rechaza([&](QJsonArray &e) { cambiarPieza(e, u"ancho"_s, u"mucho"_s); }));
	COMPROBAR(rechaza([](QJsonArray &e) { e.append(5); }));

	// Destino.
	const QString idNada = QUuid::createUuid().toString(QUuid::WithoutBraces);
	for (const QJsonValue &malo : {QJsonValue(u"ambas"_s), QJsonValue(), QJsonValue(QJsonArray{}),
								   QJsonValue(QJsonArray{idNada}), QJsonValue(QJsonArray{5}),
								   QJsonValue(QJsonArray{bueno[u"salidas"_s][0][u"id"_s], idNada})})
		COMPROBAR(rechaza([&](QJsonArray &e) { cambiar(e, 0, u"destino"_s, malo); }));

	// Ajustes, filtros y recorte. La entrada 4 tiene de todo.
	const QJsonArray filtros = bueno[u"entradas"_s][4][u"filtros"_s].toArray();
	const auto conFiltro = [&](const QString &clave, QJsonValue valor) {
		QJsonArray malos = filtros;
		QJsonObject filtro = malos[0].toObject();
		filtro[clave] = valor;
		malos[0] = filtro;
		return rechaza([&](QJsonArray &e) { cambiar(e, 4, u"filtros"_s, malos); });
	};
	COMPROBAR(!conFiltro(u"nombre"_s, u"otro"_s));
	COMPROBAR(conFiltro(u"id"_s, u"no"_s));
	COMPROBAR(conFiltro(u"id"_s, filtros[1][u"id"_s]));
	COMPROBAR(conFiltro(u"id"_s, bueno[u"entradas"_s][0][u"id"_s]));
	COMPROBAR(conFiltro(u"id"_s, bueno[u"entradas"_s][4][u"piezas"_s][0][u"filtros"_s][0][u"id"_s]));
	COMPROBAR(conFiltro(u"nombre"_s, 5));
	COMPROBAR(conFiltro(u"tipo"_s, QJsonValue()));
	COMPROBAR(conFiltro(u"activo"_s, 1));
	COMPROBAR(conFiltro(u"ajustes"_s, QJsonArray{}));
	COMPROBAR(rechaza([&](QJsonArray &e) { cambiar(e, 0, u"filtros"_s, QJsonObject{}); }));
	COMPROBAR(rechaza([&](QJsonArray &e) { cambiar(e, 0, u"filtros"_s, QJsonArray{5}); }));
	COMPROBAR(rechaza([&](QJsonArray &e) { cambiar(e, 0, u"ajustes"_s, u"x"_s); }));
	COMPROBAR(rechaza([&](QJsonArray &e) { cambiarPieza(e, u"ajustes"_s, QJsonValue()); }));
	COMPROBAR(rechaza([&](QJsonArray &e) { cambiarPieza(e, u"filtros"_s, 3); }));
	for (const QString &clave : {u"x"_s, u"y"_s, u"ancho"_s, u"alto"_s}) {
		COMPROBAR(!rechaza([&](QJsonArray &e) { cambiarPieza(e, clave, -7); }));
		for (const QJsonValue &malo : {QJsonValue(1.5), QJsonValue(1e12), QJsonValue(u"1"_s), QJsonValue()})
			COMPROBAR(rechaza([&](QJsonArray &e) { cambiarPieza(e, clave, malo); }));
	}
	const QJsonObject recorte{{u"izquierda"_s, 0}, {u"arriba"_s, 0}, {u"derecha"_s, 0}, {u"abajo"_s, 0}};
	COMPROBAR(!rechaza([&](QJsonArray &e) { cambiarPieza(e, u"recorte"_s, recorte); }));
	COMPROBAR(rechaza([&](QJsonArray &e) { cambiarPieza(e, u"recorte"_s, QJsonValue()); }));
	for (const QString &lado : recorte.keys()) {
		for (const QJsonValue &malo : {QJsonValue(-1), QJsonValue(1.5), QJsonValue(u"1"_s),
									   QJsonValue(qint64(3000000000)), QJsonValue()}) {
			QJsonObject otro = recorte;
			otro[lado] = malo;
			COMPROBAR(rechaza([&](QJsonArray &e) { cambiarPieza(e, u"recorte"_s, otro); }));
		}
	}

	// Lista de salidas.
	const auto rechazaSalidas = [&](auto alterar) {
		QJsonArray salidas = bueno[u"salidas"_s].toArray();
		alterar(salidas);
		QJsonObject raiz = bueno;
		raiz[u"salidas"_s] = salidas;
		escribir(ruta, QJsonDocument(raiz).toJson());
		const auto r = Almacen::cargar(ruta);
		return !r.correcto && !r.motivo.isEmpty();
	};
	COMPROBAR(!rechazaSalidas([](QJsonArray &) {}));
	COMPROBAR(rechazaSalidas([](QJsonArray &s) { s = {}; }));
	COMPROBAR(rechazaSalidas([](QJsonArray &s) { s.removeAt(0); }));
	COMPROBAR(rechazaSalidas([](QJsonArray &s) { s.removeAt(1); }));
	COMPROBAR(rechazaSalidas([](QJsonArray &s) { s.removeAt(2); })); // La usa una entrada.
	COMPROBAR(!rechazaSalidas([](QJsonArray &s) { s.removeAt(3); })); // No la usa ninguna.
	COMPROBAR(rechazaSalidas([](QJsonArray &s) { s.append(s[3]); }));
	COMPROBAR(rechazaSalidas([](QJsonArray &s) { s.append(s[0]); }));
	COMPROBAR(rechazaSalidas([](QJsonArray &s) { s.append(5); }));
	for (const int i : {0, 3}) {
		for (const auto &[clave, valor] : {std::pair{u"id"_s, QJsonValue(u"no"_s)},
										   std::pair{u"nombre"_s, QJsonValue(5)}}) {
			COMPROBAR(rechazaSalidas([&](QJsonArray &s) {
				QJsonObject salida = s[i].toObject();
				salida[clave] = valor;
				s[i] = salida;
			}));
		}
	}
}

void probarRutasRelativas()
{
	QTemporaryDir temporal;
	const QString antes = temporal.path() + u"/antes"_s;
	const QString despues = temporal.path() + u"/después de mover"_s;
	COMPROBAR(QDir().mkpath(antes + u"/fotos"_s));
	const QString foto = antes + u"/fotos/niña.png"_s;
	escribir(foto, "x");

	Proyecto p;
	const QUuid id = p.agregarArchivo(foto).id;
	const QUuid comp = p.agregar(entrada(u"c"_s, TipoContenido::Composicion));
	p.agregarPiezaDesdeBoveda(comp, id);
	COMPROBAR(Almacen::guardar(p, antes + u"/p.json"_s).correcto);
	COMPROBAR(QDir().rename(antes, despues));

	const QString movida = despues + u"/fotos/niña.png"_s;
	const auto r = Almacen::cargar(despues + u"/p.json"_s);
	COMPROBAR(r.correcto);
	COMPROBAR(r.proyecto.buscar(id)->contenido.dato == movida);
	COMPROBAR(r.proyecto.buscar(comp)->piezas[0].contenido.dato == movida);

	// Desde una copia, la ruta relativa sigue partiendo de la carpeta del proyecto.
	COMPROBAR(Almacen::guardar(p, despues + u"/p.json"_s).correcto);
	escribir(despues + u"/p.json"_s, "basura");
	const auto copia = Almacen::cargar(despues + u"/p.json"_s);
	COMPROBAR(copia.correcto && copia.proyecto.buscar(id)->contenido.dato == movida);

	// Si la absoluta existe, manda; si no existe ninguna, se conserva la absoluta.
	COMPROBAR(Almacen::guardar(p, despues + u"/q.json"_s).correcto);
	COMPROBAR(QDir().mkpath(antes + u"/fotos"_s));
	escribir(foto, "x");
	COMPROBAR(Almacen::cargar(despues + u"/q.json"_s).proyecto.buscar(id)->contenido.dato == foto);
	COMPROBAR(QFile::remove(foto) && QFile::remove(movida));
	COMPROBAR(Almacen::cargar(despues + u"/q.json"_s).proyecto.buscar(id)->contenido.dato == foto);
}

void probarRutasSinMedio()
{
	QTemporaryDir temporal;
	const QString antes = temporal.path() + u"/antes"_s;
	const QString otra = temporal.path() + u"/otra/más honda"_s;
	COMPROBAR(QDir().mkpath(antes + u"/fotos"_s) && QDir().mkpath(otra));
	const QString foto = antes + u"/fotos/a.png"_s;
	const QString cancion = antes + u"/fotos/b.mp3"_s;

	Proyecto p;
	const QUuid id = p.agregar(entrada(u"a"_s, TipoContenido::Imagen, foto));
	Entrada lista = entrada(u"l"_s, TipoContenido::Lista);
	lista.contenido.elementos = {{cancion}};
	const QUuid idLista = p.agregar(lista);
	COMPROBAR(Almacen::guardar(p, antes + u"/p.json"_s).correcto);

	// Sin los medios, guardar en otra carpeta conserva la relativa original.
	const auto primera = Almacen::cargar(antes + u"/p.json"_s);
	COMPROBAR(primera.correcto);
	COMPROBAR(Almacen::guardar(primera.proyecto, otra + u"/p.json"_s).correcto);
	const QByteArray datos = leer(otra + u"/p.json"_s);
	COMPROBAR(datos.contains("\"datoRelativo\": \"fotos/a.png\""));
	COMPROBAR(datos.contains("\"rutaRelativa\": \"fotos/b.mp3\""));

	// Y sigue sirviendo cuando los medios aparecen junto al proyecto, incluso tras otra vuelta.
	const auto segunda = Almacen::cargar(otra + u"/p.json"_s);
	COMPROBAR(Almacen::guardar(segunda.proyecto, otra + u"/q.json"_s).correcto);
	COMPROBAR(QDir().mkpath(otra + u"/fotos"_s));
	escribir(otra + u"/fotos/a.png"_s, "x");
	escribir(otra + u"/fotos/b.mp3"_s, "x");
	const auto tercera = Almacen::cargar(otra + u"/q.json"_s);
	COMPROBAR(tercera.proyecto.buscar(id)->contenido.dato == otra + u"/fotos/a.png"_s);
	COMPROBAR(tercera.proyecto.buscar(idLista)->contenido.elementos[0].ruta == otra + u"/fotos/b.mp3"_s);

	// Si se cambia el archivo, la relativa vieja ya no se usa.
	Proyecto cambiado = segunda.proyecto;
	COMPROBAR(cambiado.reemplazar(id, antes + u"/nueva.png"_s).isEmpty());
	COMPROBAR(Almacen::guardar(cambiado, antes + u"/r.json"_s).correcto);
	COMPROBAR(leer(antes + u"/r.json"_s).contains("\"datoRelativo\": \"nueva.png\""));
	COMPROBAR(!leer(antes + u"/r.json"_s).contains("fotos/a.png"));
}

void probarLlevar()
{
	QTemporaryDir temporal;
	const QString base = temporal.path();
	for (const QString &carpeta : {u"/uno"_s, u"/dos"_s, u"/memoria"_s})
		COMPROBAR(QDir().mkpath(base + carpeta));
	// Dos archivos distintos que se llaman igual, y uno que no está.
	escribir(base + u"/uno/foto.png"_s, "primera");
	escribir(base + u"/dos/foto.png"_s, "segunda");
	Proyecto p;
	Entrada fotos = nuevaEntrada(TipoContenido::Fotos, u"Fotos"_s);
	fotos.contenido.elementos = {{base + u"/uno/foto.png"_s, true}, {base + u"/dos/foto.png"_s, false}};
	p.agregar(fotos);
	p.agregar(nuevaEntrada(TipoContenido::Imagen, u"Repetida"_s, base + u"/uno/foto.png"_s));
	p.agregar(nuevaEntrada(TipoContenido::Video, u"Perdido"_s, base + u"/no está.mp4"_s));

	// Sin espacio no se crea nada.
	const auto sin = Almacen::llevar(p, base + u"/memoria"_s, u"Culto"_s, 1024);
	COMPROBAR(!sin.correcto && sin.motivo.contains(u"espacio"_s));
	COMPROBAR(QDir(base + u"/memoria"_s).isEmpty());

	const auto r = Almacen::llevar(p, base + u"/memoria"_s, u"Culto"_s, 1 << 30);
	COMPROBAR(r.correcto && r.copiados == 2 && r.faltan == QStringList{base + u"/no está.mp4"_s});
	COMPROBAR(leer(base + u"/memoria/Culto/medios/foto.png"_s) == "primera");
	COMPROBAR(leer(base + u"/memoria/Culto/medios/foto (2).png"_s) == "segunda");
	// Otra vez: en una carpeta aparte, sin pisar la anterior.
	escribir(base + u"/memoria/Culto/medios/foto.png"_s, "cambiada allí");
	const auto otra = Almacen::llevar(p, base + u"/memoria"_s, u"Culto"_s, 1 << 30);
	COMPROBAR(otra.correcto && otra.archivo.endsWith(u"Culto (2)/Culto.json"_s));
	COMPROBAR(leer(base + u"/memoria/Culto/medios/foto.png"_s) == "cambiada allí");

	// Movida y sin los originales, todo apunta a la copia.
	COMPROBAR(QDir().rename(base + u"/memoria/Culto (2)"_s, base + u"/movida"_s));
	COMPROBAR(QDir(base + u"/uno"_s).removeRecursively() && QDir(base + u"/dos"_s).removeRecursively());
	const auto carga = Almacen::cargar(base + u"/movida/Culto.json"_s);
	COMPROBAR(carga.correcto && carga.proyecto.entradas().size() == 3);
	const QList<Elemento> elementos = carga.proyecto.entradas().first().contenido.elementos;
	COMPROBAR(elementos.size() == 2 && leer(elementos.value(0).ruta) == "primera" &&
			  leer(elementos.value(1).ruta) == "segunda" && !elementos.value(1).activo);
}

// Máscaras, tablas de color y otros archivos dentro de «ajustes»: al mover la carpeta y al llevar.
void probarRutasDeAjustes()
{
	QTemporaryDir temporal;
	const QString base = temporal.path();
	const QString culto = base + u"/culto"_s;
	for (const QString &carpeta : {culto, base + u"/memoria"_s})
		COMPROBAR(QDir().mkpath(carpeta));
	const QString mascara = culto + u"/mascara.png"_s, lut = culto + u"/color.cube"_s;
	escribir(mascara, "máscara");
	escribir(lut, "tabla");
	Proyecto p;
	Entrada e = nuevaEntrada(TipoContenido::Color, u"c"_s, u"#000000"_s);
	e.contenido.filtros = {{QUuid::createUuid(), u"m"_s, u"mask"_s, true, {{u"image_path"_s, mascara}, {u"otra"_s, u"/no es archivo"_s}}}};
	e.contenido.ajustes = {{u"dentro"_s, QJsonObject{{u"lista"_s, QJsonArray{lut, 3}}}}};
	COMPROBAR(!p.agregar(e).isNull());
	const auto rutaDe = [](const Proyecto &q) {
		const Contenido &c = q.entradas().first().contenido;
		return std::pair(c.filtros.first().ajustes[u"image_path"_s].toString(),
						 c.ajustes[u"dentro"_s][u"lista"_s][0].toString());
	};

	// El proyecto de siempre, movido con su carpeta.
	COMPROBAR(Almacen::guardar(p, culto + u"/p.json"_s).correcto);
	const auto llevado = Almacen::llevar(p, base + u"/memoria"_s, u"Culto"_s, 1 << 30);
	COMPROBAR(llevado.correcto && llevado.copiados == 2 && llevado.faltan.isEmpty());
	COMPROBAR(QDir().rename(culto, base + u"/movido"_s));
	const auto carga = Almacen::cargar(base + u"/movido/p.json"_s);
	COMPROBAR(carga.correcto);
	COMPROBAR(leer(rutaDe(carga.proyecto).first) == "máscara" && leer(rutaDe(carga.proyecto).second) == "tabla");
	COMPROBAR(carga.proyecto.entradas().first().contenido.filtros.first().ajustes[u"otra"_s] == u"/no es archivo"_s);

	// Y la copia para otro PC, también movida y sin los originales.
	COMPROBAR(QDir(base + u"/movido"_s).removeRecursively());
	COMPROBAR(QDir().rename(base + u"/memoria/Culto"_s, base + u"/alla"_s));
	const auto otra = Almacen::cargar(base + u"/alla/Culto.json"_s);
	COMPROBAR(otra.correcto);
	COMPROBAR(leer(rutaDe(otra.proyecto).first) == "máscara" && leer(rutaDe(otra.proyecto).second) == "tabla");

	// Cancelar borra solo lo que creó.
	escribir(base + u"/memoria/de antes.txt"_s, "x");
	const auto cortada = Almacen::llevar(otra.proyecto, base + u"/memoria"_s, u"Culto"_s, 1 << 30, [] { return false; });
	COMPROBAR(!cortada.correcto && cortada.cancelado);
	COMPROBAR(QDir(base + u"/memoria"_s).entryList(QDir::AllEntries | QDir::NoDotAndDotDot) ==
			  QStringList{u"de antes.txt"_s});
}

void probarGuardadoDeLoNuevo()
{
	QTemporaryDir temporal;
	const QString ruta = temporal.path() + u"/nuevo.json"_s;

	// Todos los tipos de ida y vuelta.
	Proyecto p;
	for (int i = 0; i <= static_cast<int>(TipoContenido::EntradaAudio); ++i) {
		const auto tipo = static_cast<TipoContenido>(i);
		Entrada e = nuevaEntrada(tipo, u"e%1"_s.arg(i), u"dato %1"_s.arg(i));
		if (tieneElementos(tipo))
			e.contenido.elementos = {{u"C:/no/uno.mp4"_s, false}, {u"C:/no/dos.mp4"_s, true}};
		COMPROBAR(!p.agregar(e).isNull());
	}
	// Todas las opciones de reproducción; la siguiente puede estar más abajo.
	const QUuid ultima = p.entradas().last().id;
	for (int i = 0; i < 5; ++i) {
		Entrada e = *p.buscar(p.entradas()[i].id);
		e.reproduccion = {static_cast<AlTerminar>(i % 4), ultima, i % 2 == 0, i % 2 != 0};
		e.contenido.inicioMs = i;
		e.contenido.finMs = i * 100;
		e.contenido.repetir = i % 2 != 0;
		e.contenido.volumen = i / 4.0;
		e.contenido.retrasoAudioMs = i * 1250;
		COMPROBAR(p.actualizar(e));
	}
	COMPROBAR(Almacen::guardar(p, ruta).correcto);
	const auto carga = Almacen::cargar(ruta);
	COMPROBAR(carga.correcto && carga.copiaUsada.isEmpty());
	COMPROBAR(carga.proyecto.entradas() == p.entradas());

	const QJsonObject bueno = QJsonDocument::fromJson(leer(ruta)).object();
	QDir(temporal.path() + u"/copias"_s).removeRecursively();
	const auto rechaza = [&](int i, const QString &clave, const QJsonValue &valor) {
		QJsonArray entradas = bueno[u"entradas"_s].toArray();
		QJsonObject e = entradas[i].toObject();
		e[clave] = valor;
		entradas[i] = e;
		QJsonObject raiz = bueno;
		raiz[u"entradas"_s] = entradas;
		escribir(ruta, QJsonDocument(raiz).toJson());
		return !Almacen::cargar(ruta).correcto;
	};
	const auto malos = [&](const QString &clave, const QList<QJsonValue> &valores) {
		for (const QJsonValue &valor : valores)
			COMPROBAR(rechaza(1, clave, valor));
	};
	COMPROBAR(!rechaza(1, u"volumen"_s, 0.5));
	malos(u"volumen"_s, {-0.1, 1.1, u"1"_s, QJsonValue()});
	malos(u"retrasoAudioMs"_s, {-1, 5001, 1.5, QJsonValue()});
	malos(u"alTerminar"_s, {u"saltar"_s, u"repetir"_s, 1, QJsonValue()});
	malos(u"entradaSiguiente"_s, {u"no"_s, 1, QJsonValue()});
	malos(u"empezarAlLanzar"_s, {1, QJsonValue()});
	malos(u"rebobinarAlSalir"_s, {1, QJsonValue()});
	malos(u"inicioMs"_s, {-1, 1.5, QJsonValue()});
	malos(u"finMs"_s, {1, -5, QJsonValue()}); // La entrada 1 empieza en 1.
	malos(u"elementos"_s, {QJsonValue(), QJsonObject{}});
	malos(u"audio"_s, {1, QJsonValue()});
	malos(u"repetir"_s, {1, QJsonValue()});

	// La entrada de fotos.
	const int fotos = static_cast<int>(TipoContenido::Fotos);
	const auto elementos = [](const QJsonValue &uno) { return QJsonValue(QJsonArray{uno}); };
	COMPROBAR(!rechaza(fotos, u"elementos"_s, elementos(QJsonObject{{u"ruta"_s, u"a"_s}, {u"activo"_s, true}})));
	for (const QJsonValue &malo :
		 {QJsonValue(5), QJsonValue(QJsonObject{{u"ruta"_s, u"a"_s}}),
		  QJsonValue(QJsonObject{{u"ruta"_s, 1}, {u"activo"_s, true}}),
		  QJsonValue(QJsonObject{{u"ruta"_s, u""_s}, {u"activo"_s, true}})})
		COMPROBAR(rechaza(fotos, u"elementos"_s, elementos(malo)));
	// Solo las fotos y las listas llevan elementos.
	COMPROBAR(rechaza(1, u"elementos"_s, elementos(QJsonObject{{u"ruta"_s, u"a"_s}, {u"activo"_s, true}})));
}

} // namespace

void probarGuardado()
{
	probarLlevar();
	probarRutasDeAjustes();
	probarGuardadoYCopias();
	probarValidacion();
	probarRutasRelativas();
	probarRutasSinMedio();
	probarGuardadoDeLoNuevo();
}
