#include "comun.h"
#include "tipos.h"
#include "lienzo.h"

namespace {

constexpr QRect todo(0, 0, 1920, 1080);

void probarCajas()
{
	COMPROBAR(trasRecorte({320, 180}, {10, 20, 30, 40}) == QSize(280, 120));
	COMPROBAR(trasRecorte({320, 180}, {200, 200, 200, 200}) == QSize(1, 1));
	// Entero y sin deformar dentro de su rectángulo, salvo que se estire.
	COMPROBAR(cajaVisible({100, 100, 800, 800}, {1600, 900}, false) == QRect(100, 275, 800, 450));
	COMPROBAR(cajaVisible({100, 100, 800, 800}, {1600, 900}, true) == QRect(100, 100, 800, 800));
	COMPROBAR(cajaVisible({100, 100, 800, 800}, {}, false) == QRect(100, 100, 800, 800));
	COMPROBAR(cubrir({1000, 1000}) == QRect(0, -420, 1920, 1920));
	COMPROBAR(cubrir({3840, 1080}) == QRect(-960, 0, 3840, 1080));
	COMPROBAR(cubrir({}) == todo);

	const QRect c(100, 100, 400, 200);
	COMPROBAR(contiene(c, 0, {101, 101}) && !contiene(c, 0, {99, 150}));
	// Girada un cuarto ocupa de 200 a 400 en horizontal y de 0 a 400 en vertical.
	COMPROBAR(contiene(c, 90, {300, 10}) && !contiene(c, 90, {120, 150}));
	COMPROBAR(envolvente(c, 90) == QRect(200, 0, 200, 400));
	COMPROBAR(envolvente(c, 180) == c);
	COMPROBAR(envolvente({0, 0, 100, 100}, 45).width() == 141);
	const QPointF ida = aLienzo(c, 90, {200, 0});
	COMPROBAR(std::abs(ida.x() - 300) < 0.01 && std::abs(ida.y() - 400) < 0.01);
	const QPointF vuelta = aLocal(c, 90, ida);
	COMPROBAR(std::abs(vuelta.x() - 200) < 0.01 && std::abs(vuelta.y()) < 0.01);
}

void probarEscalar()
{
	const QRect c(100, 100, 400, 200);
	// Esquina: manda lo que más crece y la esquina de enfrente no se mueve.
	COMPROBAR(escalar(c, 0, Derecho | Inferior, {200, 10}, false) == QRect(100, 100, 600, 300));
	COMPROBAR(escalar(c, 0, Izquierdo | Superior, {-200, -10}, false) == QRect(-100, 0, 600, 300));
	COMPROBAR(escalar(c, 0, Derecho | Inferior, {200, 10}, true) == QRect(100, 100, 600, 210));
	// Un lado, proporcional: crece también el otro eje, centrado.
	COMPROBAR(escalar(c, 0, Derecho, {100, 0}, false) == QRect(100, 75, 500, 250));
	COMPROBAR(escalar(c, 0, Derecho, {100, 0}, true) == QRect(100, 100, 500, 200));
	COMPROBAR(escalar(c, 0, Superior, {0, -50}, true) == QRect(100, 50, 400, 250));
	// No se invierte ni desaparece.
	COMPROBAR(escalar(c, 0, Derecho, {-900, 0}, true).width() == ladoMinimo);
	const QRect minima = escalar(c, 0, Derecho | Inferior, {-900, -900}, false);
	COMPROBAR(minima.height() == ladoMinimo && minima.width() == 2 * ladoMinimo);
	// Girada 90, el asa derecha mira hacia abajo y el lado izquierdo (arriba) no se mueve.
	const QRect girada = escalar(c, 90, Derecho, {0, 100}, true);
	COMPROBAR(girada.size() == QSize(500, 200) && envolvente(girada, 90).top() == envolvente(c, 90).top());
}

void probarRecortar()
{
	// Una fuente de 320x180 vista a 640x360: dos píxeles de lienzo por uno suyo.
	const QRect c(100, 100, 640, 360);
	Recortado r = recortar(c, {}, {320, 180}, 0, false, false, Izquierdo, {100, 0});
	COMPROBAR(r.recorte == QMargins(50, 0, 0, 0) && r.caja == QRect(200, 100, 540, 360));
	r = recortar(c, {}, {320, 180}, 0, false, false, Derecho | Inferior, {-100, -60});
	COMPROBAR(r.recorte == QMargins(0, 0, 50, 30) && r.caja == QRect(100, 100, 540, 300));
	// Hacia fuera solo se destapa lo que estaba recortado.
	r = recortar(c, {}, {320, 180}, 0, false, false, Derecho, {300, 0});
	COMPROBAR(r.recorte == QMargins() && r.caja == c);
	r = recortar({200, 100, 540, 360}, {50, 0, 0, 0}, {320, 180}, 0, false, false, Izquierdo, {-500, 0});
	COMPROBAR(r.recorte == QMargins() && r.caja == c);
	// Con volteo, lo que se ve a la izquierda es la derecha de la fuente.
	r = recortar(c, {}, {320, 180}, 0, true, false, Izquierdo, {100, 0});
	COMPROBAR(r.recorte == QMargins(0, 0, 50, 0) && r.caja == QRect(200, 100, 540, 360));
	r = recortar(c, {}, {320, 180}, 0, false, true, Superior, {0, 60});
	COMPROBAR(r.recorte == QMargins(0, 0, 0, 30) && r.caja == QRect(100, 160, 640, 300));
	// Nunca se recorta todo.
	r = recortar(c, {}, {320, 180}, 0, false, false, Izquierdo, {5000, 0});
	COMPROBAR(r.caja.width() == ladoMinimo && r.recorte.left() == 312);
	r = recortar(c, {}, {320, 180}, 90, false, false, Izquierdo, {0, 100});
	COMPROBAR(r.recorte == QMargins(50, 0, 0, 0) && r.caja.size() == QSize(540, 360) &&
			  r.caja.center().y() == c.center().y() + 50);
}

void probarImanes()
{
	const Guias g = guiasDe({{100, 100, 200, 100}});
	COMPROBAR(g.verticales == QList<int>({0, 960, 1920, 100, 200, 300}));
	COMPROBAR(g.horizontales == QList<int>({0, 540, 1080, 100, 150, 200}));
	Iman i = imanar({955, 500, 400, 300}, g, 10);
	COMPROBAR(i.correccion == QPoint(5, 0) && i.pegadas.verticales == QList<int>{960} &&
			  i.pegadas.horizontales.isEmpty());
	// Se pega por el centro y por el borde derecho.
	COMPROBAR(imanar({757, 700, 400, 300}, g, 10).correccion == QPoint(3, 0));
	COMPROBAR(imanar({1513, 776, 400, 300}, g, 10).correccion == QPoint(7, 4));
	COMPROBAR(imanar({955, 500, 400, 300}, g, 0).correccion == QPoint());
	COMPROBAR(imanar({955, 500, 400, 300}, Guias(), 10).correccion == QPoint());
	Guias pegadas;
	const QPointF d = imanarAsa({100, 600, 200, 100}, Derecho, {654, 33}, g, 10, &pegadas);
	COMPROBAR(d == QPointF(660, 33) && pegadas.verticales == QList<int>{960});
}

void probarGuardadoDePiezas()
{
	QTemporaryDir temporal;
	const QString ruta = temporal.path() + u"/p.json"_s;
	Proyecto p;
	const QUuid c = p.agregar(entrada(u"c"_s, TipoContenido::Composicion));
	Pieza pieza{{}, u"x"_s, {TipoContenido::Color, u"#ff0000"_s}};
	pieza.giro = 270;
	pieza.volteoHorizontal = pieza.bloqueada = pieza.estirar = true;
	COMPROBAR(!p.agregarPieza(c, pieza).isNull());
	Pieza otra{{}, u"y"_s, {TipoContenido::Color, u"#ff0000"_s}};
	otra.volteoVertical = true;
	COMPROBAR(!p.agregarPieza(c, otra).isNull());
	pieza.giro = 360;
	COMPROBAR(p.agregarPieza(c, pieza).isNull());
	pieza.giro = -1;
	COMPROBAR(p.agregarPieza(c, pieza).isNull());

	COMPROBAR(Almacen::guardar(p, ruta).correcto);
	auto carga = Almacen::cargar(ruta);
	COMPROBAR(carga.correcto && carga.proyecto == p);

	// Un proyecto de antes no tenía estos datos: abre con las piezas derechas.
	QFile f(ruta);
	COMPROBAR(f.open(QIODevice::ReadOnly));
	const QByteArray actual = f.readAll();
	f.close();
	const auto conPiezas = [&](const std::function<void(QJsonObject &)> &cambiar) {
		QJsonObject raiz = QJsonDocument::fromJson(actual).object();
		QJsonArray entradas = raiz[u"entradas"_s].toArray();
		QJsonObject entrada = entradas[0].toObject();
		QJsonArray piezas = entrada[u"piezas"_s].toArray();
		for (int i = 0; i < piezas.size(); ++i) {
			QJsonObject o = piezas[i].toObject();
			cambiar(o);
			piezas[i] = o;
		}
		entrada[u"piezas"_s] = piezas;
		entradas[0] = entrada;
		raiz[u"entradas"_s] = entradas;
		const QString otraRuta = temporal.path() + u"/viejo.json"_s;
		QFile::remove(otraRuta);
		QFile nuevo(otraRuta);
		COMPROBAR(nuevo.open(QIODevice::WriteOnly));
		nuevo.write(QJsonDocument(raiz).toJson());
		nuevo.close();
		return Almacen::cargar(otraRuta);
	};
	carga = conPiezas([](QJsonObject &o) {
		for (const char *clave : {"giro", "volteoHorizontal", "volteoVertical", "bloqueada", "estirar"})
			o.remove(QLatin1StringView(clave));
	});
	COMPROBAR(carga.correcto && carga.copiaUsada.isEmpty());
	const Entrada *vieja = carga.proyecto.buscar(c);
	COMPROBAR(vieja && vieja->piezas.size() == 2);
	if (vieja)
		for (const Pieza &v : vieja->piezas)
			COMPROBAR(v.giro == 0 && !v.volteoHorizontal && !v.volteoVertical && !v.bloqueada && !v.estirar);
	// Pero si están mal, el archivo está dañado.
	COMPROBAR(!conPiezas([](QJsonObject &o) { o[u"giro"_s] = u"mucho"_s; }).correcto);
	COMPROBAR(!conPiezas([](QJsonObject &o) { o[u"bloqueada"_s] = 1; }).correcto);
}

} // namespace

