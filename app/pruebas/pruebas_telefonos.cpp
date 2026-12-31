// Los teléfonos con la ventana de verdad: lo que llega a «Recibidos», Ctrl+V, la descarga
// con un yt-dlp fingido y las órdenes por la red. Himnos y versículos inventados, todo en
// 127.0.0.1. Abre ventanas: con lanzador.exe. Con una carpeta, guarda capturas.

#include "tipos_comun.h"

#include "biblia_panel.h"
#include "camara_control.h"
#include "camara_falsa.h"
#include "culto_panel.h"
#include "letra_panel.h"
#include "patente.h"
#include "telefonos.h"
#include "telefono.h"

#include <QBuffer>
#include <QJsonDocument>
#include <QListWidget>
#include <QShortcut>
#include <QTcpSocket>

namespace {

template<class T> T *en(QWidget *w, const QString &nombre)
{
	T *t = w->findChild<T *>(nombre);
	if (!t) {
		std::printf("No hay «%s»\n", qPrintable(nombre));
		std::fflush(stdout);
		std::_Exit(1);
	}
	return t;
}

bool alAireVacio(const Programa &p)
{
	return p.alAire(YT).isNull() && p.alAire(SALA).isNull();
}

QString idDe(Programa &p, const QString &nombre)
{
	const Entrada *e = p.entrada(nombre);
	COMPROBAR(e);
	return e ? e->id.toString() : QString();
}

void probar(Motor &motor, const QString &base)
{
	Programa p(motor, base + u"/configuracion"_s);
	Ventana &v = *p.ventana;
	Telefonos &t = v.telefonos();
	v.dialogos.redes = [] { return QList<Red>{{u"Red de ensayo"_s, QHostAddress(QHostAddress::LocalHost)}}; };
	Portapapeles copiado;
	v.dialogos.portapapeles = [&copiado] { return copiado; };
	motor.ponerTransicion(YT, Transicion::Corte);
	motor.ponerTransicion(SALA, Transicion::Corte);
	// Apagado de fábrica.
	COMPROBAR(!t.servidor().encendido());
	auto *botonRecibidos = en<QPushButton>(&v, u"recibidos"_s);
	auto *botonTelefonos = en<QPushButton>(&v, u"telefonos"_s);
	const QString icono{QChar(Estilo::Icono::telefono)};
	COMPROBAR(botonRecibidos->text() == u"Recibidos"_s && botonTelefonos->text() == icono);
	COMPROBAR(botonTelefonos->toolTip().contains(u"apagado"_s));

	// Ctrl+V: una imagen y un enlace van a «Recibidos», no a la bóveda ni al aire.
	const int entradas = int(p.proyecto().entradas().size());
	copiado.imagen = QImage(320, 180, QImage::Format_RGB32);
	copiado.imagen.fill(verde);
	// El atajo está puesto en la ventana (sin foco no se puede pulsar de verdad).
	bool hayAtajo = false;
	for (QShortcut *s : v.findChildren<QShortcut *>())
		if (s->key() == QKeySequence(QKeySequence::Paste)) {
			hayAtajo = true;
			emit s->activated();
		}
	COMPROBAR(hayAtajo);
	copiado = {};
	copiado.texto = u"  https://videos.example.com/ok  "_s;
	t.pegar();
	copiado.texto = u"http://192.168.1.1/x"_s;
	t.pegar();
	copiado.texto = u"una nota cualquiera"_s;
	t.pegar();
	COMPROBAR(t.recibidos().lista().size() == 2);
	COMPROBAR(botonRecibidos->text() == u"Recibidos (2)"_s);
	COMPROBAR(int(p.proyecto().entradas().size()) == entradas && alAireVacio(p));

	const QUuid pegadaEn = t.recibidos().lista().at(0).id;
	const QString archivoFoto = t.recibidos().lista().at(0).archivo;
	const QUuid enlace = t.recibidos().lista().at(1).id;
	t.aceptar(pegadaEn);
	COMPROBAR(int(p.proyecto().entradas().size()) == entradas + 1 && t.recibidos().lista().size() == 1);
	COMPROBAR(p.entrada(u"Imagen pegada"_s) && alAireVacio(p) && QFile::exists(archivoFoto));

	// El enlace se descarga por detrás y, al terminar, entra en la bóveda.
	const QString modelo = base + u"/modelo.mp4"_s;
	COMPROBAR(hecho(QString::fromUtf8(FFMPEG),
					{u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s, u"color=red:s=320x180:r=30:d=8"_s,
					 u"-c:v"_s, u"libx264"_s, u"-pix_fmt"_s, u"yuv420p"_s, modelo}));
	qputenv("YTDLP_FALSO_VIDEO", modelo.toUtf8());
	t.descargador().conProxy = false;
	t.descargador().rutas = [] {
		return RutasDescarga{QCoreApplication::applicationDirPath() + u"/ytdlp_falso.exe"_s, {}, {}};
	};
	t.aceptar(enlace);
	COMPROBAR(llega([&] { return t.recibidos().lista().isEmpty(); }, 15000));
	const QString video = u"Video de ensayo bniñosb"_s; // Sin los signos que no van en un nombre.
	COMPROBAR(p.entrada(video) && alAireVacio(p));

	// Encender: la primera vez se avisa del cortafuegos antes, y se puede dejar.
	quint16 libre = 0;
	{
		QTcpServer s;
		s.listen(QHostAddress::LocalHost, 0);
		libre = s.serverPort();
	}
	t.ponerPuerto(libre);
	t.ayudaMs = 0;
	botonTelefonos->click();
	auto *ajustes = en<QDialog>(&v, u"ajustesTelefonos"_s);
	COMPROBAR(en<QLabel>(ajustes, u"ayudaTelefonos"_s)->text().contains(u"Redes privadas"_s));
	p.r.botones = {u"Cancelar"_s};
	en<QPushButton>(ajustes, u"encenderTelefonos"_s)->click();
	COMPROBAR(!t.servidor().encendido() && p.r.textos.last().contains(u"cortafuegos"_s));
	p.r.botones = {u"Entendido, encender"_s};
	en<QPushButton>(ajustes, u"encenderTelefonos"_s)->click();
	COMPROBAR(t.servidor().encendido());
	// Las claves recién inventadas se ven sin cerrar la ventana.
	COMPROBAR(en<QLineEdit>(ajustes, u"claveOperador"_s)->text() == t.clave(Acceso::Operador) &&
			  !t.clave(Acceso::Operador).isEmpty());
	// Sin que llegue nadie, al rato se dice qué revisar.
	esperar(2200);
	COMPROBAR(en<QLabel>(ajustes, u"ayudaTelefonos"_s)->text().contains(u"invitados"_s));
	ajustes->hide();
	const QString ayuda = t.clave(Acceso::Ayudante), opera = t.clave(Acceso::Operador);
	COMPROBAR(ayuda.size() >= 6 && opera.size() >= 6 && ayuda != opera);
	// Guardadas cifradas, no como texto.
	COMPROBAR(!leer(v.telefonos().recibidos().carpeta() + u"/../telefonos-operador.clave"_s)
				   .contains(opera.toUtf8()));

	// El himnario y una Biblia inventados, como los importaría el operador.
	p.r.archivo = himnarioInventado(base, 3);
	en<QPushButton>(&v, u"elegirHimnario"_s)->click();
	const QString xml = base + u"/ensayo.xml"_s;
	escribir(xml, "<?xml version=\"1.0\" encoding=\"utf-8\"?><XMLBIBLE biblename=\"Ensayo\"><BIBLEBOOK bnumber=\"43\">"
				  "<CHAPTER cnumber=\"3\"><VERS vnumber=\"16\">Frase inventada uno.</VERS><VERS vnumber=\"17\">Frase "
				  "inventada dos.</VERS></CHAPTER></BIBLEBOOK></XMLBIBLE>");
	p.r.archivos = {xml};
	en<QAction>(&v, u"importarBiblia"_s)->trigger();
	esperar(100);
	en<QPushButton>(&v, u"agregarBiblia"_s)->click();
	esperar(100);

	Telefono ayudante{t.servidor().puerto()}, operador{t.servidor().puerto()};
	COMPROBAR(ayudante.entrar(ayuda, "Ana") && operador.entrar(opera, "Beto"));
	COMPROBAR(llega([&] { return botonTelefonos->text() == icono + u" 2"_s; }));

	QJsonObject estado = ayudante.pedir("GET", "/api/estado");
	COMPROBAR(estado[u"salidas"_s].toArray().size() == 2 && !estado.contains(u"entradas"_s));
	estado = operador.pedir("GET", "/api/estado");
	COMPROBAR(estado[u"entradas"_s].toArray().size() == int(p.proyecto().entradas().size()));
	COMPROBAR(!estado.contains(u"camara"_s));
	// Ni rutas ni claves en lo que se manda.
	const QByteArray todo = QJsonDocument(estado).toJson();
	COMPROBAR(!todo.contains(base.toUtf8()) && !todo.contains(opera.toUtf8()) && !todo.contains(".mp4"));

	// Un himno desde el teléfono, y se ve en la sala.
	COMPROBAR(ayudante.pedir("GET", "/api/himnos?q=2")[u"himnos"_s].toArray().size() >= 1);
	const QJsonArray partes = ayudante.pedir("GET", "/api/himno?q=2")[u"partes"_s].toArray();
	COMPROBAR(partes.size() >= 2);
	const QJsonObject puesto = ayudante.orden("himno.poner", {{u"numero"_s, 2}, {u"parte"_s, 1}});
	COMPROBAR(puesto[u"bien"_s].toBool() && puesto[u"mensaje"_s].toString() == u"Himno 2 en YouTube y la sala."_s);
	// En el PC se ve quién lo hizo.
	bool visto = false;
	for (QLabel *l : v.findChildren<QLabel *>())
		visto |= l->text() == u"Ana: himno 2 en YouTube y la sala"_s;
	COMPROBAR(visto);
	COMPROBAR(motor.hayLetra() && motor.letra().pie.startsWith(u"Himno 2 · 2 de"_s));
	COMPROBAR(!ayudante.orden("himno.poner", {{u"numero"_s, 99}, {u"parte"_s, 0}})[u"bien"_s].toBool());
	const QJsonArray versos = ayudante.pedir("GET", "/api/biblia?q=Juan%203%3A16")[u"versiculos"_s].toArray();
	COMPROBAR(versos.size() == 2);
	COMPROBAR(ayudante.orden("biblia.poner", versos.at(0).toObject())[u"bien"_s].toBool());
	COMPROBAR(motor.letra().pie == u"Juan 3:16"_s);
	COMPROBAR(ayudante.orden("letra.quitar")[u"bien"_s].toBool() && !motor.hayLetra());

	// Patente: a la sala, sin tocar lo que se esté escribiendo en el PC.
	en<QLineEdit>(&v, u"patente"_s)->setText(u"MITA"_s);
	COMPROBAR(ayudante.orden("patente.mostrar", {{u"patente"_s, u"zz-0000"_s}})[u"bien"_s].toBool());
	COMPROBAR(v.lateral().puesta() == u"ZZ-0000"_s && en<QLineEdit>(&v, u"patente"_s)->text() == u"MITA"_s);
	COMPROBAR(ayudante.orden("patente.quitar")[u"bien"_s].toBool() && v.lateral().puesta().isEmpty());
	COMPROBAR(!ayudante.orden("patente.mostrar", {{u"patente"_s, u"DEMASIADO LARGA SI"_s}})[u"bien"_s].toBool());

	// Lanzar: solo el Operador.
	const QString pegada = idDe(p, u"Imagen pegada"_s);
	ayudante.orden("lanzar", {{u"entrada"_s, pegada}, {u"destino"_s, u"youtube"_s}});
	COMPROBAR(ayudante.estado == 403 && alAireVacio(p));
	COMPROBAR(operador.orden("lanzar", {{u"entrada"_s, pegada}, {u"destino"_s, u"youtube"_s}})[u"bien"_s].toBool());
	COMPROBAR(p.alAire(YT).toString() == pegada);
	COMPROBAR(operador.orden("negro", {{u"salida"_s, YT.toString()}, {u"poner"_s, true}})[u"bien"_s].toBool());
	COMPROBAR(v.sesion().enNegro(YT));
	operador.orden("negro", {{u"salida"_s, YT.toString()}, {u"poner"_s, false}});
	COMPROBAR(!operador.orden("logo", {{u"salida"_s, YT.toString()}, {u"poner"_s, true}})[u"bien"_s].toBool());
	// El video: a las dos, se pausa y se reanuda.
	const QString idVideo = idDe(p, video);
	operador.orden("lanzar", {{u"entrada"_s, idVideo}, {u"destino"_s, u"ambas"_s}});
	const QUuid uuid = QUuid::fromString(idVideo);
	COMPROBAR(p.alAire(YT) == uuid && p.alAire(SALA) == uuid);
	COMPROBAR(llega([&] { return motor.medio(uuid).reproduciendo; }));
	COMPROBAR(operador.orden("video.reproducir", {{u"entrada"_s, idVideo}, {u"reproducir"_s, false}})[u"bien"_s]
				  .toBool());
	COMPROBAR(llega([&] { return !motor.medio(uuid).reproduciendo; }));
	COMPROBAR(operador.pedir("GET", "/api/estado")[u"videos"_s].toArray().size() == 1);
	// La miniatura, sin decir de dónde sale.
	operador.pedir("GET", "/api/miniatura?id=" + QUuid::fromString(pegada).toByteArray(QUuid::WithoutBraces));
	COMPROBAR(operador.estado == 200);

	// La cámara solo aparece cuando está configurada.
	COMPROBAR(operador.orden("camara.detener")[u"bien"_s].toBool() == false);
	{
		CamaraFalsa falsa;
		Configuracion c = v.configuracion();
		c.ptzIp = u"127.0.0.1"_s;
		c.ptzPuerto = falsa.puerto();
		c.ptzTipo = u"udp"_s;
		c.ptzPosiciones = {{u"3"_s, u"Púlpito"_s}, {u"7"_s, u"Coro"_s}};
		COMPROBAR(v.aplicarConfiguracion(c, std::nullopt).isEmpty());
		COMPROBAR(llega([&] { return v.camara().estado() == ConexionEstado::Conectada; }));
		QJsonObject camara = operador.pedir("GET", "/api/estado")[u"camara"_s].toObject();
		const QJsonArray posiciones = camara[u"posiciones"_s].toArray();
		COMPROBAR(posiciones.size() == 2 && posiciones.at(1).toObject()[u"memoria"_s].toInt() == 7);
		COMPROBAR(camara[u"estado"_s].toString().startsWith(u"Conectada"_s) && camara[u"ultima"_s].toInt() == -1);
		COMPROBAR(camara[u"seguimientoPausado"_s].toBool());
		// Por número de memoria, no por sitio en la lista.
		falsa.olvidar();
		COMPROBAR(operador.orden("camara.posicion", {{u"memoria"_s, 7}})[u"bien"_s].toBool());
		COMPROBAR(llega([&] { return falsa.llego(Visca::recordarMemoria(7)) >= 0; }));
		COMPROBAR(operador.pedir("GET", "/api/estado")[u"camara"_s].toObject()[u"ultima"_s].toInt() == 7);
		falsa.olvidar();
		COMPROBAR(operador.orden("camara.detener")[u"bien"_s].toBool());
		COMPROBAR(llega([&] { return falsa.llego(Visca::detener()) >= 0; }));
		// Borrada en el PC mientras el teléfono aún la enseña: no se va a ninguna.
		c = v.configuracion();
		c.ptzPosiciones = {{u"3"_s, u"Púlpito"_s}};
		COMPROBAR(v.aplicarConfiguracion(c, std::nullopt).isEmpty());
		falsa.olvidar();
		COMPROBAR(!operador.orden("camara.posicion", {{u"memoria"_s, 7}})[u"bien"_s].toBool());
		esperar(300);
		COMPROBAR(falsa.llego(Visca::recordarMemoria(7)) < 0);
		ayudante.orden("camara.posicion", {{u"memoria"_s, 3}});
		COMPROBAR(ayudante.estado == 403);
	}

	// Una foto del teléfono aparece en «Recibidos» sin tocar el PC, y no sale sola.
	QByteArray datos;
	{
		QBuffer b(&datos);
		b.open(QIODevice::WriteOnly);
		QImage i(200, 300, QImage::Format_RGB32);
		i.fill(Qt::darkYellow);
		i.save(&b, "jpg");
	}
	const QUuid antes = p.alAire(YT);
	COMPROBAR(ayudante.pedir("POST", "/api/subir?tipo=foto", datos,
							 "X-Id: foto-1\r\nX-Nombre: Paseo%20de%20ensayo.jpg\r\n")[u"bien"_s]
				  .toBool());
	ayudante.pedir("POST", "/api/enlace",
				   "{\"id\":\"e1\",\"url\":\"https://videos.example.com/falla\"}");
	COMPROBAR(t.recibidos().lista().size() == 2 && botonRecibidos->text() == u"Recibidos (2)"_s);
	COMPROBAR(t.recibidos().lista().at(0).quien == u"Ana"_s && p.alAire(YT) == antes);

	// El orden del culto: lo ven los dos, lo maneja el Operador y todo va por identificador.
	const QUuid puntoHimno = QUuid::createUuid(), puntoTexto = QUuid::createUuid(), larga = QUuid::createUuid();
	v.culto().cambiarCulto(u"Ensayo"_s, [&](Culto &c) {
		const QUuid id = c.agregarOrden(QDate(2026, 1, 4), u"Culto de ensayo"_s);
		c.orden(id)->puntos = {{puntoTexto, TipoPunto::Texto, u"Oración"_s},
							   {puntoHimno, TipoPunto::Himno, {}, 2}};
		Paso espera;
		espera.tipo = TipoPaso::Esperar;
		espera.ms = 30'000;
		c.automatizaciones = {{larga, u"Espera larga"_s, 0, {espera}}};
	});
	estado = ayudante.pedir("GET", "/api/estado");
	COMPROBAR(estado[u"orden"_s].toObject()[u"puntos"_s].toArray().size() == 2);
	COMPROBAR(!estado.contains(u"automatizaciones"_s));
	ayudante.orden("orden.siguiente");
	COMPROBAR(ayudante.estado == 403 && v.culto().punto() == -1);
	ayudante.orden("automatizacion.ejecutar", {{u"automatizacion"_s, larga.toString()}});
	COMPROBAR(ayudante.estado == 403 && !v.culto().corriendo());
	const QJsonObject himno = {{u"punto"_s, puntoHimno.toString()}};
	COMPROBAR(operador.orden("orden.punto", himno)[u"bien"_s].toBool());
	COMPROBAR(v.culto().punto() == 1 && motor.letra().pie.startsWith(u"Himno 2 · 1 de"_s));
	COMPROBAR(operador.pedir("GET", "/api/estado")[u"orden"_s].toObject()[u"puntos"_s].toArray().at(1)
				  .toObject()[u"puesto"_s]
				  .toBool());
	COMPROBAR(operador.orden("orden.siguiente")[u"bien"_s].toBool() && v.culto().parte() == 1);
	COMPROBAR(operador.orden("orden.anterior")[u"bien"_s].toBool() && v.culto().parte() == 0);
	// Cambiado el orden en el PC, el mismo identificador sigue siendo el himno.
	v.culto().cambiarCulto(u"Mover"_s, [](Culto &c) { c.orden(c.actual)->puntos.swapItemsAt(0, 1); });
	COMPROBAR(operador.orden("orden.punto", himno)[u"bien"_s].toBool() && v.culto().punto() == 0);
	COMPROBAR(!operador.orden("orden.punto", {{u"punto"_s, QUuid::createUuid().toString()}})[u"bien"_s].toBool());
	COMPROBAR(v.culto().punto() == 0);
	// Las automatizaciones, con su paso a la vista y «Detener».
	COMPROBAR(operador.orden("automatizacion.ejecutar", {{u"automatizacion"_s, larga.toString()}})[u"bien"_s]
				  .toBool());
	estado = operador.pedir("GET", "/api/estado");
	COMPROBAR(estado[u"marcha"_s].toString().startsWith(u"Espera larga, paso 1 de 1"_s));
	COMPROBAR(estado[u"automatizaciones"_s].toArray().size() == 1);
	COMPROBAR(!operador.orden("orden.siguiente")[u"bien"_s].toBool());
	COMPROBAR(operador.orden("automatizacion.detener")[u"bien"_s].toBool() && !v.culto().corriendo());
	COMPROBAR(!operador.orden("automatizacion.ejecutar",
							  {{u"automatizacion"_s, QUuid::createUuid().toString()}})[u"bien"_s]
				   .toBool());
	motor.quitarLetra();

	// Las dos ventanas, sin detener el programa.
	botonRecibidos->click();
	auto *panel = en<QDialog>(&v, u"recibidosPanel"_s);
	COMPROBAR(panel->isVisible() && !panel->isModal());
	// La descarga que falla lo dice en claro y deja reintentar.
	const QUuid malo = t.recibidos().lista().at(1).id;
	t.aceptar(malo);
	COMPROBAR(llega([&] {
		const Descarga *d = t.descargador().buscar(malo);
		return d && d->estado == Descarga::Estado::Fallo;
	}, 15000));
	esperar(100);
	bool dicho = false, reintentar = false;
	for (QLabel *l : panel->findChildren<QLabel *>(u"detalle"_s))
		dicho |= l->text().contains(u"privado"_s);
	for (QPushButton *b : panel->findChildren<QPushButton *>(u"aceptarRecibido"_s))
		reintentar |= b->text() == u"Reintentar"_s;
	COMPROBAR(dicho && reintentar);
	// Una foto recibida se puede leer como programa: nada se agrega sin revisarlo aquí.
	const int puntos = int(v.culto().culto().orden(v.culto().culto().actual)->puntos.size());
	const int preguntas = int(p.r.titulos.size());
	en<QPushButton>(panel, u"leerComoOrden"_s)->click();
	COMPROBAR(llega([&] {
		return !v.culto().leyendo() && (v.findChild<QDialog *>(u"revisarPrograma"_s) ||
										!v.culto().avisoVisible().isEmpty() || p.r.titulos.size() > preguntas);
	}, 20000));
	COMPROBAR(int(v.culto().culto().orden(v.culto().culto().actual)->puntos.size()) == puntos);
	COMPROBAR(t.recibidos().lista().size() == 2);
	if (auto *revision = v.findChild<QDialog *>(u"revisarPrograma"_s))
		revision->close();
	botonTelefonos->click();
	COMPROBAR(ajustes->isVisible() && !ajustes->isModal());
	COMPROBAR(en<QLabel>(ajustes, u"direccionTelefonos"_s)->text() == t.servidor().direccion());
	COMPROBAR(en<QLabel>(ajustes, u"sinHttps"_s)->text().contains(u"HTTPS"_s));
	COMPROBAR(!en<QLabel>(ajustes, u"qrTelefonos"_s)->pixmap().isNull());
	auto *conectados = en<QListWidget>(ajustes, u"conectados"_s);
	COMPROBAR(conectados->count() == 2);

	for (const QSize &medida : {QSize(1366, 768), QSize(1440, 900)}) {
		const QByteArray n = QByteArray::number(medida.width());
		panel->hide();
		ajustes->hide();
		v.resize(medida.width(), medida.height() - 32);
		esperar(200);
		foto(&v, ("telefonos-principal-" + n).constData());
		ajustes->show();
		foto(ajustes, ("telefonos-ajustes-" + n).constData());
		ajustes->hide();
		panel->show();
		foto(panel, ("telefonos-recibidos-" + n).constData());
	}
	panel->hide();

	// Expulsar desde el PC: el teléfono tiene que volver a entrar.
	ajustes->show();
	conectados->setCurrentRow(1);
	en<QPushButton>(ajustes, u"expulsar"_s)->click();
	operador.pedir("GET", "/api/estado");
	COMPROBAR(operador.estado == 401 && conectados->count() == 1);
	conectados->setCurrentRow(0);
	en<QPushButton>(ajustes, u"bloquear"_s)->click();
	ayudante.pedir("GET", "/api/estado");
	COMPROBAR(ayudante.estado == 0);
	ajustes->hide();

	// Descartar borra el archivo.
	const QString archivo = t.recibidos().lista().at(0).archivo;
	t.descartar(t.recibidos().lista().at(0).id);
	t.descartar(t.recibidos().lista().at(0).id);
	COMPROBAR(t.recibidos().lista().isEmpty() && !QFile::exists(archivo));
	t.apagar();
	COMPROBAR(!t.servidor().encendido() && botonTelefonos->text() == icono);
}

} // namespace

