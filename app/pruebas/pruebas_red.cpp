// El código QR, los accesos, lo recibido, el servidor de los teléfonos (con ataques), el
// filtro de salida, las descargas con un yt-dlp fingido y las actualizaciones contra un
// GitHub fingido. Todo en 127.0.0.1, sin ventanas ni internet.

#include "comun.h"

#include "accesos.h"
#include "descarga.h"
#include "descargador.h"
#include "direcciones.h"
#include "herramientas.h"
#include "imagen.h"
#include "proxy.h"
#include "qr.h"
#include "recibidos.h"
#include "servidor.h"

#include <QCoreApplication>
#include <QBuffer>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QImage>
#include <QProcess>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>

#include <thread>

namespace {

template<class F> bool llega(F condicion, int ms = 5000)
{
	QElapsedTimer t;
	t.start();
	while (!condicion()) {
		if (t.elapsed() > ms)
			return false;
		QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
		QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
		QThread::msleep(2);
	}
	return true;
}

// ---- El código QR -------------------------------------------------------------

// Lee de vuelta un código: formato, máscara, recorrido, bloques y corrección.
QByteArray leerQr(const Qr &qr)
{
	const int n = qr.lado;
	const int version = (n - 17) / 4;
	int formato = 0;
	const auto bit = [&](int x, int y, int i) { formato |= int(qr.oscuro(x, y)) << i; };
	for (int i = 0; i <= 5; ++i)
		bit(8, i, i);
	bit(8, 7, 6);
	bit(8, 8, 7);
	bit(7, 8, 8);
	for (int i = 9; i < 15; ++i)
		bit(14 - i, 8, i);
	formato ^= 0x5412;
	const int correccion = formato >> 13, mascara = (formato >> 10) & 7;
	COMPROBAR(correccion == 0); // M.

	const int total[] = {26, 44, 70, 100, 134, 172, 196, 242, 292, 346};
	const int porBloque[] = {10, 16, 26, 18, 24, 16, 18, 22, 22, 26};
	const int cuantos[] = {1, 1, 1, 2, 2, 4, 4, 4, 5, 5};
	const int alineados[][3] = {{0, 0, 0},   {6, 18, 0},  {6, 22, 0},  {6, 26, 0},  {6, 30, 0},
								{6, 34, 0},  {6, 22, 38}, {6, 24, 42}, {6, 26, 46}, {6, 28, 50}};
	const auto fijo = [&](int x, int y) {
		if (x == 6 || y == 6)
			return true;
		if ((x < 9 && y < 9) || (x > n - 9 && y < 9) || (x < 9 && y > n - 9))
			return true;
		if (version >= 7 && ((x >= n - 11 && y < 6) || (y >= n - 11 && x < 6)))
			return true;
		const int *p = alineados[version - 1];
		const int k = p[2] ? 3 : p[1] ? 2 : 0;
		for (int i = 0; i < k; ++i)
			for (int j = 0; j < k; ++j)
				if (!((i == 0 && j == 0) || (i == 0 && j == k - 1) || (i == k - 1 && j == 0)) &&
					std::abs(x - p[i]) <= 2 && std::abs(y - p[j]) <= 2)
					return true;
		return false;
	};
	const auto conMascara = [mascara](int x, int y) {
		switch (mascara) {
		case 0: return (x + y) % 2 == 0;
		case 1: return y % 2 == 0;
		case 2: return x % 3 == 0;
		case 3: return (x + y) % 3 == 0;
		case 4: return (x / 3 + y / 2) % 2 == 0;
		case 5: return x * y % 2 + x * y % 3 == 0;
		case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
		default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
		}
	};
	QByteArray palabras(total[version - 1], 0);
	int i = 0;
	bool sube = true;
	for (int derecha = n - 1; derecha >= 1; derecha -= 2) {
		if (derecha == 6)
			derecha = 5;
		for (int paso = 0; paso < n; ++paso)
			for (int j = 0; j < 2; ++j) {
				const int x = derecha - j, y = sube ? n - 1 - paso : paso;
				if (!fijo(x, y) && i < palabras.size() * 8) {
					if (qr.oscuro(x, y) != conMascara(x, y))
						palabras[i / 8] = char(palabras[i / 8] | (1 << (7 - i % 8)));
					++i;
				}
			}
		sube = !sube;
	}
	const int bloques = cuantos[version - 1], ecc = porBloque[version - 1];
	const int datos = total[version - 1] - bloques * ecc;
	QList<QByteArray> partes(bloques), correcciones(bloques);
	const int corta = datos / bloques, largas = datos % bloques;
	int k = 0;
	for (int c = 0; c <= corta; ++c)
		for (int b = 0; b < bloques; ++b)
			if (c < corta + (b >= bloques - largas ? 1 : 0))
				partes[b].append(palabras[k++]);
	for (int c = 0; c < ecc; ++c)
		for (int b = 0; b < bloques; ++b)
			correcciones[b].append(palabras[k++]);
	QByteArray junto;
	for (int b = 0; b < bloques; ++b) {
		COMPROBAR(correccionQr(partes[b], ecc) == correcciones[b]);
		junto += partes[b];
	}
	const auto bits = [&junto](int desde, int largo) {
		int v = 0;
		for (int b = desde; b < desde + largo; ++b)
			v = (v << 1) | ((quint8(junto[b / 8]) >> (7 - b % 8)) & 1);
		return v;
	};
	COMPROBAR(bits(0, 4) == 4);
	const int cuenta = version < 10 ? 8 : 16;
	const int largo = bits(4, cuenta);
	QByteArray texto;
	for (int c = 0; c < largo; ++c)
		texto.append(char(bits(4 + cuenta + c * 8, 8)));
	return texto;
}

void probarQr()
{
	// El ejemplo publicado de «HELLO WORLD» en 1-M.
	const QByteArray datos = QByteArray::fromHex("205b0b78d172dc4d4340ec11ec11ec11");
	COMPROBAR(correccionQr(datos, 10) == QByteArray::fromHex("c4232777ebd7e7e25d17"));
	for (const int largo : {1, 14, 15, 30, 62, 100, 130, 180, 213}) {
		QByteArray texto = "http://192.168.100.200:8737/";
		while (texto.size() < largo)
			texto.append(char('a' + texto.size() % 26));
		texto.truncate(largo);
		const Qr qr = codigoQr(texto);
		COMPROBAR(qr.lado >= 21 && (qr.lado - 17) % 4 == 0);
		COMPROBAR(leerQr(qr) == texto);
		// Los tres buscadores.
		for (const auto &[x, y] : {std::pair{0, 0}, std::pair{qr.lado - 7, 0}, std::pair{0, qr.lado - 7}})
			COMPROBAR(qr.oscuro(x, y) && !qr.oscuro(x + 1, y + 1) && qr.oscuro(x + 3, y + 3));
	}
	COMPROBAR(codigoQr(QByteArray(214, 'x')).lado == 0);
}

// ---- Accesos, enlaces, imágenes y recibidos -----------------------------------

void probarAccesos()
{
	Accesos a;
	a.ponerClaves(u"ayuda-123"_s, u"opera-456"_s);
	COMPROBAR(!motivoDeClaves(u"corta"_s, u"opera-456"_s).isEmpty());
	COMPROBAR(!motivoDeClaves(u"igualita1"_s, u"igualita1"_s).isEmpty());
	COMPROBAR(claveNueva() != claveNueva() && claveNueva().size() == 8);

	const auto ayuda = a.entrar(u"10.0.0.2"_s, u"ayuda-123"_s, u"<img src=x onerror=a()> Ana\n"_s, 1000);
	COMPROBAR(ayuda.nivel == Acceso::Ayudante && ayuda.ficha.size() == 64);
	const auto opera = a.entrar(u"10.0.0.3"_s, u"opera-456"_s, u""_s, 1000);
	COMPROBAR(opera.nivel == Acceso::Operador && opera.ficha != ayuda.ficha);
	const Conectado *c = a.sesion(ayuda.ficha.toLatin1(), u"10.0.0.2"_s, 2000);
	COMPROBAR(c && !c->nombre.contains(u'<') && !c->nombre.contains(u'\n'));
	// La ficha no sirve desde otro equipo, ni inventada, ni vieja.
	COMPROBAR(!a.sesion(ayuda.ficha.toLatin1(), u"10.0.0.9"_s, 2000));
	COMPROBAR(!a.sesion("0000", u"10.0.0.2"_s, 2000));
	COMPROBAR(!a.sesion(ayuda.ficha.toLatin1(), u"10.0.0.2"_s, 3000 + Accesos::duracionMs));

	// Cinco fallos y hay que esperar, aunque la sexta sea la buena.
	for (int i = 0; i < Accesos::intentosPorEquipo; ++i)
		COMPROBAR(a.entrar(u"10.0.0.4"_s, u"mala"_s, u""_s, 5000 + i).estado == 401);
	COMPROBAR(a.entrar(u"10.0.0.4"_s, u"opera-456"_s, u""_s, 6000).estado == 429);
	COMPROBAR(a.entrar(u"10.0.0.4"_s, u"opera-456"_s, u""_s, 6000 + Accesos::esperaMs).estado == 200);
	// Cambiando de dirección tampoco se adivina.
	Accesos b;
	b.ponerClaves(u"ayuda-123"_s, u"opera-456"_s);
	for (int i = 0; i < Accesos::intentosEnTotal; ++i)
		b.entrar(u"10.0.1.%1"_s.arg(i), u"mala"_s, u""_s, 1000);
	COMPROBAR(b.entrar(u"10.0.2.1"_s, u"opera-456"_s, u""_s, 2000).estado == 429);

	const auto otra = a.entrar(u"10.0.0.3"_s, u"opera-456"_s, u"Beto"_s, 7000);
	const Conectado *o = a.sesion(otra.ficha.toLatin1(), u"10.0.0.3"_s, 7000);
	COMPROBAR(o);
	if (o)
		a.expulsar(o->id);
	COMPROBAR(!a.sesion(otra.ficha.toLatin1(), u"10.0.0.3"_s, 7000));
	a.bloquear(u"10.0.0.3"_s);
	COMPROBAR(a.entrar(u"10.0.0.3"_s, u"opera-456"_s, u""_s, 8000).estado == 403);
	a.desbloquear(u"10.0.0.3"_s);
	COMPROBAR(a.entrar(u"10.0.0.3"_s, u"opera-456"_s, u""_s, 8000).estado == 200);
	// Cambiar las claves saca a todos.
	a.ponerClaves(u"ayuda-999"_s, u"opera-999"_s);
	COMPROBAR(a.conectados(9000).isEmpty());

	COMPROBAR(nivelDeOrden(u"lanzar"_s) == Acceso::Operador && nivelDeOrden(u"himno.poner"_s) == Acceso::Ayudante);
	COMPROBAR(nivelDeOrden(u"configurar"_s) == Acceso::Ninguno);
}

void probarEnlaces()
{
	for (const char *bueno : {"https://www.youtube.com/watch?v=abc", "http://videos.example.com/a.mp4",
							  "https://93.184.216.34/x"})
		COMPROBAR(motivoDeEnlace(QString::fromLatin1(bueno)).isEmpty());
	for (const char *malo :
		 {"ftp://example.com/a", "file:///C:/Windows/win.ini", "javascript:alert(1)", "--exec=calc",
		  "http://localhost/a", "http://127.0.0.1:8080/", "http://127.1/", "http://2130706433/",
		  "http://0x7f.0.0.1/", "http://192.168.1.1/", "http://10.0.0.1/", "http://172.20.0.1/",
		  "http://169.254.169.254/", "http://[::1]/", "http://[fe80::1]/", "http://[fd00::1]/",
		  "http://[::ffff:192.168.1.1]/", "http://router/", "http://impresora.local/", "http://nas.lan./",
		  "http://usuario:clave@example.com/", "https://exa mple.com/", "https://example.com/\n--exec"})
		COMPROBAR(!motivoDeEnlace(QString::fromLatin1(malo)).isEmpty());
	COMPROBAR(direccionPublica(QHostAddress(u"8.8.8.8"_s)));
	COMPROBAR(!direccionPublica(QHostAddress(u"100.64.0.1"_s)) && !direccionPublica(QHostAddress(u"0.0.0.0"_s)));

	const QList<Red> redes = ordenarRedes(
		{{u"vEthernet (WSL)"_s, QHostAddress(u"172.28.0.1"_s), false, true},
		 {u"VirtualBox Host-Only Network"_s, QHostAddress(u"192.168.56.1"_s), false, true},
		 {u"Ethernet"_s, QHostAddress(u"10.1.0.5"_s), false, true},
		 {u"Wi-Fi"_s, QHostAddress(u"192.168.1.20"_s), true, false}});
	COMPROBAR(redes.value(0).nombre == u"Wi-Fi"_s && redes.value(1).nombre == u"Ethernet"_s);
}

QByteArray png(const QImage &imagen)
{
	QByteArray datos;
	QBuffer b(&datos);
	b.open(QIODevice::WriteOnly);
	imagen.save(&b, "png");
	return datos;
}

QByteArray fotoDePrueba()
{
	QImage i(64, 48, QImage::Format_RGB32);
	i.fill(Qt::darkGreen);
	return png(i);
}

// Un PNG que dice medir una barbaridad con unos pocos bytes detrás.
QByteArray pngEnorme()
{
	QByteArray datos = fotoDePrueba();
	const auto poner = [&datos](int donde, quint32 v) {
		for (int i = 0; i < 4; ++i)
			datos[donde + i] = char(v >> (24 - 8 * i));
	};
	poner(16, 60000);
	poner(20, 60000);
	// La suma del bloque IHDR.
	quint32 crc = 0xFFFFFFFF;
	for (int i = 12; i < 29; ++i) {
		crc ^= quint8(datos[i]);
		for (int b = 0; b < 8; ++b)
			crc = (crc >> 1) ^ (0xEDB88320 & (0 - (crc & 1)));
	}
	poner(29, ~crc);
	return datos;
}

void probarImagenesYRecibidos(const QString &base)
{
	QString motivo;
	escribir(base + u"/foto"_s, fotoDePrueba() + "<?php sobra ?>");
	const QString limpia = limpiarImagen(base + u"/foto"_s, base + u"/limpia"_s, &motivo);
	COMPROBAR(limpia.endsWith(u".jpg"_s) && !leer(limpia).contains("sobra"));
	escribir(base + u"/falsa"_s, "MZ esto es un programa");
	COMPROBAR(limpiarImagen(base + u"/falsa"_s, base + u"/x"_s, &motivo).isEmpty() && !motivo.isEmpty());
	escribir(base + u"/svg"_s, "<svg xmlns=\"http://www.w3.org/2000/svg\"><script>a()</script></svg>");
	COMPROBAR(limpiarImagen(base + u"/svg"_s, base + u"/x"_s, &motivo).isEmpty());
	escribir(base + u"/enorme"_s, pngEnorme());
	motivo.clear();
	COMPROBAR(limpiarImagen(base + u"/enorme"_s, base + u"/x"_s, &motivo).isEmpty());
	COMPROBAR(motivo.contains(u"demasiado grande"_s));

	// Una foto HEIC de iPhone: se dice cómo arreglarlo.
	escribir(base + u"/heic"_s, QByteArray("\0\0\0\x18" "ftypheic", 12) + QByteArray(100, 'x'));
	motivo.clear();
	COMPROBAR(limpiarImagen(base + u"/heic"_s, base + u"/x"_s, &motivo).isEmpty());
	COMPROBAR(motivo.contains(u"HEIC"_s) && motivo.contains(u"Más compatible"_s));
	COMPROBAR(extensionDeVideo(QByteArray("\0\0\0\x18" "ftypisom", 12)) == u".mp4"_s);
	COMPROBAR(extensionDeVideo(QByteArray("\0\0\0\x18" "ftypheic", 12)).isEmpty());
	COMPROBAR(extensionDeVideo("MZ\x90 programa de Windows").isEmpty());

	COMPROBAR(Recibidos::tituloLimpio(u"..\\..\\Windows\\<x>.exe\n"_s) == u"....Windowsx.exe"_s);
	const QString carpeta = base + u"/datos"_s;
	escribir(base + u"/ajeno.jpg"_s, "no se toca");
	QUuid id;
	{
		Recibidos r(carpeta);
		QDir().mkpath(r.carpeta());
		escribir(r.carpeta() + u"/propia.jpg"_s, "x");
		Recibido uno;
		uno.archivo = base + u"/ajeno.jpg"_s;
		COMPROBAR(r.agregar(uno).isNull()); // Fuera de la carpeta no.
		uno.archivo = r.carpeta() + u"/propia.jpg"_s;
		uno.quien = u"Ana"_s;
		id = r.agregar(uno);
		COMPROBAR(!id.isNull());
	}
	{
		Recibidos r(carpeta);
		COMPROBAR(r.lista().size() == 1 && r.buscar(id) && r.buscar(id)->quien == u"Ana"_s);
		r.descartar(id);
		COMPROBAR(r.lista().isEmpty() && !QFile::exists(r.carpeta() + u"/propia.jpg"_s));
		// Una lista cambiada a mano no señala fuera.
		escribir(r.carpeta() + u"/recibidos.json"_s,
				 "[{\"id\":\"{6f1c3a10-0000-4000-8000-000000000001}\",\"archivo\":\"../../ajeno.jpg\"}]");
	}
	COMPROBAR(Recibidos(carpeta).lista().isEmpty() && QFile::exists(base + u"/ajeno.jpg"_s));
}

void probarDescarga()
{
	PedidoDescarga p;
	p.enlace = u"https://example.com/v?a=1&b=\"2\" | calc"_s;
	p.nombre = u"video-1"_s;
	p.proxy = u"http://127.0.0.1:1"_s;
	const QStringList a = argumentosDeDescarga(p);
	COMPROBAR(a.first() == u"--ignore-config"_s && a.last() == p.enlace && a.at(a.size() - 2) == u"--"_s);
	COMPROBAR(a.contains(u"--proxy"_s) && a.contains(u"bv*[height<=?1080]+ba/b[height<=?1080]"_s));
	const auto avance = leerAvance(u"AVANCE|512|NA|2048.0|100.5"_s);
	COMPROBAR(avance && avance->porcentaje() == 25 && avance->porSegundo > 100);
	COMPROBAR(!leerAvance(u"[download] 10%"_s));
	COMPROBAR(explicarError(u"ERROR: Private video"_s).contains(u"privado"_s));
	COMPROBAR(!explicarError(u"algo raro"_s).isEmpty());
}

// ---- El servidor --------------------------------------------------------------

struct MandosFalsos : MandosRemotos {
	QStringList ordenes;
	QList<Recibido> recibidos;
	QJsonObject estado(Acceso nivel) override { return {{u"para"_s, int(nivel)}}; }
	QJsonObject consultar(const QString &consulta, const QString &texto) override
	{
		return {{u"consulta"_s, consulta}, {u"texto"_s, texto}};
	}
	QByteArray miniatura(const QUuid &) override { return "JPEG"; }
	Resultado ordenar(const QString &orden, const QJsonObject &, const QString &quien) override
	{
		ordenes.append(orden + u'/' + quien);
		return {true, u"Hecho "_s + QString::number(ordenes.size())};
	}
	Resultado recibir(const Recibido &r) override
	{
		recibidos.append(r);
		return {true, u"Llegó"_s};
	}
};

struct Respuesta {
	int estado = 0;
	QByteArray cabeceras;
	QByteArray cuerpo;
};

struct Cliente {
	quint16 puerto = 0;
	QByteArray ficha;