void probarLienzo()
{
	const Direccion camara = separarDireccion(u"rtsp://admin:Cl%40ve@10.0.0.2:554/uno?canal=1"_s);
	COMPROBAR(camara.limpia == u"rtsp://10.0.0.2:554/uno?canal=1"_s && camara.usuario == u"admin"_s &&
			  camara.clave == u"Cl@ve"_s);
	COMPROBAR(conCredenciales(camara) == u"rtsp://admin:Cl%40ve@10.0.0.2:554/uno?canal=1"_s);
	const QString conFrase = u"srt://10.0.0.3:9000?passphrase=secreta123&latency=200"_s;
	const Direccion srt = separarDireccion(conFrase);
	COMPROBAR(srt.limpia == u"srt://10.0.0.3:9000?passphrase=***&latency=200"_s && srt.clave.isEmpty());
	COMPROBAR(conCredenciales(srt) == conFrase);
	COMPROBAR(conCredenciales({u"srt://10.0.0.3:9000"_s, {}, u"a b&c"_s, {}}) ==
			  u"srt://10.0.0.3:9000?passphrase=a%20b%26c"_s);
	// Todos a la vez, con mayúsculas y caracteres especiales: vuelve igual.
	const QString todos = u"rtsp://op:p%40s%3As%2F@10.0.0.5:554/user=admin&Password=a!b$c/s?Token=ab%2Fc+d/e==&pass=1"
						  u"&PWD=ñ#x&key=k;y&auth=Basic%20Zm9v&SECRET=?!'()*,&canal=2&monkey=3"_s;
	const Direccion muchos = separarDireccion(todos);
	COMPROBAR(muchos.limpia == u"rtsp://10.0.0.5:554/user=admin&Password=***/s?Token=***&pass=***&PWD=***&key=***"
							   u"&auth=***&SECRET=***&canal=2&monkey=3"_s);
	COMPROBAR(muchos.usuario == u"op"_s && muchos.clave == u"p@s:s/"_s && muchos.secretos.size() == 7);
	COMPROBAR(muchos.secretos.at(1) == qMakePair(u"Token"_s, u"ab%2Fc+d/e=="_s));
	COMPROBAR(secretosDeTexto(textoDeSecretos(muchos.secretos)) == muchos.secretos);
	COMPROBAR(conCredenciales(muchos) == todos);
	// Editar sin tocar los «***» no los pierde; el que se reescribe, cambia.
	const Direccion otra = separarDireccion(u"rtsp://h/v?token=***&key=nueva"_s,
											{{u"token"_s, u"T0K"_s}, {u"key"_s, u"vieja"_s}});
	COMPROBAR(conCredenciales(otra) == u"rtsp://h/v?token=T0K&key=nueva"_s);
	// Sin escapar lo que se suele escribir a mano.
	const Direccion aMano = separarDireccion(u"rtsp://admin:a?b#c@d@10.0.0.6/x"_s);
	COMPROBAR(aMano.limpia == u"rtsp://10.0.0.6/x"_s && aMano.clave == u"a?b#c@d"_s);
	const Direccion arroba = separarDireccion(u"srt://h:9?streamid=yo@casa"_s);
	COMPROBAR(arroba.limpia == u"srt://h:9?streamid=yo@casa"_s && arroba.usuario.isEmpty());
	COMPROBAR(separarDireccion(u"rtsp://10.0.0.4/x"_s).clave.isEmpty());
	const QList<Elemento> lista{{u"a"_s, true}, {u"b"_s, false}, {u"c"_s, true}};
	COMPROBAR(siguienteElemento(lista, -1, 1, false) == 0 && siguienteElemento(lista, 0, 1, false) == 2);
	COMPROBAR(siguienteElemento(lista, 2, 1, false) == -1 && siguienteElemento(lista, 2, 1, true) == 0);
	COMPROBAR(siguienteElemento(lista, 0, -1, false) == -1 && siguienteElemento(lista, 0, -1, true) == 2);
	COMPROBAR(siguienteElemento({{u"a"_s, false}}, -1, 1, true) == -1 && siguienteElemento({}, 0, 1, true) == -1);
	COMPROBAR(textoCuenta(300000) == u"5:00"_s && textoCuenta(1) == u"0:01"_s && textoCuenta(0) == u"0:00"_s);
	COMPROBAR(textoCuenta(3723000) == u"1:02:03"_s);
	COMPROBAR(restanteHasta(QTime(10, 59, 30), QTime(11, 0)) == 30000);
	COMPROBAR(restanteHasta(QTime(11, 0, 1), QTime(11, 0)) == 0 && restanteHasta(QTime(9, 0), QTime()) == 0);
	const QJsonObject cuenta{{u"segundos"_s, 90}, {u"textoFinal"_s, u"Empezamos"_s}};
	COMPROBAR(duracionDeCuenta(cuenta) == 90000 && duracionDeCuenta({}) == cuentaPredeterminadaS * 1000);
	COMPROBAR(textoDeCuenta(cuenta, 61000) == u"1:01"_s && textoDeCuenta(cuenta, 0) == u"Empezamos"_s);
	const QJsonObject titulo = conPersonas({}, {{u"Ana"_s, u"Pastora"_s}, {u"Luis"_s, {}}}, 7);
	COMPROBAR(personas(titulo).size() == 2 && personaActual(titulo) == 1 && personaActual({}) == -1);

	probarCajas();
	probarEscalar();
	probarRecortar();
	probarImanes();
	probarGuardadoDePiezas();
}