int main(int argc, char *argv[])
{
	if (enEscritorioVisible()) {
		std::fputs("Abre ventanas: ejecútala con lanzador.exe.\n", stderr);
		return 3;
	}
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	QApplication aplicacion(argc, argv);
	aplicacion.setQuitOnLastWindowClosed(false);
	SinFoco sinFoco;
	aplicacion.installEventFilter(&sinFoco);
	aplicacion.setStyle(u"Fusion"_s);
	aplicacion.setPalette(Estilo::paleta());
	aplicacion.setStyleSheet(Estilo::hoja());
	if (argc > 1)
		qputenv("CAPTURAS", QString::fromLocal8Bit(argv[1]).toUtf8());
	std::thread([] {
		std::this_thread::sleep_for(std::chrono::seconds(100));
		std::printf("La prueba no termina; la última comprobación fue la de la línea %d\n", ultimaLinea.load());
		std::_Exit(4);
	}).detach();
	QTemporaryDir temporal;
	QString motivo;
	std::unique_ptr<Motor> motor = Motor::iniciar({temporal.path() + u"/motor"_s, false}, &motivo);
	if (!motor) {
		std::printf("No arranca el motor: %s\n", qPrintable(motivo));
		return 1;
	}
	probar(*motor, temporal.path());
	motor.reset();
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