	QByteArray host() const { return "127.0.0.1:" + QByteArray::number(puerto); }

	// Manda los bytes tal cual y espera a que el servidor cierre.
	Respuesta crudo(const QByteArray &datos, int ms = 5000) const
	{
		QTcpSocket s;
		s.connectToHost(QHostAddress::LocalHost, puerto);
		if (!llega([&] { return s.state() == QAbstractSocket::ConnectedState; }))
			return {};
		s.write(datos);
		QByteArray todo;
		llega(
			[&] {
				todo += s.readAll();
				return s.state() == QAbstractSocket::UnconnectedState;
			},
			ms);
		todo += s.readAll();
		Respuesta r;
		r.estado = todo.mid(9, 3).toInt();
		const int fin = int(todo.indexOf("\r\n\r\n"));
		r.cabeceras = todo.left(fin);
		r.cuerpo = todo.mid(fin + 4);
		return r;
	}

	QByteArray armar(const QByteArray &metodo, const QByteArray &ruta, const QByteArray &cuerpo = {},
					 QByteArray otras = {}, bool conOrigen = true) const
	{
		QByteArray p = metodo + ' ' + ruta + " HTTP/1.1\r\nHost: " + host() + "\r\n";
		if (metodo == "POST") {
			if (conOrigen)
				p += "Origin: http://" + host() + "\r\n";
			p += "Content-Length: " + QByteArray::number(cuerpo.size()) + "\r\n";
			if (!otras.contains("Content-Type"))
				p += "Content-Type: application/json\r\n";
		}
		if (!ficha.isEmpty())
			p += "Cookie: otra=1; sesion=" + ficha + "\r\n";
		return p + otras + "\r\n" + cuerpo;
	}

