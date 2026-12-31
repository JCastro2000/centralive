// El canal de YouTube sin ventanas: horarios, miniaturas, la entrada con Google y lo que
// se escribe (y lo que no) contra un YouTube fingido en 127.0.0.1. No sale nada del PC.

#include "comun.h"
#include "youtube_falso.h"

#include "canal_youtube.h"
#include "clave.h"
#include "imagen_camara.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QImage>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QRandomGenerator>
#include <QThread>
#include <QTimeZone>

#include <memory>

namespace {

QStringList registro;

void anotarRegistro(QtMsgType, const QMessageLogContext &, const QString &texto)
{
	registro.append(texto);
}

void esperar(int ms)
{
	QElapsedTimer t;
	t.start();
	do {
		QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
		QThread::msleep(2);
	} while (t.elapsed() < ms);
}

template<class F> bool llega(F condicion, int ms = 4000)
{
	QElapsedTimer t;
	t.start();
	while (!condicion()) {
		if (t.elapsed() > ms)
			return false;
		esperar(10);
	}
	return true;
}

const QTimeZone santiago("America/Santiago");

QDateTime el(int ano, int mes, int dia, int hora, int minuto = 0)
{
	return QDateTime(QDate(ano, mes, dia), QTime(hora, minuto), santiago);
}

const QByteArray clienteJson = R"({"installed":{"client_id":"cliente-de-prueba.apps.googleusercontent.com",)"
							   R"("client_secret":"secreto-del-cliente","auth_uri":"https://malo.example/auth"}})";
const QString claveDeEmision = u"clave-de-emision-secreta"_s;

QString pintar(const QString &ruta, int w, int h, const QColor &color = Qt::darkCyan)
{
	QImage i(w, h, QImage::Format_RGB32);
	i.fill(color);
	COMPROBAR(i.save(ruta));
	return ruta;
}

// Sábado 2 de enero de 2027, 9:12, con los tres programas listos y el canal conectado.
struct Mundo {
	QTemporaryDir carpeta;
	YoutubeFalso yt;
	QDateTime reloj = el(2027, 1, 2, 9, 12);
	QString clave = claveDeEmision;
	QNetworkAccessManager navegador;
	std::unique_ptr<CanalYoutube> canal;
	QList<QUrl> abiertas;
	// Qué hace el navegador con la página de Google.
	std::function<void(const QUrl &)> alAbrir;

	Mundo()
	{
		yt.flujos = {{u"flujo-0"_s, u"otra-clave"_s}, {u"flujo-1"_s, claveDeEmision}};
		alAbrir = [this](const QUrl &url) { volver(url); };
		crear();
	}

	void crear()
	{
		EntornoCanal e;
		e.carpeta = carpeta.path();
		e.ahora = [this] { return reloj; };
		e.clave = [this] { return clave; };
		e.cifrar = cifrarTexto;
		e.descifrar = descifrarTexto;
		e.abrirNavegador = [this](const QUrl &url) {
			abiertas.append(url);
			if (alAbrir)
				alAbrir(url);
			return true;
		};
		e.direcciones = DireccionesYoutube::bajo(yt.base());
		canal.reset();
		canal = std::make_unique<CanalYoutube>(std::move(e));
		canal->youtube().esperas = {15, 15, 15};
		canal->youtube().limiteMs = 700;
		canal->youtube().subidaMs = 700;
		canal->esperaReintentoMs = 100;
		canal->limiteEmisionMs = 1500;
		canal->esperaEnVivoMs = 100;
	}

	// La vuelta del navegador, con el «state» que se quiera.
	void volver(const QUrl &url, const QString &estado = {}, const QString &extra = u"code=codigo-bueno"_s)
	{
		const QUrlQuery q(url);
		yt.desafio = q.queryItemValue(u"code_challenge"_s, QUrl::FullyDecoded).toLatin1();
		yt.redireccion = q.queryItemValue(u"redirect_uri"_s, QUrl::FullyDecoded);
		const QString state = estado.isEmpty() ? q.queryItemValue(u"state"_s, QUrl::FullyDecoded) : estado;
		navegador.get(QNetworkRequest(QUrl(yt.redireccion + u"/?"_s + extra + u"&state="_s + state)));
	}

	QString conectar()
	{
		COMPROBAR(canal->importarCliente(clienteJson).isEmpty());
		std::optional<QString> motivo;
		canal->conectar([&motivo](const QString &m) { motivo = m; });
		COMPROBAR(llega([&] { return motivo.has_value(); }));
		return motivo.value_or(u"sin respuesta"_s);
	}

	void programas()
	{
		Canal::Ajustes a = canal->ajustes();
		const QStringList nombres{u"Mañana"_s, u"Tarde"_s, u"Oración"_s};
		for (int i = 0; i < 3; ++i) {
			QString motivo;
			a.programas[i].nombre = nombres.at(i);
			a.programas[i].miniatura = canal->importarMiniatura(
				pintar(carpeta.path() + u"/m%1.png"_s.arg(i), 1280, 720, QColor::fromHsv(i * 90, 200, 200)), &motivo);
			COMPROBAR(!a.programas[i].miniatura.isEmpty());
		}
		COMPROBAR(canal->ponerAjustes(a).isEmpty());
	}

	// Conectado, con programas y sin haber preparado nada todavía.
	void listo()
	{
		COMPROBAR(conectar().isEmpty());
		programas();
	}

	bool quieto(int ms = 6000)
	{
		esperar(20);
		return llega([&] { return !canal->trabajando(); }, ms);
	}

	void preparar()
	{
		if (canal->iniciado())
			canal->revisar();
		else
			canal->iniciar();
		COMPROBAR(quieto());
	}

	// «Transmitir»: se espera a que el canal dé paso y se avisa de que ya se emite.
	// Devuelve lo que tardó en dar paso.
	qint64 emitir()
	{
		int pasos = 0;
		QElapsedTimer t;
		t.start();
		canal->antesDeEmitir([&pasos] { ++pasos; });
		COMPROBAR(llega([&] { return pasos > 0; }, 6000));
		const qint64 tardo = t.elapsed();
		canal->emisionEmpezada();
		esperar(20);
		COMPROBAR(pasos == 1);
		return tardo;
	}