	Respuesta get(const QByteArray &ruta) const { return crudo(armar("GET", ruta)); }
	Respuesta post(const QByteArray &ruta, const QByteArray &cuerpo, const QByteArray &otras = {}) const
	{
		return crudo(armar("POST", ruta, cuerpo, otras));
	}
	bool entrar(const QByteArray &clave)
	{
		const Respuesta r = post("/api/entrar", "{\"clave\":\"" + clave + "\",\"nombre\":\"Ana\"}");
		const int i = int(r.cabeceras.indexOf("sesion="));
		ficha = i < 0 ? QByteArray() : r.cabeceras.mid(i + 7, 64);
		return r.estado == 200;
	}
};

QByteArray orden(const char *nombre, const char *id)
{
	return QByteArray("{\"orden\":\"") + nombre + "\",\"id\":\"" + id + "\",\"datos\":{}}";
}

void probarServidor(const QString &base)
{
	MandosFalsos mandos;
	const QString carpeta = base + u"/llegadas"_s;
	Limites limites;
	limites.cabeceraMs = 700;
	limites.silencioMs = 700;
	limites.porEquipo = 6;
	limites.foto = 100'000;
	limites.video = 200'000;
	limites.discoLibre = 0;
	ServidorTelefonos servidor(mandos, carpeta, limites);
	COMPROBAR(!servidor.encendido() && servidor.direccion().isEmpty());
	COMPROBAR(!servidor.encender(QHostAddress::LocalHost, 0, u"abc"_s, u"abc"_s).isEmpty());
	COMPROBAR(servidor.encender(QHostAddress::LocalHost, 0, u"ayuda-123"_s, u"opera-456"_s).isEmpty());
	COMPROBAR(servidor.encendido() && servidor.direccion().startsWith(u"http://127.0.0.1:"_s));
	{
		// El puerto ocupado se explica.
		ServidorTelefonos otro(mandos, carpeta, limites);
		const QString motivo =
			otro.encender(QHostAddress::LocalHost, servidor.puerto(), u"ayuda-123"_s, u"opera-456"_s);
		COMPROBAR(motivo.contains(u"puerto"_s, Qt::CaseInsensitive) && !otro.encendido());
	}
	Cliente c{servidor.puerto(), {}};

	// La página, con sus cabeceras de protección.
	const Respuesta pagina = c.get("/");
	COMPROBAR(pagina.estado == 200 && pagina.cuerpo.contains("pagina.js"));
	COMPROBAR(pagina.cabeceras.contains("Content-Security-Policy") && pagina.cabeceras.contains("nosniff"));
	COMPROBAR(c.get("/estilo.css").estado == 200 && c.get("/pagina.js").estado == 200);
	{
		const Respuesta icono = c.get("/centralive.png");
		COMPROBAR(icono.estado == 200 && icono.cuerpo.startsWith("\x89PNG"));
		COMPROBAR(c.get("/").cuerpo.contains("Centralive"));
	}
	// No hay camino a ningún archivo.
	for (const char *ruta : {"/../app/CMakeLists.txt", "/..%2f..%2fwindows/win.ini", "/api/../../x",
							 "/telefonos-operador.clave", "/index.html/..", "//C:/Windows/win.ini"})
		COMPROBAR(c.get(ruta).estado == 404 || c.get(ruta).estado == 401);

	// Sin clave no se hace nada.
	COMPROBAR(c.get("/api/estado").estado == 401);
	COMPROBAR(c.post("/api/orden", orden("lanzar", "a")).estado == 401);
	COMPROBAR(c.post("/api/subir?tipo=foto", fotoDePrueba()).estado == 401);
	COMPROBAR(c.post("/api/enlace", "{\"id\":\"a\",\"url\":\"https://example.com/\"}").estado == 401);
	COMPROBAR(c.get("/api/miniatura?id=x").estado == 401);
	// Otro origen, sin origen u otro nombre de equipo.
	COMPROBAR(c.crudo(c.armar("POST", "/api/entrar", "{}", "Origin: http://malo.example\r\n", false)).estado == 403);
	COMPROBAR(c.crudo(c.armar("POST", "/api/entrar", "{}", {}, false)).estado == 403);
	COMPROBAR(c.crudo("GET / HTTP/1.1\r\nHost: malo.example\r\n\r\n").estado == 421);
	COMPROBAR(c.crudo("GET / HTTP/1.1\r\n\r\n").estado == 421);
	// Peticiones raras.
	COMPROBAR(c.crudo("BASURA\r\n\r\n").estado == 400);
	COMPROBAR(c.crudo(c.armar("PUT", "/")).estado == 405);
	COMPROBAR(c.crudo(c.armar("GET", "/", {}, "Transfer-Encoding: chunked\r\n")).estado == 501);
	COMPROBAR(c.crudo(c.armar("GET", "/", {}, "Host: otro\r\n")).estado == 400);
	COMPROBAR(c.crudo("GET / HTTP/1.1\r\nX: " + QByteArray(20000, 'a') + "\r\n\r\n").estado == 431);
	COMPROBAR(c.post("/api/entrar", QByteArray(100'000, 'a')).estado == 413);

	// Ayudante: lo suyo sí, lo del Operador no.
	Cliente ayudante{servidor.puerto(), {}};
	COMPROBAR(!ayudante.entrar("otra-cosa"));
	COMPROBAR(ayudante.entrar("ayuda-123") && ayudante.ficha.size() == 64);
	const Respuesta estado = ayudante.get("/api/estado");
	COMPROBAR(estado.estado == 200 && estado.cuerpo.contains("\"para\":1"));
	COMPROBAR(ayudante.post("/api/orden", orden("patente.mostrar", "p1")).estado == 200);
	for (const char *prohibida : {"lanzar", "negro", "logo", "video.reproducir", "camara.detener", "camara.alternar",
								  "seguimiento.pausar", "camara.posicion", "orden.siguiente", "orden.anterior",
								  "orden.punto", "automatizacion.ejecutar", "automatizacion.detener", "retorno.previo",
								  "retorno.igual", "retorno.negro"})
		COMPROBAR(ayudante.post("/api/orden", orden(prohibida, "x")).estado == 403);
	COMPROBAR(ayudante.get("/api/miniatura?id=x").estado == 403);
	COMPROBAR(ayudante.post("/api/orden", orden("configuracion", "y")).estado == 400);
	COMPROBAR(ayudante.get("/api/configuracion").estado == 404);
	COMPROBAR(ayudante.post("/api/orden", "no es json").estado == 400);
	COMPROBAR(ayudante.post("/api/orden", orden("letra.quitar", "f"),
							"Content-Type: text/plain\r\n").estado == 415);
	COMPROBAR(ayudante.get("/api/himnos?q=a%20b").cuerpo.contains("\"texto\":\"a b\""));
	COMPROBAR(mandos.ordenes == QStringList{u"patente.mostrar/Ana"_s});

	// La misma orden repetida se hace una sola vez.
	Cliente operador{servidor.puerto(), {}};
	COMPROBAR(operador.entrar("opera-456"));
	const Respuesta primera = operador.post("/api/orden", orden("lanzar", "toque-1"));
	const Respuesta segunda = operador.post("/api/orden", orden("lanzar", "toque-1"));
	COMPROBAR(primera.estado == 200 && segunda.cuerpo == primera.cuerpo && mandos.ordenes.size() == 2);
	COMPROBAR(operador.get("/api/miniatura?id=x").cuerpo == "JPEG");
	COMPROBAR(servidor.conectados().size() == 2);

	// Enlaces.
	COMPROBAR(ayudante.post("/api/enlace", "{\"id\":\"e1\",\"url\":\"http://192.168.0.1/\"}").estado == 400);
	COMPROBAR(ayudante.post("/api/enlace", "{\"id\":\"e2\",\"url\":\"https://example.com/v\"}").estado == 200);
	COMPROBAR(mandos.recibidos.size() == 1 && mandos.recibidos.last().tipo == Recibido::Tipo::Enlace);

	// Archivos: la foto se vuelve a guardar con un nombre nuestro, venga el que venga.
	const QByteArray nombre = "X-Id: f1\r\nX-Nombre: ..%2F..%2F..%2Fevil.exe\r\n";
	const Respuesta foto = ayudante.post("/api/subir?tipo=foto", fotoDePrueba(), nombre);
	COMPROBAR(foto.estado == 200 && foto.cuerpo.contains("\"bien\":true"));
	COMPROBAR(mandos.recibidos.size() == 2);
	const Recibido llegada = mandos.recibidos.last();
	COMPROBAR(QFileInfo(llegada.archivo).absolutePath() == QDir(carpeta).absolutePath());
	COMPROBAR(llegada.archivo.endsWith(u".jpg"_s) && !llegada.archivo.contains(u"evil"_s));
	COMPROBAR(llegada.titulo == u"evil"_s && llegada.quien == u"Ana"_s);
	// El reintento no la mete dos veces.
	COMPROBAR(ayudante.post("/api/subir?tipo=foto", fotoDePrueba(), nombre).estado == 200);
	COMPROBAR(mandos.recibidos.size() == 2);
	// Falsos y enormes.
	COMPROBAR(ayudante.post("/api/subir?tipo=foto", "MZ programa", "X-Id: f2\r\n").estado == 415);
	COMPROBAR(ayudante.post("/api/subir?tipo=video", "MZ programa", "X-Id: f3\r\n").estado == 415);
	COMPROBAR(ayudante.post("/api/subir?tipo=foto", pngEnorme(), "X-Id: f4\r\n").estado == 415);
	COMPROBAR(ayudante.post("/api/subir?tipo=foto", QByteArray(150'000, 'a'), "X-Id: f5\r\n").estado == 413);
	COMPROBAR(ayudante.post("/api/subir?tipo=otro", "a", "X-Id: f6\r\n").estado == 400);
	const QByteArray declarado = "POST /api/subir?tipo=video HTTP/1.1\r\nHost: " + ayudante.host() +
								 "\r\nOrigin: http://" + ayudante.host() + "\r\nCookie: sesion=" + ayudante.ficha +
								 "\r\nX-Id: f7\r\nContent-Length: 99999999999\r\n\r\n";
	COMPROBAR(ayudante.crudo(declarado).estado == 413);
	const QByteArray video = QByteArray("\0\0\0\x18" "ftypisom", 12) + QByteArray(150'000, 'v');
	COMPROBAR(ayudante.post("/api/subir?tipo=video", video, "X-Id: v1\r\n").estado == 200);
	COMPROBAR(mandos.recibidos.size() == 3 && mandos.recibidos.last().archivo.endsWith(u".mp4"_s));
	COMPROBAR(QFileInfo(mandos.recibidos.last().archivo).size() == video.size());

	// Un envío cortado no deja nada.
	const auto aMedias = [&] {
		return QDir(carpeta).entryList({u"*.llegando"_s}, QDir::Files).size();
	};
	{
		QByteArray entero = ayudante.armar("POST", "/api/subir?tipo=video", video, "X-Id: v2\r\n");
		QTcpSocket s;
		s.connectToHost(QHostAddress::LocalHost, servidor.puerto());
		COMPROBAR(llega([&] { return s.state() == QAbstractSocket::ConnectedState; }));
		s.write(entero.left(entero.size() - 100'000));
		COMPROBAR(llega([&] { return aMedias() == 1; }));
		s.abort();
		COMPROBAR(llega([&] { return aMedias() == 0; }));
		// Se puede volver a intentar con el mismo número.
		COMPROBAR(ayudante.post("/api/subir?tipo=video", video, "X-Id: v2\r\n").cuerpo.contains("Llegó"));
		// Y uno que se queda callado se cierra solo.
		QTcpSocket callado;
		callado.connectToHost(QHostAddress::LocalHost, servidor.puerto());
		COMPROBAR(llega([&] { return callado.state() == QAbstractSocket::ConnectedState; }));
		QByteArray otro = ayudante.armar("POST", "/api/subir?tipo=video", video, "X-Id: v3\r\n");
		callado.write(otro.left(otro.size() - 100'000));
		COMPROBAR(llega([&] { return callado.state() == QAbstractSocket::UnconnectedState; }, 4000));
		COMPROBAR(llega([&] { return aMedias() == 0; }));
	}
	// Muchas conexiones de un mismo equipo: a partir del tope se cierran.
	{
		QList<QTcpSocket *> muchas;
		for (int i = 0; i < 20; ++i) {
			muchas.append(new QTcpSocket);
			muchas.last()->connectToHost(QHostAddress::LocalHost, servidor.puerto());
		}
		const auto abiertas = [&] {
			return std::ranges::count_if(muchas, [](QTcpSocket *s) {
				return s->state() == QAbstractSocket::ConnectedState;
			});
		};
		COMPROBAR(llega([&] { return abiertas() == limites.porEquipo; }, 500));
		// Las que no dicen nada se van solas y el servidor sigue atendiendo.
		COMPROBAR(llega([&] { return abiertas() == 0; }, 4000));
		qDeleteAll(muchas);
		COMPROBAR(c.get("/").estado == 200);
	}
	// Salir, expulsar, bloquear y cambiar de clave.
	COMPROBAR(operador.post("/api/salir", "{}").estado == 200 && operador.get("/api/estado").estado == 401);
	COMPROBAR(operador.entrar("opera-456"));
	for (const Conectado &q : servidor.conectados())
		if (q.nivel == Acceso::Operador)
			servidor.expulsar(q.id);
	COMPROBAR(operador.get("/api/estado").estado == 401 && ayudante.get("/api/estado").estado == 200);
	servidor.ponerClaves(u"ayuda-999"_s, u"opera-999"_s);
	COMPROBAR(ayudante.get("/api/estado").estado == 401);
	servidor.bloquear(u"127.0.0.1"_s);
	COMPROBAR(c.get("/").estado == 0);
	servidor.desbloquear(u"127.0.0.1"_s);
	COMPROBAR(c.get("/").estado == 200);
	// Demasiados intentos.
	for (int i = 0; i < Accesos::intentosPorEquipo; ++i)
		COMPROBAR(!c.entrar("mala-clave"));
	COMPROBAR(c.post("/api/entrar", "{\"clave\":\"opera-999\"}").estado == 429);
	servidor.apagar();
	COMPROBAR(!servidor.encendido() && c.get("/").estado == 0);
}

// ---- La ventana ocupada -------------------------------------------------------

// Una petición que no atiende nada de la «ventana» (este hilo) mientras se hace.
struct Toque {
	QTcpSocket s;
	Toque(quint16 puerto, const QByteArray &datos)
	{
		s.connectToHost(QHostAddress::LocalHost, puerto);
		COMPROBAR(s.waitForConnected(3000));
		s.write(datos);
		while (s.bytesToWrite() > 0 && s.waitForBytesWritten(3000)) {
		}
	}
	QByteArray respuesta()
	{
		QByteArray todo;
		while (s.waitForReadyRead(3000))
			todo += s.readAll();
		return todo + s.readAll();
	}
};

void probarVentanaOcupada(const QString &base)
{
	const QByteArray video = QByteArray("\0\0\0\x18" "ftypisom", 12) + QByteArray(5000, 'v');
	const QByteArray enlace = "{\"id\":\"e1\",\"url\":\"https://example.com/v\"}";
	Limites limites;
	limites.discoLibre = 0;
	limites.ordenMs = 60'000;
	{
		MandosFalsos mandos;
		ServidorTelefonos servidor(mandos, base + u"/ocupada"_s, limites);
		COMPROBAR(servidor.encender(QHostAddress::LocalHost, 0, u"ayuda-123"_s, u"opera-456"_s).isEmpty());
		Cliente c{servidor.puerto(), {}};
		COMPROBAR(c.entrar("opera-456"));
		const QList<QByteArray> peticiones{
			c.armar("POST", "/api/orden", orden("lanzar", "t1")),
			c.armar("POST", "/api/subir?tipo=video", video, "X-Id: v1\r\n"),
			c.armar("POST", "/api/enlace", enlace),
		};
		// La ventana no atiende; el teléfono se cansa, corta y lo vuelve a intentar.
		{
			std::vector<std::unique_ptr<Toque>> primeros;
			for (const QByteArray &p : peticiones)
				primeros.push_back(std::make_unique<Toque>(c.puerto, p));
			QThread::msleep(500);
		}
		QThread::msleep(300);
		for (const QByteArray &p : peticiones) {
			const QByteArray r = Toque(c.puerto, p).respuesta();
			COMPROBAR(r.startsWith("HTTP/1.1 200") && r.contains("\"pendiente\":true"));
		}
		QThread::msleep(8200);
		COMPROBAR(mandos.ordenes.isEmpty() && mandos.recibidos.isEmpty());
		llega([] { return false; }, 500);
		// Una sola vez cada cosa.
		COMPROBAR(mandos.ordenes.size() == 1 && mandos.recibidos.size() == 2);
		// Y ahora el reintento recibe el resultado.
		COMPROBAR(c.crudo(peticiones[0]).cuerpo.contains("Hecho 1"));
		COMPROBAR(c.crudo(peticiones[1]).cuerpo.contains("Lleg"));
		COMPROBAR(mandos.ordenes.size() == 1 && mandos.recibidos.size() == 2);
	}
	{
		// Lo que esperó demasiado no sale al aire por sorpresa; parar la cámara, sí.
		limites.ordenMs = 300;
		MandosFalsos mandos;
		ServidorTelefonos servidor(mandos, base + u"/tarde"_s, limites);
		COMPROBAR(servidor.encender(QHostAddress::LocalHost, 0, u"ayuda-123"_s, u"opera-456"_s).isEmpty());
		Cliente c{servidor.puerto(), {}};
		COMPROBAR(c.entrar("opera-456"));
		const QByteArray lanzar = c.armar("POST", "/api/orden", orden("lanzar", "t2"));
		Toque tarde(c.puerto, lanzar);
		Toque parar(c.puerto, c.armar("POST", "/api/orden", orden("camara.detener", "t3")));
		QThread::msleep(700);
		llega([] { return false; }, 300);
		COMPROBAR(mandos.ordenes == QStringList{u"camara.detener/Ana"_s});
		const QByteArray r = tarde.respuesta();
		COMPROBAR(r.contains("no se hizo") && r.contains("\"bien\":false"));
		COMPROBAR(c.crudo(lanzar).cuerpo.contains("no se hizo") && mandos.ordenes.size() == 1);
	}
}

// ---- El filtro de salida ------------------------------------------------------

void probarProxy()
{
	QTcpServer destino;
	COMPROBAR(destino.listen(QHostAddress::LocalHost, 0));
	int llegadas = 0;
	QByteArray visto;
	QObject::connect(&destino, &QTcpServer::newConnection, [&] {
		QTcpSocket *s = destino.nextPendingConnection();
		++llegadas;
		QObject::connect(s, &QTcpSocket::readyRead, s, [&, s] {
			visto += s->readAll();
			s->write("HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\nhola");
			s->disconnectFromHost();
		});
	});
	const QByteArray puerto = QByteArray::number(destino.serverPort());
	const auto pedir = [](const ProxyFiltro &proxy, const QByteArray &datos) {
		Cliente c{quint16(proxy.direccion().section(u':', -1).toInt()), {}};
		return c.crudo(datos);
	};
	{
		// Como en el programa: nada de la casa, ni con el nombre.
		const ProxyFiltro estricto;
		for (const char *host : {"127.0.0.1", "localhost", "192.168.1.1", "[::1]"}) {
			const QByteArray h = host;
			COMPROBAR(pedir(estricto, "CONNECT " + h + ":443 HTTP/1.1\r\n\r\n").estado == 403);
			COMPROBAR(pedir(estricto, "GET http://" + h + "/ HTTP/1.1\r\n\r\n").estado == 403);
		}
		// Ni puertos que no sean de la web.
		COMPROBAR(pedir(estricto, "CONNECT example.com:22 HTTP/1.1\r\n\r\n").estado == 403);
		COMPROBAR(llegadas == 0);
	}
	const ProxyFiltro abierto([](const QHostAddress &) { return true; }, [](int) { return true; });
	const Respuesta r = pedir(abierto, "GET http://127.0.0.1:" + puerto +
										   "/a?b=1 HTTP/1.1\r\nHost: x\r\nProxy-Connection: keep-alive\r\n\r\n");
	COMPROBAR(r.estado == 200 && r.cuerpo == "hola");
	COMPROBAR(visto.startsWith("GET /a?b=1 HTTP/1.1\r\n") && !visto.contains("Proxy-Connection"));
	const Respuesta tunel = pedir(abierto, "CONNECT 127.0.0.1:" + puerto + " HTTP/1.1\r\n\r\nGET / HTTP/1.1\r\n\r\n");
	COMPROBAR(tunel.estado == 200 && tunel.cuerpo.contains("hola") && llegadas == 2);
	// Si la primera dirección del nombre no llega (una red sin IPv6), se prueba la otra.
	const ProxyFiltro varias([](const QHostAddress &) { return true; }, [](int) { return true; },
							 [](const QString &) {
								 return QList<QHostAddress>{QHostAddress(u"::1"_s), QHostAddress(u"127.0.0.1"_s)};
							 });
	const Respuesta otra = pedir(varias, "GET http://dos.example:" + puerto + "/ HTTP/1.1\r\n\r\n");
	COMPROBAR(otra.estado == 200 && otra.cuerpo == "hola" && llegadas == 3);
}

// ---- Las descargas ------------------------------------------------------------

void probarDescargador(const QString &base)
{
	const QString falso = QCoreApplication::applicationDirPath() + u"/ytdlp_falso.exe"_s;
	COMPROBAR(QFile::exists(falso));
	const QString carpeta = base + u"/videos"_s;
	Descargador d(carpeta);
	d.conProxy = false;
	qint64 libre = Descargador::discoMinimo * 10;
	d.discoLibre = [&libre](const QString &) { return libre; };
	QList<Descarga> listas;
	d.alTerminar = [&listas](const Descarga &x) { listas.append(x); };
	const auto estado = [&d](const QUuid &id) {
		const Descarga *x = d.buscar(id);
		return x ? x->estado : Descarga::Estado::Cancelada;
	};

	const QUuid sinHerramienta = QUuid::createUuid();
	COMPROBAR(d.agregar(sinHerramienta, u"https://videos.example.com/a"_s).isEmpty());
	COMPROBAR(estado(sinHerramienta) == Descarga::Estado::Fallo);
	d.rutas = [&falso] { return RutasDescarga{falso, {}, {}}; };
	COMPROBAR(!d.agregar(QUuid::createUuid(), u"http://127.0.0.1/x"_s).isEmpty());

	const QUuid bien = QUuid::createUuid(), mal = QUuid::createUuid(), lento = QUuid::createUuid(),
				cola = QUuid::createUuid();
	d.agregar(bien, u"https://videos.example.com/ok"_s);
	d.agregar(mal, u"https://videos.example.com/falla"_s);
	d.agregar(lento, u"https://videos.example.com/lento"_s);
	d.agregar(cola, u"https://videos.example.com/ok2"_s);
	// De una en una: las demás esperan.
	COMPROBAR(estado(mal) == Descarga::Estado::EnCola && estado(cola) == Descarga::Estado::EnCola);
	COMPROBAR(llega([&] { return estado(lento) == Descarga::Estado::Bajando && d.buscar(lento)->avance.total; }, 15000));
	COMPROBAR(estado(bien) == Descarga::Estado::Lista && listas.size() == 1);
	COMPROBAR(QFile::exists(listas.value(0).archivo) && listas.value(0).titulo.startsWith(u"Video de ensayo"_s));
	COMPROBAR(estado(mal) == Descarga::Estado::Fallo && d.buscar(mal)->error.contains(u"privado"_s));
	COMPROBAR(d.buscar(lento)->avance.porcentaje() == 25);
	COMPROBAR(leer(carpeta + u"/pedido.txt"_s).startsWith("--ignore-config\n"));
	// Cancelar cierra el proceso, borra lo que dejó a medias y sigue con la cola.
	const auto aMedias = [&] { return QDir(carpeta).entryList({u"*.part"_s}, QDir::Files).size(); };
	COMPROBAR(llega([&] { return aMedias() == 1; }));
	QElapsedTimer t;
	t.start();
	d.cancelar(lento);
	COMPROBAR(t.elapsed() < 4000 && estado(lento) == Descarga::Estado::Cancelada && aMedias() == 0);
	COMPROBAR(llega([&] { return estado(cola) == Descarga::Estado::Lista; }, 15000));
	d.reintentar(mal);
	COMPROBAR(llega([&] { return estado(mal) == Descarga::Estado::Fallo && !d.ocupado(); }, 15000));
	libre = 1000;
	d.reintentar(mal);
	COMPROBAR(d.buscar(mal)->error.contains(u"espacio"_s));
}

// ---- Las actualizaciones ------------------------------------------------------

void probarHerramientas(const QString &base)
{
	const QByteArray programa = "MZ yt-dlp de ensayo";
	const QByteArray suma = QCryptographicHash::hash(programa, QCryptographicHash::Sha256).toHex();
	// El ZIP de Deno, hecho con el «tar» de Windows.
	const QString deZip = base + u"/dezip"_s;
	QDir().mkpath(deZip);
	escribir(deZip + u"/deno.exe"_s, "MZ deno de ensayo");
	QProcess tar;
	tar.setWorkingDirectory(deZip);
	tar.start(qEnvironmentVariable("SystemRoot") + u"/System32/tar.exe"_s,
			  {u"-a"_s, u"-cf"_s, u"deno.zip"_s, u"deno.exe"_s});
	COMPROBAR(tar.waitForFinished(20000) && tar.exitCode() == 0);
	const QByteArray zip = leer(deZip + u"/deno.zip"_s);
	QByteArray sumaPublicada = suma;
	QByteArray servido = programa;

	QTcpServer github;
	COMPROBAR(github.listen(QHostAddress::LocalHost, 0));
	const QString raiz = u"http://127.0.0.1:%1/"_s.arg(github.serverPort());
	QObject::connect(&github, &QTcpServer::newConnection, [&] {
		QTcpSocket *s = github.nextPendingConnection();
		QObject::connect(s, &QTcpSocket::readyRead, s, [&, s] {
			const QByteArray ruta = s->readAll().split(' ').value(1);
			const auto publicacion = [&](const char *version, const char *archivo, const QByteArray &suma) {
				return QJsonDocument(QJsonObject{
										 {u"tag_name"_s, QString::fromLatin1(version)},
										 {u"assets"_s, QJsonArray{QJsonObject{
														   {u"name"_s, QString::fromLatin1(archivo)},
														   {u"size"_s, 10},
														   {u"digest"_s, u"sha256:"_s + QString::fromLatin1(suma)},
														   {u"browser_download_url"_s,
															raiz + u"bajar/"_s + QString::fromLatin1(archivo)}}}}})
					.toJson();
			};
			QByteArray cuerpo;
			if (ruta.contains("yt-dlp/yt-dlp"))
				cuerpo = publicacion("2030.01.01", "yt-dlp.exe", suma);
			else if (ruta.contains("denoland/deno"))
				cuerpo = publicacion("v9.0.0", "deno-x86_64-pc-windows-msvc.zip",
									 QCryptographicHash::hash(zip, QCryptographicHash::Sha256).toHex());
			else if (ruta.endsWith("SHA2-256SUMS"))
				cuerpo = sumaPublicada + "  yt-dlp.exe\n";
			else if (ruta.endsWith("yt-dlp.exe"))
				cuerpo = servido;
			else if (ruta.endsWith(".zip"))
				cuerpo = zip;
			s->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " + QByteArray::number(cuerpo.size()) +
					 "\r\n\r\n" + cuerpo);
			s->disconnectFromHost();
		});
	});

	const QString carpeta = base + u"/herramientas"_s;
	Herramientas h(carpeta);
	h.api = QUrl(raiz + u"repos/"_s);
	bool alAire = false;
	h.ocupado = [&alAire] { return alAire; };
	const auto instalar = [&h] {
		std::optional<QString> resultado;
		h.instalar([](const QString &) {}, [&resultado](const QString &e) { resultado = e; });
		COMPROBAR(llega([&] { return resultado.has_value(); }, 30000));
		return resultado.value_or(u"no terminó"_s);
	};
	alAire = true;
	COMPROBAR(instalar().contains(u"transmite"_s) && h.ytdlp().isEmpty());
	alAire = false;
	// Lo descargado no coincide con lo publicado.
	servido = "MZ otra cosa metida en medio";
	COMPROBAR(instalar().contains(u"SHA-256"_s) && h.ytdlp().isEmpty());
	servido = programa;
	// La lista de sumas dice otra cosa que la API.
	sumaPublicada = QByteArray(64, '0');
	COMPROBAR(instalar().contains(u"SHA-256"_s) && h.ytdlp().isEmpty());
	sumaPublicada = suma;
	COMPROBAR(instalar().isEmpty());
	COMPROBAR(leer(h.ytdlp()) == programa && leer(h.deno()) == "MZ deno de ensayo");
	COMPROBAR(h.versionInstalada(u"yt-dlp"_s) == u"2030.01.01"_s);
	std::optional<QString> nuevo;
	h.revisar([&nuevo](const QString &n, const QString &) { nuevo = n; });
	COMPROBAR(llega([&] { return nuevo.has_value(); }) && nuevo->isEmpty());
	// Fuera de GitHub no se descarga.
	Herramientas fuera(base + u"/otras"_s);
	fuera.api = QUrl(u"https://api.github.com/repos/"_s);
	COMPROBAR(leerPublicacion("{}", u"yt-dlp.exe"_s) == std::nullopt);
}

} // namespace

int main(int argc, char *argv[])
{
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	QCoreApplication app(argc, argv);
	std::thread([] {
		std::this_thread::sleep_for(std::chrono::seconds(100));
		std::printf("La prueba no termina; la última comprobación fue la de la línea %d\n", ultimaLinea.load());
		std::_Exit(4);
	}).detach();
	QTemporaryDir temporal;
	const QString base = temporal.path();
	probarQr();
	probarAccesos();
	probarEnlaces();
	probarImagenesYRecibidos(base);
	probarDescarga();
	probarServidor(base);
	probarVentanaOcupada(base);
	probarProxy();
	probarDescargador(base);
	probarHerramientas(base);
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