	int cuantas(const QString &que) const
	{
		return int(std::ranges::count_if(yt.escrituras, [&](const QString &e) { return e.startsWith(que); }));
	}
	int pedidas(const QString &que) const
	{
		return int(std::ranges::count_if(yt.peticiones, [&](const QString &e) { return e.contains(que); }));
	}
	bool hecho() const
	{
		return canal->pasoTitulo().estado == PasoCanal::Estado::Hecho &&
			   canal->pasoMiniatura().estado == PasoCanal::Estado::Hecho;
	}
};

const QString esperado = u"Mañana - 02-01-2027"_s;

// ---- Cuentas sin red -----------------------------------------------------------

void probarTitulos()
{
	const QDate d(2027, 1, 2);
	COMPROBAR(Canal::titulo(u"{programa} - {fecha}"_s, u"Culto"_s, d, u"dd-MM-yyyy"_s) == u"Culto - 02-01-2027"_s);
	COMPROBAR(Canal::titulo(u"{programa} - {fecha}"_s, u"Culto"_s, d, u"d 'de' MMMM 'de' yyyy"_s) ==
			  u"Culto - 2 de enero de 2027"_s);
	COMPROBAR(Canal::titulo(u"{programa}, {fecha}"_s, u"{fecha}"_s, d, u"yyyy-MM-dd"_s) == u"{fecha}, 2027-01-02"_s);
	COMPROBAR(Canal::revisarTitulo(u"Bien"_s).isEmpty());
	COMPROBAR(!Canal::revisarTitulo(u"  "_s).isEmpty());
	COMPROBAR(!Canal::revisarTitulo(u"a <b"_s).isEmpty() && !Canal::revisarTitulo(u"a> b"_s).isEmpty());
	COMPROBAR(Canal::revisarTitulo(QString(100, u'ñ')).isEmpty());
	COMPROBAR(!Canal::revisarTitulo(QString(101, u'ñ')).isEmpty());
	const Canal::Ajustes a = Canal::Ajustes::deFabrica();
	COMPROBAR(a.programas.size() == 3 && !a.preparar && !a.programas[0].completo());
	COMPROBAR(Canal::etiqueta(a.programas[0]) == u"Sábado en la mañana"_s);
	COMPROBAR(Canal::etiqueta(a.programas[1]) == u"Sábado en la tarde"_s);
	COMPROBAR(Canal::etiqueta(a.programas[2]) == u"Miércoles en la tarde"_s);
	COMPROBAR(Canal::Ajustes::deJson(a.aJson()) == a);
}

Canal::Ajustes completos()
{
	Canal::Ajustes a = Canal::Ajustes::deFabrica();
	for (Canal::Programa &p : a.programas) {
		p.nombre = p.id;
		p.miniatura = u"x.jpg"_s;
	}
	return a;
}

void probarHorarios()
{
	Canal::Ajustes a = completos();
	const auto toca = [&a](const QDateTime &t) {
		const auto o = Canal::enHorario(a, t);
		return o ? o->programa : QString();
	};
	// Los bordes: tres horas antes y dos después.
	COMPROBAR(toca(el(2027, 1, 2, 6, 59)).isEmpty());
	COMPROBAR(toca(el(2027, 1, 2, 7, 0)) == u"sabado-manana"_s);
	COMPROBAR(toca(el(2027, 1, 2, 12, 0)) == u"sabado-manana"_s);
	COMPROBAR(toca(el(2027, 1, 2, 12, 1)).isEmpty());
	COMPROBAR(toca(el(2027, 1, 2, 14, 0)) == u"sabado-tarde"_s);
	COMPROBAR(toca(el(2027, 1, 1, 10, 0)).isEmpty());
	COMPROBAR(toca(el(2027, 1, 6, 19, 30)) == u"miercoles-tarde"_s);
	// Sin nombre o miniatura no cuenta.
	a.programas[0].miniatura.clear();
	COMPROBAR(toca(el(2027, 1, 2, 10, 0)).isEmpty() && Canal::hoyToca(a, el(2027, 1, 2, 10, 0)));
	a = completos();
	// Si se cruzan, el de hora más próxima.
	a.programas[1].hora = {11, 30};
	COMPROBAR(toca(el(2027, 1, 2, 10, 30)) == u"sabado-manana"_s);
	COMPROBAR(toca(el(2027, 1, 2, 11, 0)) == u"sabado-tarde"_s);
	// Medianoche: la fecha del título es la del culto.
	a = completos();
	a.programas[0].hora = {23, 0};
	auto o = Canal::enHorario(a, el(2027, 1, 3, 0, 30));
	COMPROBAR(o && o->fecha == QDate(2027, 1, 2));
	a.programas[0].hora = {1, 0};
	o = Canal::enHorario(a, el(2027, 1, 1, 22, 30));
	COMPROBAR(o && o->fecha == QDate(2027, 1, 2));
	// Cambio de hora en Chile: en septiembre las 00:00 del domingo no existen.
	a = completos();
	a.programas[0].dia = 7;
	a.programas[0].hora = {0, 30};
	const QDate salto = QDate(2027, 9, 5);
	const Canal::Ocurrencia s = Canal::ocurrencia(a.programas[0], salto, el(2027, 9, 4, 20));
	COMPROBAR(s.inicio.isValid() && s.desde.secsTo(s.inicio) == 3 * 3600);
	COMPROBAR(toca(el(2027, 9, 4, 22, 0)) == u"sabado-manana"_s);
	// Y en abril, cuando se atrasa, la ventana sigue siendo de horas de verdad.
	a = completos();
	const Canal::Ocurrencia abril = Canal::ocurrencia(a.programas[0], QDate(2027, 4, 3), el(2027, 4, 3, 1));
	COMPROBAR(abril.desde.secsTo(abril.hasta) == 5 * 3600);
	const auto sig = Canal::siguiente(completos(), el(2027, 1, 2, 12, 30));
	COMPROBAR(sig && sig->programa == u"sabado-tarde"_s);
}

void probarEleccion()
{
	const Canal::Ajustes a = completos();
	const Canal::Ocurrencia oc = *Canal::enHorario(a, el(2027, 1, 2, 9));
	const auto t = [](const char *id, const QDateTime &inicio, const char *flujo = "f",
					  const char *estado = "ready") {
		Canal::Transmision x;
		x.id = QString::fromLatin1(id);
		x.inicio = inicio;
		x.flujo = QString::fromLatin1(flujo);
		x.estado = QString::fromLatin1(estado);
		return x;
	};
	const auto elegir = [&](const QList<Canal::Transmision> &l) {
		return Canal::elegirTransmision(l, u"f"_s, oc, Canal::cercanas(a, el(2027, 1, 2, 9)));
	};
	using Tipo = Canal::Eleccion::Tipo;
	COMPROBAR(elegir({t("a", el(2027, 1, 2, 10))}).tipo == Tipo::Una);
	// Otro flujo, terminada, en vivo, otro día o fuera del horario: ninguna.
	COMPROBAR(elegir({t("a", el(2027, 1, 2, 10), "g")}).tipo == Tipo::Ninguna);
	COMPROBAR(elegir({t("a", el(2027, 1, 2, 10), "f", "complete")}).tipo == Tipo::Ninguna);
	COMPROBAR(elegir({t("a", el(2027, 1, 2, 10), "f", "live")}).tipo == Tipo::Ninguna);
	COMPROBAR(elegir({t("a", el(2027, 1, 9, 10))}).tipo == Tipo::Ninguna);
	COMPROBAR(elegir({t("a", el(2027, 1, 2, 17))}).tipo == Tipo::Ninguna);
	const auto cerca = elegir({t("a", el(2027, 1, 2, 11, 30)), t("b", el(2027, 1, 2, 10, 5))});
	COMPROBAR(cerca.tipo == Tipo::Una && cerca.candidatas.first().id == u"b"_s);
	const auto duda = elegir({t("a", el(2027, 1, 2, 10)), t("b", el(2027, 1, 2, 10, 10))});
	COMPROBAR(duda.tipo == Tipo::Dudosa && duda.candidatas.size() == 2);
	COMPROBAR(Canal::elegirTransmision({t("a", el(2027, 1, 2, 10))}, {}, oc, {}).tipo == Tipo::Ninguna);
}

void probarRespeto()
{
	Canal::Recuerdo r;
	using A = Canal::Accion;
	COMPROBAR(Canal::queHacerConElTitulo(r, u"viejo"_s, u"nuevo"_s) == A::Escribir);
	COMPROBAR(Canal::queHacerConElTitulo(r, u"nuevo"_s, u"nuevo"_s) == A::YaEsta);
	r.tituloAntes = u"viejo"_s;
	r.tituloEnviado = u"nuevo"_s;
	COMPROBAR(Canal::queHacerConElTitulo(r, u"viejo"_s, u"nuevo"_s) == A::Escribir);
	COMPROBAR(Canal::queHacerConElTitulo(r, u"suyo"_s, u"nuevo"_s) == A::Respetar);
	r.tituloPuesto = u"nuevo"_s;
	COMPROBAR(Canal::queHacerConElTitulo(r, u"viejo"_s, u"nuevo"_s) == A::Respetar);
	COMPROBAR(Canal::queHacerConElTitulo(r, u"nuevo"_s, u"otro formato"_s) == A::Escribir);
}

void probarImagenDeCamara()
{
	using E = ImagenCamara::Estado;
	ImagenCamara c;
	c.muestra(0, false, 0, 0, 0);
	COMPROBAR(c.estado() == E::Comprobando);
	c.muestra(7000, false, 0, 0, 0);
	COMPROBAR(c.estado() == E::Sin);
	c.muestra(8000, true, 1, 90, 200);
	c.muestra(9000, true, 2, 90, 200);
	COMPROBAR(c.estado() == E::Bien);
	c.muestra(12000, true, 2, 90, 200);
	COMPROBAR(c.estado() == E::Bien);
	c.muestra(15000, true, 2, 90, 200);
	COMPROBAR(c.estado() == E::Congelada);
	c.muestra(16000, true, 3, 90, 200);
	COMPROBAR(c.estado() == E::Bien);
	c.muestra(17000, true, 4, 2, 10);
	COMPROBAR(c.estado() == E::Negro);
}

// ---- Miniaturas ----------------------------------------------------------------

QImage ruido(int w, int h)
{
	QImage i(w, h, QImage::Format_RGB32);
	QRandomGenerator azar(7);
	for (int y = 0; y < h; ++y)
		for (QRgb *p = reinterpret_cast<QRgb *>(i.scanLine(y)), *fin = p + w; p < fin; ++p)
			*p = 0xff000000 | azar.generate();
	return i;
}

// El mismo JPG con relleno en segmentos de comentario hasta pesar justo «bytes».
QByteArray rellenar(QByteArray jpg, qint64 bytes)
{
	while (jpg.size() < bytes) {
		qint64 falta = bytes - jpg.size();
		qint64 trozo = std::min<qint64>(falta, 60000);
		if (falta - trozo > 0 && falta - trozo < 4)
			trozo -= 4;
		QByteArray s("\xFF\xFE", 2);
		const int largo = int(trozo) - 2;
		s += char(largo >> 8);
		s += char(largo & 0xFF);
		s += QByteArray(largo - 2, 'x');
		jpg.insert(2, s);
	}
	return jpg;
}

QByteArray conOrientacion(const QByteArray &jpg, char orientacion)
{
	QByteArray exif("Exif\0\0II\x2A\0\x08\0\0\0\x01\0\x12\x01\x03\0\x01\0\0\0", 24);
	exif += orientacion;
	exif += QByteArray(7, '\0');
	QByteArray s("\xFF\xE1", 2);
	s += char((exif.size() + 2) >> 8);
	s += char((exif.size() + 2) & 0xFF);
	return QByteArray(jpg).insert(2, s + exif);
}

QByteArray comoArchivo(const QImage &i, const char *formato, int calidad = 90)
{
	QByteArray b;
	QBuffer q(&b);
	q.open(QIODevice::WriteOnly);
	COMPROBAR(i.save(&q, formato, calidad));
	return b;
}

QImage abrir(const QByteArray &datos)
{
	return QImage::fromData(datos);
}

void probarMiniaturas()
{
	QTemporaryDir t;
	int n = 0;
	QString ultima;
	const auto hacer = [&](const QByteArray &bytes, const Encuadre &e = {}) {
		ultima = t.path() + u"/o%1.img"_s.arg(++n);
		escribir(ultima, bytes);
		const QByteArray antes = QCryptographicHash::hash(leer(ultima), QCryptographicHash::Sha256);
		const MiniaturaLeida l = leerMiniatura(ultima);
		const MiniaturaHecha h = l.motivo.isEmpty() ? hacerMiniatura(l, e) : MiniaturaHecha();
		// La original no se toca.
		COMPROBAR(QCryptographicHash::hash(leer(ultima), QCryptographicHash::Sha256) == antes);
		return std::pair(l, h);
	};
	QImage base(1280, 720, QImage::Format_RGB32);
	base.fill(QColor(30, 90, 140));
	const QByteArray chico = comoArchivo(base, "jpg");

	// Justo en el tope se usa tal cual; con un byte más, se ajusta.
	const QByteArray justo = rellenar(chico, LimitesMiniatura::bytes);
	COMPROBAR(justo.size() == 2'000'000);
	auto [l1, h1] = hacer(justo);
	COMPROBAR(l1.sirve && h1.datos == justo && h1.extension == u"jpg"_s);
	auto [l2, h2] = hacer(rellenar(chico, LimitesMiniatura::bytes + 1));
	COMPROBAR(!l2.sirve && h2.datos.size() <= LimitesMiniatura::bytes && h2.nota.startsWith(u"Ajustada: de 2,0 MB a "_s));
	COMPROBAR(abrir(h2.datos).size() == QSize(1280, 720));

	// 4K con mucho detalle: cabe, sin bajar de 1280x720.
	auto [l3, h3] = hacer(comoArchivo(ruido(3840, 2160), "jpg", 95));
	const QSize s3 = abrir(h3.datos).size();
	COMPROBAR(h3.datos.size() > 0 && h3.datos.size() <= LimitesMiniatura::bytes && s3.width() >= 1280);
	COMPROBAR(std::abs(s3.width() * 9 - s3.height() * 16) < 20);

	// Vertical: completa de fábrica, sin deformar; o recortada moviendo el encuadre.
	QImage alta(720, 1280, QImage::Format_RGB32);
	alta.fill(Qt::red);
	QPainter(&alta).fillRect(0, 640, 720, 640, Qt::green);
	const QByteArray vertical = comoArchivo(alta, "png");
	auto [l4, h4] = hacer(vertical);
	const QImage completa = abrir(h4.datos);
	COMPROBAR(!l4.apaisada && completa.width() * 9 / 16 == completa.height());
	// Cada nota dice lo que se hizo: este PNG pesa de más; en JPG, no.
	COMPROBAR(h4.nota.startsWith(u"Ajustada: de 2,8 MB a "_s));
	COMPROBAR(hacer(comoArchivo(alta, "jpg")).second.nota.startsWith(u"Ajustada solo la forma"_s));
	COMPROBAR(completa.pixelColor(completa.width() / 2, 20).red() > 200);
	COMPROBAR(completa.pixelColor(completa.width() / 2, completa.height() - 20).green() > 200);
	COMPROBAR(completa.pixelColor(10, completa.height() / 4).red() < 200); // El fondo, oscurecido.
	const QImage arriba = abrir(hacer(vertical, {true, 0.5, 0.0}).second.datos);
	const QImage abajo = abrir(hacer(vertical, {true, 0.5, 1.0}).second.datos);
	COMPROBAR(arriba.width() == 720 && arriba.pixelColor(360, 200).red() > 200);
	COMPROBAR(abajo.pixelColor(360, 200).green() > 200);

	// Transparente: rellena, sin canal alfa.
	QImage hueca(1280, 720, QImage::Format_ARGB32);
	hueca.fill(Qt::transparent);
	auto [l5, h5] = hacer(comoArchivo(hueca, "png"));
	COMPROBAR(l5.transparente && !l5.sirve && h5.extension == u"jpg"_s && abrir(h5.datos).pixelColor(5, 5).red() < 10);
	// Pequeña y transparente: solo se convierte.
	QImage menor(640, 360, QImage::Format_ARGB32);
	menor.fill(Qt::transparent);
	COMPROBAR(hacer(comoArchivo(menor, "png")).second.nota.startsWith(u"Convertida"_s));

	// Girada por EXIF: se endereza.
	QImage de_lado(720, 1280, QImage::Format_RGB32);
	de_lado.fill(Qt::blue);
	auto [l6, h6] = hacer(conOrientacion(comoArchivo(de_lado, "jpg"), 6));
	COMPROBAR(!l6.sirve && l6.imagen.size() == QSize(1280, 720) && abrir(h6.datos).size() == QSize(1280, 720));

	// Dañada o cortada: no se acepta a medias.
	for (const QByteArray &mala : {QByteArray("no soy una imagen"), chico.left(chico.size() / 2),
								   comoArchivo(base, "png").left(200), QByteArray()}) {
		auto [l, h] = hacer(mala);
		COMPROBAR(!l.motivo.isEmpty() && h.datos.isEmpty());
	}
	// Pequeña: se avisa y se deja.
	auto [l7, h7] = hacer(comoArchivo(base.scaled(320, 180), "jpg"));
	COMPROBAR(l7.motivo.isEmpty() && !l7.aviso.isEmpty() && !h7.datos.isEmpty());
	// Otros formatos se pasan a JPG.
	for (const char *f : {"bmp", "webp"}) {
		auto [l, h] = hacer(comoArchivo(base, f));
		COMPROBAR(l.motivo.isEmpty() && !l.sirve && h.extension == u"jpg"_s);
	}
}

// ---- La entrada ------------------------------------------------------------------

void probarEntrada()
{
	Mundo m;
	COMPROBAR(!m.canal->importarCliente(R"({"web":{"client_id":"a","client_secret":"b"}})").isEmpty());
	COMPROBAR(!m.canal->importarCliente("basura").isEmpty() && !m.canal->hayCliente());

	// Un «state» que no es el de esta vez no vale; el bueno, después, sí.
	bool malo = false;
	m.alAbrir = [&](const QUrl &url) {
		m.volver(url, u"otro"_s);
		QTimer::singleShot(150, &m.navegador, [&, url] {
			malo = !m.canal->conectado() && m.yt.formularios.isEmpty();
			m.volver(url);
		});
	};
	COMPROBAR(m.conectar().isEmpty() && malo && m.canal->conectado());
	const QUrlQuery q(m.abiertas.last());
	COMPROBAR(m.abiertas.last().toString().startsWith(m.yt.base())); // No la dirección del archivo.
	COMPROBAR(q.queryItemValue(u"code_challenge_method"_s) == u"S256"_s);
	COMPROBAR(q.queryItemValue(u"scope"_s, QUrl::FullyDecoded) == u"https://www.googleapis.com/auth/youtube"_s);
	COMPROBAR(q.queryItemValue(u"redirect_uri"_s, QUrl::FullyDecoded).startsWith(u"http://127.0.0.1:"_s));
	COMPROBAR(m.canal->nombreCanal() == u"Canal de ejemplo"_s && m.canal->ajustes().preparar);
	// Nada en claro en el disco ni en lo escrito.
	QDirIterator archivos(m.carpeta.path(), QDir::Files, QDirIterator::Subdirectories);
	while (archivos.hasNext()) {
		const QByteArray dentro = leer(archivos.next());
		for (const char *secreto : {"secreto-del-cliente", "permiso-secreto", "acceso-secreto", "cliente-de-prueba",
									"clave-de-emision"})
			COMPROBAR(!dentro.contains(secreto));
	}
	// Se recuerda al volver a abrir.
	m.crear();
	COMPROBAR(m.canal->conectado() && m.canal->hayCliente() && m.canal->nombreCanal() == u"Canal de ejemplo"_s);
	COMPROBAR(m.canal->secretos().contains(u"secreto-del-cliente"_s));

	// Desconectar anula el permiso y lo borra todo.
	std::optional<QString> aviso;
	m.canal->desconectar([&](const QString &a) { aviso = a; });
	COMPROBAR(llega([&] { return aviso.has_value(); }) && aviso->isEmpty() && m.yt.anulado);
	COMPROBAR(!m.canal->conectado() && !m.canal->hayCliente() && !m.canal->ajustes().preparar);
	COMPROBAR(!QFile::exists(m.carpeta.path() + u"/canal/permiso.clave"_s) &&
			  !QFile::exists(m.carpeta.path() + u"/canal/cliente.clave"_s));
	COMPROBAR(m.yt.formularios.last().startsWith(u"token="_s));

	// Se dice que no.
	m.alAbrir = [&](const QUrl &url) { m.volver(url, {}, u"error=access_denied"_s); };
	COMPROBAR(!m.conectar().isEmpty() && !m.canal->conectado());
	// Sin canal en esa cuenta.
	m.alAbrir = [&](const QUrl &url) { m.volver(url); };
	m.yt.sinCanal = true;
	COMPROBAR(m.conectar().contains(u"canal"_s) && !m.canal->conectado());
	m.yt.sinCanal = false;

	// El puerto pedido, ocupado: se usa otro.
	QTcpServer ocupado;
	COMPROBAR(ocupado.listen(QHostAddress::LocalHost, 0));
	m.canal->youtube().puertoPedido = ocupado.serverPort();
	COMPROBAR(m.conectar().isEmpty());
	COMPROBAR(!m.abiertas.last().toString().contains(u"127.0.0.1%3A%1&"_s.arg(ocupado.serverPort())));

	// Pasa el tiempo sin que nadie vuelva.
	std::optional<QString> tarde;
	m.canal->youtube().entrar([](const QUrl &) { return true; }, 100, [&](const QString &x) { tarde = x; });
	COMPROBAR(llega([&] { return tarde.has_value(); }) && !tarde->isEmpty() && !m.canal->youtube().entrando());
}

// ---- Lo que se escribe ------------------------------------------------------------

void probarPrepara()
{
	Mundo m;
	m.listo();
	const QString id = m.yt.agregar(el(2027, 1, 2, 10), u"El de la semana pasada"_s);
	m.yt.video(id)->descripcion = u"La descripción de siempre"_s;
	m.yt.video(id)->categoria = u"22"_s;
	// Sin iniciar (el ejemplo, las capturas) no se escribe nada.
	m.canal->revisar();
	m.canal->tic();
	esperar(150);
	COMPROBAR(m.yt.escrituras.isEmpty() && m.pedidas(u"liveStreams"_s) == 0);
	m.preparar();
	COMPROBAR(m.hecho());
	COMPROBAR(m.yt.video(id)->titulo == esperado);
	COMPROBAR(m.yt.video(id)->descripcion == u"La descripción de siempre"_s && m.yt.video(id)->categoria == u"22"_s);
	COMPROBAR(m.yt.video(id)->inicio == el(2027, 1, 2, 10) && m.yt.video(id)->tipo == "image/png");
	COMPROBAR(m.yt.escrituras == QStringList({u"PUT "_s + id, u"thumb "_s + id}));
	COMPROBAR(m.canal->pasoTitulo().texto == u"Cambiado a las 9:12. Antes: «El de la semana pasada»"_s);
	// Todo puesto: volver a mirar no escribe, ni al reabrir.
	m.preparar();
	m.crear();
	m.preparar();
	COMPROBAR(m.yt.escrituras.size() == 2 && m.hecho());
	// Lo cambiado a mano en YouTube se respeta, también al reabrir.
	m.yt.video(id)->titulo = u"Lo que puso el pastor"_s;
	m.preparar();
	m.crear();
	m.preparar();
	COMPROBAR(m.yt.escrituras.size() == 2 && m.yt.video(id)->titulo == u"Lo que puso el pastor"_s);
	COMPROBAR(m.canal->pasoTitulo().texto.contains(u"Se respeta"_s));
	// Pedido desde el programa, sí se cambia; vale solo para esta.
	COMPROBAR(m.canal->editarTitulo(u"Especial de hoy"_s).isEmpty());
	COMPROBAR(m.quieto() && m.yt.video(id)->titulo == u"Especial de hoy"_s);
	COMPROBAR(!m.canal->editarTitulo(u"a<b"_s).isEmpty());
	QString motivo;
	const QString otra = m.canal->importarMiniatura(pintar(m.carpeta.path() + u"/otra.png"_s, 1280, 720, Qt::black), &motivo);
	COMPROBAR(m.canal->otraMiniatura(otra).isEmpty() && m.quieto() && m.cuantas(u"thumb"_s) == 2);
	// La semana siguiente vuelve el título de siempre.
	m.reloj = el(2027, 1, 9, 9);
	const QString siguiente = m.yt.agregar(el(2027, 1, 9, 10));
	m.canal->tic();
	COMPROBAR(m.quieto() && m.yt.video(siguiente)->titulo == u"Mañana - 09-01-2027"_s);
	COMPROBAR(registro.filter(u"secret"_s).isEmpty() && registro.filter(claveDeEmision).isEmpty());
}

void probarNoTocar()
{
	Mundo m;
	m.listo();
	const QString otroFlujo = m.yt.agregar(el(2027, 1, 2, 10), u"De otra clave"_s, u"flujo-0"_s);
	const QString otroDia = m.yt.agregar(el(2027, 1, 9, 10), u"La del sábado que viene"_s);
	const QString terminada = m.yt.agregar(el(2027, 1, 2, 10), u"Ya pasó"_s, u"flujo-1"_s, u"complete"_s);
	const QString tarde = m.yt.agregar(el(2027, 1, 2, 17), u"La de la tarde"_s);
	m.preparar();
	COMPROBAR(m.yt.escrituras.isEmpty() && m.canal->juntas().size() == 2);
	// En vivo: nunca sola.
	const QString viva = m.yt.agregar(el(2027, 1, 2, 10), u"En directo"_s, u"flujo-1"_s, u"live"_s);
	m.preparar();
	COMPROBAR(m.yt.escrituras.isEmpty() && m.canal->enVivo() && !m.canal->puedeCrear());
	COMPROBAR(m.canal->pasoTitulo().estado == PasoCanal::Estado::Atencion);
	// Confirmado, sí.
	m.canal->cambiarEnVivo();
	COMPROBAR(m.quieto() && m.yt.video(viva)->titulo == esperado);
	for (const QString &id : {otroFlujo, otroDia, terminada, tarde})
		COMPROBAR(!m.yt.escrituras.join(u' ').contains(id + u' ') && !m.yt.escrituras.join(u' ').endsWith(id));
}

void probarFueraDeHorario()
{
	Mundo m;
	m.listo();
	m.yt.agregar(el(2027, 1, 2, 10));
	m.reloj = el(2027, 1, 1, 10);
	m.preparar();
	COMPROBAR(m.yt.escrituras.isEmpty() && m.pedidas(u"liveStreams"_s) == 0);
	COMPROBAR(m.canal->pasoTitulo().estado == PasoCanal::Estado::NoAplica);
	// Apagado el interruptor, tampoco dentro del horario.
	m.reloj = el(2027, 1, 2, 9);
	Canal::Ajustes a = m.canal->ajustes();
	a.preparar = false;
	m.canal->ponerAjustes(a);
	m.preparar();
	COMPROBAR(m.yt.escrituras.isEmpty());
	// Con una clave que no es de este canal, nada.
	a.preparar = true;
	m.clave = u"una-clave-de-otro-sitio"_s;
	m.canal->ponerAjustes(a);
	m.preparar();
	COMPROBAR(m.yt.escrituras.isEmpty() && m.canal->pasoTitulo().texto.contains(u"clave"_s));
	// La ventana se cierra mientras YouTube tarda en contestar: no se escribe.
	m.clave = claveDeEmision;
	m.reloj = el(2027, 1, 2, 11, 59);
	m.yt.fallos = {{u"GET /youtube/v3/liveBroadcasts"_s, 200, {}, 1, false, 200}};
	m.canal->revisar();
	esperar(60);
	m.reloj = el(2027, 1, 2, 12, 5);
	COMPROBAR(m.quieto() && m.yt.escrituras.isEmpty());
	// Y si se cierra entre el título y la miniatura, la miniatura ya no se sube.
	m.reloj = el(2027, 1, 2, 11, 59);
	m.yt.fallos = {{u"PUT /youtube/v3/liveBroadcasts"_s, 200, {}, 1, false, 200}};
	m.canal->revisar();
	COMPROBAR(llega([&] { return m.cuantas(u"PUT"_s) == 1; }));
	m.reloj = el(2027, 1, 2, 12, 5);
	COMPROBAR(m.quieto() && m.cuantas(u"thumb"_s) == 0);
}

void probarElegir()
{
	Mundo m;
	m.listo();
	const QString a = m.yt.agregar(el(2027, 1, 2, 10), u"Una"_s);
	const QString b = m.yt.agregar(el(2027, 1, 2, 10), u"Otra"_s);
	m.preparar();
	COMPROBAR(m.yt.escrituras.isEmpty() && m.canal->candidatas().size() == 2 && !m.canal->puedeCrear());
	m.canal->elegir(b);
	COMPROBAR(m.quieto() && m.yt.video(b)->titulo == esperado && m.yt.video(a)->titulo == u"Una"_s);
}

void probarSinHora()
{
	const Canal::Ajustes a = completos();
	const Canal::Ocurrencia oc = *Canal::enHorario(a, el(2027, 1, 2, 9));
	const auto t = [](const QDateTime &inicio, const char *flujo = "f", const char *estado = "ready") {
		Canal::Transmision x;
		x.inicio = inicio;
		x.flujo = QString::fromLatin1(flujo);
		x.estado = QString::fromLatin1(estado);
		return x;
	};
	const auto elegir = [&](const QList<Canal::Transmision> &l) {
		return Canal::elegirTransmision(l, u"f"_s, oc, {}, el(2027, 1, 2, 9));
	};
	// Sin hora o pasada: se ofrecen, no se eligen. Las futuras, las de otro flujo,
	// terminadas o en vivo, ni se ofrecen.
	const auto e = elegir({t({}), t(el(2026, 12, 26, 10)), t(el(2027, 1, 9, 10)), t({}, "g"),
						   t({}, "f", "complete"), t({}, "f", "live")});
	COMPROBAR(e.tipo == Canal::Eleccion::Tipo::Ninguna && e.candidatas.isEmpty() && e.sueltas.size() == 2);
	// Habiendo una del horario, no se ofrece ninguna más.
	COMPROBAR(elegir({t(el(2027, 1, 2, 10)), t({})}).sueltas.isEmpty());

	Mundo m;
	m.listo();
	const QString vieja = m.yt.agregar(el(2026, 12, 26, 10), u"La de Navidad"_s);
	const QString ahora = m.yt.agregar(QDateTime(), u"Emitir ahora"_s);
	m.preparar();
	COMPROBAR(m.yt.escrituras.isEmpty() && m.canal->candidatas().size() == 2 && m.canal->puedeCrear());
	// Elegida la que no tiene hora, no se manda una hora vacía.
	m.canal->elegir(ahora);
	COMPROBAR(m.quieto() && m.hecho() && m.yt.video(ahora)->titulo == esperado);
	COMPROBAR(m.pedidas(u"PUT /youtube/v3/liveBroadcasts"_s) == 1 && m.yt.video(ahora)->inicio.isValid());
	// Sigue siendo la de este horario, aunque su hora no cuadre, también al reabrir.
	m.yt.video(ahora)->inicio = el(2026, 12, 20, 10);
	m.preparar();
	m.crear();
	m.preparar();
	COMPROBAR(m.hecho() && m.canal->candidatas().isEmpty() && m.cuantas(u"insert"_s) == 0 &&
			  m.cuantas(u"PUT"_s) == 1 && m.yt.video(vieja)->titulo == u"La de Navidad"_s);
	{
		// Si YouTube no admite la hora pasada, se manda otra, y el final detrás.
		Mundo n;
		n.listo();
		const QString id = n.yt.agregar(el(2026, 12, 26, 10));
		n.yt.video(id)->fin = el(2026, 12, 26, 11);
		n.preparar();
		n.yt.fallos = {{u"PUT /youtube/v3/liveBroadcasts"_s, 400, u"invalidScheduledStartTime"_s}};
		n.canal->elegir(id);
		COMPROBAR(n.quieto() && n.hecho() && n.yt.video(id)->inicio > n.reloj &&
				  n.yt.video(id)->fin > n.yt.video(id)->inicio);
	}
	{
		// Crear a mano sigue pudiéndose.
		Mundo n;
		n.listo();
		n.yt.agregar(QDateTime());
		n.preparar();
		n.canal->crearAunqueHaya();
		COMPROBAR(n.quieto() && n.cuantas(u"insert"_s) == 0);
		n.emitir();
		COMPROBAR(n.cuantas(u"insert"_s) == 1 && n.hecho() && n.cuantas(u"PUT"_s) == 0);
	}
}

void probarTituloAnterior()
{
	const QString suyo = u"El  que puso alguien"_s; // Con dos espacios: vuelve igual.
	Mundo m;
	m.listo();
	const QString id = m.yt.agregar(el(2027, 1, 2, 10), suyo);
	m.preparar();
	COMPROBAR(m.canal->tituloAnterior() == suyo);
	// Otro cambio del programa no lo pierde, ni cerrar y abrir.
	COMPROBAR(m.canal->editarTitulo(u"Uno de hoy"_s).isEmpty() && m.quieto());
	m.crear();
	m.preparar();
	COMPROBAR(m.canal->tituloAnterior() == suyo && m.canal->pasoTitulo().texto.contains(u"Antes: «"_s));
	m.canal->volverAlTituloAnterior();
	COMPROBAR(m.quieto() && m.yt.video(id)->titulo == suyo && m.canal->tituloAnterior().isEmpty());
	const int escritas = int(m.yt.escrituras.size());
	m.crear();
	m.preparar();
	COMPROBAR(m.yt.video(id)->titulo == suyo && m.yt.escrituras.size() == escritas &&
			  !m.canal->pasoTitulo().texto.contains(u"Antes"_s));
	// Era de esa transmisión: la que se cree después lleva el del programa.
	m.yt.videos.clear();
	m.preparar();
	m.emitir();
	COMPROBAR(m.yt.videos.size() == 1 && m.yt.videos.first().titulo == esperado);
	m.canal->emisionTerminada();
	{
		// Vacío no se ofrece.
		Mundo n;
		n.listo();
		n.yt.agregar(el(2027, 1, 2, 10), QString());
		n.preparar();
		COMPROBAR(n.hecho() && n.canal->tituloAnterior().isEmpty());
	}
	{
		// El que puso el propio programa al crearla, tampoco.
		Mundo n;
		n.listo();
		n.preparar();
		n.emitir();
		COMPROBAR(n.quieto() && n.canal->editarTitulo(u"Otro"_s).isEmpty() && n.quieto());
		COMPROBAR(n.cuantas(u"PUT"_s) == 1 && n.canal->tituloAnterior().isEmpty());
	}
}

// El caso de siempre: no hay nada en YouTube y se crea al pulsar «Transmitir».
void probarEmitir()
{
	Mundo m;
	static_assert(CanalYoutube::limiteDeFabricaMs == 8000);
	m.listo();
	m.preparar();
	// Al abrir no se crea nada, y no es un fallo.
	COMPROBAR(m.yt.escrituras.isEmpty() && m.hecho() && m.canal->enlace().isEmpty());
	COMPROBAR(m.canal->pasoTitulo().texto == u"Listo: se pondrá al transmitir"_s);
	m.emitir();
	COMPROBAR(m.cuantas(u"insert"_s) == 1 && m.cuantas(u"bind"_s) == 1 && m.cuantas(u"thumb"_s) == 1);
	const YoutubeFalso::Video v = m.yt.videos.first();
	COMPROBAR(v.titulo == esperado && v.flujo == u"flujo-1"_s && v.autoInicio && v.autoFin);
	COMPROBAR(v.privacidad == u"public"_s && std::abs(m.reloj.secsTo(v.inicio)) <= 60);
	COMPROBAR(m.yt.recibirSenal(m.reloj) == 1);
	COMPROBAR(llega([&] { return m.canal->pasoTitulo().texto.startsWith(u"Cambiado"_s); }));
	COMPROBAR(m.canal->enlace() == u"https://youtu.be/"_s + v.id);
	// Se corta y se vuelve a pulsar, o el programa se reinicia: la misma.
	m.canal->emisionTerminada();
	m.emitir();
	m.crear();
	m.preparar();
	m.emitir();
	esperar(250);
	COMPROBAR(m.cuantas(u"insert"_s) == 1 && m.yt.videos.size() == 1 && m.canal->enlace().endsWith(v.id));
	// La de hoy terminó y se vuelve a transmitir: otra, y antes se avisa.
	m.canal->emisionTerminada();
	m.yt.videos.first().estado = u"complete"_s;
	m.preparar();
	COMPROBAR(m.canal->pasoTitulo().texto.contains(u"se creará otra"_s));
	m.emitir();
	COMPROBAR(m.cuantas(u"insert"_s) == 2);
	// Por la tarde, con la misma clave, es otro directo.
	m.canal->emisionTerminada();
	m.yt.videos.last().estado = u"complete"_s;
	m.reloj = el(2027, 1, 2, 17);
	m.preparar();
	m.emitir();
	COMPROBAR(m.cuantas(u"insert"_s) == 3 && m.yt.videos.last().titulo == u"Tarde - 02-01-2027"_s);
	COMPROBAR(m.yt.recibirSenal(m.reloj) == 1);
}

void probarEmitirConFallos()
{
	{
		// YouTube lento: se transmite al cumplirse el límite; lo que llega tarde no
		// duplica, porque se termina usando esa misma.
		Mundo m;
		m.listo();
		m.preparar();
		m.canal->limiteEmisionMs = 250;
		m.canal->youtube().limiteMs = 3000;
		m.yt.fallos = {{u"POST /youtube/v3/liveBroadcasts"_s, 200, {}, 1, false, 700}};
		const qint64 tardo = m.emitir();
		COMPROBAR(tardo >= 240 && tardo < 600);
		COMPROBAR(llega([&] { return m.cuantas(u"bind"_s) == 1; }));
		COMPROBAR(m.yt.recibirSenal(m.reloj) == 1);
		COMPROBAR(llega([&] { return m.hecho() && m.cuantas(u"thumb"_s) == 1; }));
		COMPROBAR(m.cuantas(u"insert"_s) == 1);
	}
	{
		// Llega tarde y YouTube ya abrió la suya: la creada no se vincula.
		Mundo m;
		m.listo();
		m.preparar();
		m.canal->limiteEmisionMs = 250;
		m.canal->youtube().limiteMs = 3000;
		m.yt.fallos = {{u"POST /youtube/v3/liveBroadcasts"_s, 200, {}, 1, false, 700}};
		m.emitir();
		const QString suya = m.yt.agregar(m.reloj, u"Directo"_s, u"flujo-1"_s, u"live"_s);
		m.yt.video(suya)->empezo = m.reloj;
		COMPROBAR(llega([&] { return m.yt.video(suya)->titulo == esperado; }));
		esperar(900);
		COMPROBAR(m.cuantas(u"bind"_s) == 0 && m.cuantas(u"insert"_s) == 1);
		COMPROBAR(m.canal->enlace().endsWith(suya));
	}
	{
		// Caído del todo: se transmite igual, y al volver se le pone lo suyo al que
		// YouTube abrió, sin preguntar.
		Mundo m;
		m.listo();
		m.preparar();
		m.canal->limiteEmisionMs = 250;
		m.yt.fallos = {{u"/youtube/v3/"_s, 500, u"backendError"_s, 8}};
		COMPROBAR(m.emitir() < 600);
		const QString suya = m.yt.agregar(m.reloj, u"Directo"_s, u"flujo-1"_s, u"live"_s);
		m.yt.video(suya)->empezo = m.reloj;
		COMPROBAR(llega([&] { return m.yt.video(suya)->titulo == esperado && m.cuantas(u"thumb"_s) == 1; }, 6000));
		COMPROBAR(m.cuantas(u"insert"_s) == 0 && !m.canal->enVivo());
	}
	{
		// Caído al pulsar y sin que YouTube abra nada: se crea en cuanto vuelve.
		Mundo m;
		m.listo();
		m.preparar();
		m.yt.fallos = {{u"liveStreams"_s, 403, u"backendError"_s, 1}};
		m.emitir();
		COMPROBAR(llega([&] { return m.cuantas(u"bind"_s) == 1; }, 6000));
		COMPROBAR(m.cuantas(u"insert"_s) == 1);
	}
	{
		// La respuesta de crear se pierde: se usa esa, no otra.
		Mundo m;
		m.listo();
		m.preparar();
		m.yt.fallos = {{u"POST /youtube/v3/liveBroadcasts"_s, 0, {}, 1, true}};
		m.emitir();
		COMPROBAR(llega([&] { return m.cuantas(u"bind"_s) == 1; }, 6000));
		esperar(500);
		COMPROBAR(m.cuantas(u"insert"_s) == 1 && m.yt.videos.size() == 1);
	}
}

void probarEmitirSinTocar()
{
	Mundo m;
	m.listo();
	// Sin iniciar (el ejemplo, las capturas) transmitir no crea nada.
	COMPROBAR(!m.canal->necesitaPreparar());
	m.emitir();
	COMPROBAR(m.yt.peticiones.filter(u"liveBroadcasts"_s).isEmpty());
	m.canal->emisionTerminada();
	// Fuera de horario, apagado o sin clave: como siempre.
	m.reloj = el(2027, 1, 1, 10);
	m.preparar();
	COMPROBAR(!m.canal->necesitaPreparar());
	m.reloj = el(2027, 1, 2, 9);
	m.clave.clear();
	COMPROBAR(!m.canal->necesitaPreparar());
	m.clave = claveDeEmision;
	// «No crear».
	Canal::Ajustes a = m.canal->ajustes();
	a.alTransmitir = false;
	m.canal->ponerAjustes(a);
	m.preparar();
	COMPROBAR(m.canal->pasoTitulo().texto.contains(u"No crear"_s));
	m.emitir();
	esperar(500);
	COMPROBAR(m.yt.escrituras.isEmpty());
	m.canal->emisionTerminada();
	// Una que ya estaba en vivo de antes no es de esta emisión: no se toca.
	const QString vieja = m.yt.agregar(el(2027, 1, 2, 9), u"Otra cosa"_s, u"flujo-1"_s, u"live"_s);
	m.yt.video(vieja)->empezo = el(2027, 1, 2, 8);
	m.emitir();
	esperar(400);
	COMPROBAR(llega([&] { return m.canal->enVivo() && !m.canal->trabajando(); }));
	COMPROBAR(m.yt.escrituras.isEmpty());
}

void probarFallos()
{
	{
		Mundo m;
		m.listo();
		m.yt.agregar(el(2027, 1, 2, 10));
		m.yt.fallos = {{u"GET /youtube/v3/liveStreams"_s, 503, u"backendError"_s, 2},
					   {u"PUT"_s, 0, {}, 1, true},
					   {u"thumbnails"_s, 500, u"backendError"_s, 1}};
		m.preparar();
		COMPROBAR(m.hecho() && m.pedidas(u"liveStreams"_s) == 3 && m.cuantas(u"thumb"_s) == 1);
	}
	{
		// Cuota gastada: ni reintentos ni bucle.
		Mundo m;
		m.listo();
		m.yt.fallos = {{u"liveStreams"_s, 403, u"quotaExceeded"_s, 1000}};
		m.preparar();
		esperar(400);
		COMPROBAR(m.pedidas(u"liveStreams"_s) == 1 && m.canal->pasoTitulo().texto.contains(u"cuota"_s));
	}
	{
		// Caído del todo: se vuelve a intentar más tarde, y el título entra.
		Mundo m;
		m.listo();
		const QString id = m.yt.agregar(el(2027, 1, 2, 10));
		m.yt.fallos = {{u"liveStreams"_s, 500, u"backendError"_s, 4}};
		m.preparar();
		COMPROBAR(llega([&] { return m.yt.video(id)->titulo == esperado; }));
	}
	{
		// Permiso quitado desde Google: se dice y no se insiste.
		Mundo m;
		m.listo();
		m.yt.agregar(el(2027, 1, 2, 10));
		m.yt.anulado = true;
		m.preparar();
		const int antes = int(m.yt.peticiones.size());
		m.canal->revisar();
		m.canal->tic();
		esperar(300);
		COMPROBAR(m.canal->caducado() && !m.canal->conectado() && int(m.yt.peticiones.size()) == antes);
		COMPROBAR(m.canal->pasoPermiso().texto.contains(u"conectar"_s) && m.yt.escrituras.isEmpty());
		m.crear();
		COMPROBAR(m.canal->caducado());
	}
	{
		// El canal no puede poner miniaturas, y una demasiado grande se comprime una vez.
		Mundo m;
		m.listo();
		m.yt.agregar(el(2027, 1, 2, 10));
		m.yt.fallos = {{u"thumbnails"_s, 403, u"forbidden"_s, 1}};
		m.preparar();
		COMPROBAR(m.canal->pasoMiniatura().texto.contains(u"verif"_s) &&
				  m.canal->pasoTitulo().estado == PasoCanal::Estado::Hecho);
		m.yt.tamanoMaximo = 100;
		m.preparar();
		COMPROBAR(m.pedidas(u"thumbnails"_s) == 3 && m.canal->pasoMiniatura().texto.contains(u"rechazó"_s));
		m.yt.tamanoMaximo = 0;
		m.preparar();
		COMPROBAR(m.hecho());
	}
	{
		// El reloj del PC mal puesto se avisa.
		Mundo m;
		m.listo();
		m.yt.fecha = u"Sat, 02 Jan 2027 15:30:00 GMT"_s; // Son las 12:12 UTC en el PC.
		m.preparar();
		COMPROBAR(m.canal->pasoPermiso().texto.contains(u"reloj"_s));
	}
}

// ---- El programa especial ------------------------------------------------------------

Canal::Programa especial(Mundo &m, const QString &nombre = u"Concierto"_s)
{
	Canal::Programa p;
	p.nombre = nombre;
	p.privacidad = u"unlisted"_s;
	QString motivo;
	p.miniatura = m.canal->importarMiniatura(pintar(m.carpeta.path() + u"/esp.png"_s, 1280, 720, Qt::magenta), &motivo);
	return p;
}

void probarEspecial()
{
	Mundo m;
	m.listo();
	// Ya puesto el regular, el especial lo cambia sin crear otra.
	const QString hoy = m.yt.agregar(el(2027, 1, 2, 10));
	const QString otroDia = m.yt.agregar(el(2027, 1, 9, 10), u"Otro día"_s);
	m.preparar();
	COMPROBAR(m.yt.video(hoy)->titulo == esperado);
	COMPROBAR(m.canal->ponerEspecial(especial(m)).isEmpty());
	COMPROBAR(m.quieto() && m.yt.video(hoy)->titulo == u"Concierto - 02-01-2027"_s);
	COMPROBAR(m.cuantas(u"insert"_s) == 0 && m.cuantas(u"thumb"_s) == 2 && m.canal->programa()->especial);
	COMPROBAR(m.yt.video(otroDia)->titulo == u"Otro día"_s && m.canal->ajustes().especiales.size() == 1);
	// Cuando su transmisión termina, caduca y vuelve lo automático.
	m.yt.video(hoy)->estado = u"complete"_s;
	m.preparar();
	COMPROBAR(m.quieto() && m.canal->ajustes().especiales.first().usado && !m.canal->programa()->especial);
	const int antes = int(m.yt.escrituras.size());
	m.preparar();
	COMPROBAR(int(m.yt.escrituras.size()) == antes);
	// Guardado para reutilizar, pero nunca sale solo: la semana siguiente, el regular.
	m.reloj = el(2027, 1, 9, 9);
	m.crear();
	m.preparar();
	COMPROBAR(m.yt.video(otroDia)->titulo == u"Mañana - 09-01-2027"_s);

	// Elegido fuera de horario: es una orden, pero solo sobre la de hoy.
	m.reloj = el(2027, 1, 15, 20);
	const QString viernes = m.yt.agregar(el(2027, 1, 15, 21), u"Viernes"_s);
	const QString lejana = m.yt.agregar(el(2027, 1, 16, 10), u"Mañana sábado"_s);
	m.preparar();
	COMPROBAR(m.yt.video(viernes)->titulo == u"Viernes"_s);
	Canal::Programa entero = especial(m, {});
	entero.especial = true;
	entero.tituloEntero = u"Vigilia de oración"_s;
	COMPROBAR(m.canal->ponerEspecial(entero).isEmpty());
	COMPROBAR(m.quieto() && m.yt.video(viernes)->titulo == u"Vigilia de oración"_s);
	COMPROBAR(m.yt.video(lejana)->titulo == u"Mañana sábado"_s);
	// En vivo, sin confirmar, no.
	m.yt.video(viernes)->estado = u"live"_s;
	const int escritas = int(m.yt.escrituras.size());
	COMPROBAR(m.canal->ponerEspecial(especial(m, u"Otro nombre"_s)).isEmpty());
	COMPROBAR(m.quieto() && int(m.yt.escrituras.size()) == escritas && m.canal->enVivo());
}

void probarEspecialPreparado()
{
	Mundo m;
	m.listo();
	m.reloj = el(2027, 1, 4, 12);
	Canal::Programa p = especial(m, u"Aniversario"_s);
	p.fecha = QDate(2027, 1, 3);
	COMPROBAR(!m.canal->ponerEspecial(p).isEmpty()); // Ya pasó.
	p.fecha = QDate(2027, 1, 9);
	COMPROBAR(m.canal->ponerEspecial(p).isEmpty());
	const QString sabado = m.yt.agregar(el(2027, 1, 9, 10), u"Sin nombre"_s);
	m.preparar();
	COMPROBAR(!m.canal->programa() && m.yt.escrituras.isEmpty()); // Antes de su día, nada.
	// Ese día gana al regular.
	m.reloj = el(2027, 1, 9, 9);
	m.crear();
	m.preparar();
	COMPROBAR(m.canal->programa() && m.canal->programa()->especial);
	COMPROBAR(m.yt.video(sabado)->titulo == u"Aniversario - 09-01-2027"_s && m.cuantas(u"insert"_s) == 0);
	// Al día siguiente ya no.
	m.reloj = el(2027, 1, 16, 9);
	m.crear();
	m.preparar();
	COMPROBAR(m.canal->programa() && !m.canal->programa()->especial);
}

} // namespace

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	qInstallMessageHandler(anotarRegistro);
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	probarTitulos();
	probarHorarios();
	probarEleccion();
	probarRespeto();
	probarImagenDeCamara();
	probarMiniaturas();
	probarEntrada();
	probarPrepara();
	probarNoTocar();
	probarFueraDeHorario();
	probarElegir();
	probarEmitir();
	probarEmitirConFallos();
	probarEmitirSinTocar();
	probarSinHora();
	probarTituloAnterior();
	probarFallos();
	probarEspecial();
	probarEspecialPreparado();
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
