// La página de preparación y la del canal en la ventana de verdad, contra un YouTube
// fingido en 127.0.0.1. No abre el navegador ni sale nada del PC.

#include <QCheckBox>
#include "programa.h"
#include "youtube_falso.h"

#include "canal_dialogos.h"
#include "captura.h"
#include "escritorio.h"
#include "preparacion.h"

#include <QBuffer>
#include <QTextBrowser>
#include <QRadioButton>
#include <QPainter>
#include <QUrlQuery>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimeZone>

#include <thread>

namespace {

const QTimeZone santiago("America/Santiago");
const QString clave = u"clave-de-emision-secreta"_s;

QDateTime el(int ano, int mes, int dia, int hora, int minuto = 0)
{
	return QDateTime(QDate(ano, mes, dia), QTime(hora, minuto), santiago);
}

void foto(QWidget *w, const QString &nombre)
{
	const QString carpeta = qEnvironmentVariable("CAPTURAS");
	if (carpeta.isEmpty())
		return;
	esperar(400);
	QDir().mkpath(carpeta);
	if (!imagenDeVentana(w).save(carpeta + u'/' + nombre + u".png"_s))
		comprobar(false, "captura", __FILE__, __LINE__);
}

template<class T> T *en(QWidget *donde, const QString &nombre)
{
	T *w = donde->findChild<T *>(nombre);
	if (!w) {
		std::printf("No hay «%s»\n", qPrintable(nombre));
		std::_Exit(1);
	}
	return w;
}

// Una miniatura de mentira con algo escrito, para que las capturas se entiendan.
QString dibujar(const QString &ruta, int w, int h, const QColor &color, const QString &texto)
{
	QImage i(w, h, QImage::Format_RGB32);
	i.fill(color);
	QPainter p(&i);
	QFont f = p.font();
	f.setPixelSize(std::min(w, h) / 9);
	f.setBold(true);
	p.setFont(f);
	p.setPen(Qt::white);
	p.drawText(i.rect().adjusted(40, 40, -40, -40), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, texto);
	p.end();
	COMPROBAR(i.save(ruta));
	return ruta;
}

QFrame *paso(Programa &p, const QString &titulo)
{
	for (QFrame *f : p.ventana->findChildren<QFrame *>(u"paso"_s))
		if (f->property("titulo").toString() == titulo)
			return f;
	return nullptr;
}

bool bien(Programa &p, const QString &titulo)
{
	QFrame *f = paso(p, titulo);
	return f && f->property("bien").toBool();
}

QString detalle(Programa &p, const QString &titulo)
{
	QString todo;
	if (QFrame *f = paso(p, titulo))
		for (QLabel *l : f->findChildren<QLabel *>())
			todo += l->text() + u' ';
	return todo;
}

// Para las pruebas: el canal habla con el fingido y el reloj es el nuestro.
void engancharCanal(Programa &p, YoutubeFalso &yt, const QDateTime &ahora, QNetworkAccessManager &navegador)
{
	CanalYoutube &c = p.ventana->preparacion().canal();
	c.youtube().ponerDirecciones(DireccionesYoutube::bajo(yt.base()));
	c.entorno().ahora = [ahora] { return ahora; };
	c.entorno().abrirNavegador = [&yt, &navegador](const QUrl &url) {
		const QUrlQuery q(url);
		yt.desafio = q.queryItemValue(u"code_challenge"_s, QUrl::FullyDecoded).toLatin1();
		yt.redireccion = q.queryItemValue(u"redirect_uri"_s, QUrl::FullyDecoded);
		navegador.get(QNetworkRequest(QUrl(yt.redireccion + u"/?code=codigo-bueno&state="_s +
										   q.queryItemValue(u"state"_s, QUrl::FullyDecoded))));
		return true;
	};
	p.ventana->preparacion().vigia().ponerCada(150);
}

void probar(Motor &motor, const QString &base)
{
	YoutubeFalso yt;
	yt.flujos = {{u"flujo-1"_s, clave}};
	const QDateTime ahora = el(2027, 1, 2, 9, 12);
	const QString hoy = yt.agregar(el(2027, 1, 2, 10), u"La semana pasada"_s);
	QNetworkAccessManager navegador;

	// Las imágenes de las cámaras: un video en bucle y un cuadro negro.
	const QString video = base + u"/camara.mp4"_s;
	COMPROBAR(hecho(QString::fromUtf8(FFMPEG), {u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s,
												u"testsrc=size=320x180:rate=30:duration=2"_s, u"-pix_fmt"_s,
												u"yuv420p"_s, video}));
	obs_data_t *datos = obs_data_create();
	obs_data_set_bool(datos, "is_local_file", true);
	obs_data_set_string(datos, "local_file", video.toUtf8().constData());
	obs_data_set_bool(datos, "looping", true);
	obs_data_set_bool(datos, "restart_on_activate", false);
	obs_source_t *viva = obs_source_create_private("ffmpeg_source", "viva", datos);
	obs_data_release(datos);
	datos = obs_data_create();
	obs_data_set_int(datos, "color", 0xff000000);
	obs_data_set_int(datos, "width", 320);
	obs_data_set_int(datos, "height", 180);
	obs_source_t *negra = obs_source_create_private("color_source", "negra", datos);
	obs_data_release(datos);
	COMPROBAR(viva && negra);

	Programa p(motor, base + u"/configuracion"_s);
	engancharCanal(p, yt, ahora, navegador);
	Ventana &v = *p.ventana;
	v.resize(1440, 900);
	COMPROBAR(v.aplicarConfiguracion(v.configuracion(), clave).isEmpty());
	Proyecto proyecto;
	const QString azulPng = pintar(base + u"/azul.png"_s, Qt::darkBlue);
	const QUuid general = proyecto.agregar(nuevaEntrada(TipoContenido::Camara, u"Cámara general"_s, u"no-existe-a"_s));
	const QUuid ptz = proyecto.agregar(nuevaEntrada(TipoContenido::Camara, u"Cámara PTZ"_s, u"no-existe-b"_s));
	proyecto.agregar(nuevaEntrada(TipoContenido::Imagen, u"Fondo"_s, azulPng));
	v.usarSinGuardar(proyecto, u"Culto"_s);
	esperar(100);

	// El indicador abre la lista y «Ir al programa» la cierra; sin canal no hay YouTube.
	auto *indicador = en<QPushButton>(&v, u"preparado"_s);
	indicador->click();
	esperar(50);
	COMPROBAR(v.preparacion().abierta() && paso(p, u"Disco"_s) && !paso(p, u"Título de YouTube"_s));
	en<QPushButton>(&v, u"irAlPrograma"_s)->click();
	COMPROBAR(!v.preparacion().abierta());

	// Conectar desde Configuración: la guía, el archivo y la cuenta.
	v.abrirConfiguracion(u"canal"_s);
	bool guia = false;
	p.alDialogo([&](QDialog *d) {
		guia = d->findChild<QTextBrowser *>()->toPlainText().contains(u"Conectar el canal"_s);
		foto(d, u"guia"_s);
	});
	en<QPushButton>(&v, u"guiaCanalBoton"_s)->click();
	COMPROBAR(guia);
	p.r.archivo = base + u"/cliente.json"_s;
	escribir(p.r.archivo, R"({"installed":{"client_id":"cliente-de-prueba","client_secret":"secreto-del-cliente"}})");
	en<QPushButton>(&v, u"importarCliente"_s)->click();
	en<QPushButton>(&v, u"conectarCanal"_s)->click();
	CanalYoutube &canal = v.preparacion().canal();
	COMPROBAR(llega([&] { return canal.conectado() && canal.nombreCanal() == u"Canal de ejemplo"_s; }));
	// Se cuenta claro qué queda encendido.
	COMPROBAR(llega([&] { return p.r.titulos.contains(u"Canal conectado"_s); }));
	// Sin iniciar (como con el ejemplo), conectado y todo, no se escribe.
	COMPROBAR(yt.escrituras.isEmpty());

	// Los tres programas, por su diálogo.
	const QStringList nombres{u"Nombre del programa"_s, u"Culto de la tarde"_s, u"Reunión de oración"_s};
	const QList<QColor> colores{QColor(40, 90, 120), QColor(130, 60, 55), QColor(60, 110, 60)};
	for (int i = 0; i < 3; ++i) {
		p.r.archivo = dibujar(base + u"/m%1.png"_s.arg(i), 1280, 720, colores.at(i), u"Miniatura %1"_s.arg(i + 1));
		p.alDialogo([&](QDialog *d) {
			en<QLineEdit>(d, u"nombrePrograma"_s)->setText(nombres.at(i));
			en<QPushButton>(d, u"elegirImagen"_s)->click();
			auto *aceptar = en<QPushButton>(d, u"aceptar"_s);
			COMPROBAR(llega([&] { return aceptar->isEnabled(); }));
			aceptar->click();
		});
		en<QPushButton>(&v, u"editar_%1"_s.arg(i))->click();
		esperar(30);
	}
	for (const QSize tamano : {QSize(1366, 768), QSize(1440, 900)}) {
		v.resize(tamano);
		foto(&v, u"canal-youtube-%1x%2"_s.arg(tamano.width()).arg(tamano.height()));
		COMPROBAR(v.width() == tamano.width() && v.height() == tamano.height());
	}
	en<QPushButton>(&v, u"aplicar"_s)->click();
	COMPROBAR(canal.ajustes().programas.at(2).completo() && canal.ajustes().preparar);
	v.cerrarConfiguracion();

	// Al abrir el programa de verdad, con un programa hoy, la lista se ve y se prepara.
	v.preparacion().iniciar();
	COMPROBAR(v.preparacion().abierta());
	COMPROBAR(llega([&] { return bien(p, u"Título de YouTube"_s) && bien(p, u"Miniatura de YouTube"_s); }, 5000));
	COMPROBAR(yt.video(hoy)->titulo == u"Nombre del programa - 02-01-2027"_s);
	COMPROBAR(detalle(p, u"Título de YouTube"_s).contains(u"Cambiado a las 9:12"_s));
	COMPROBAR(en<QLabel>(&v, u"programaDeHoy"_s)->text() == u"Sábado en la mañana"_s);
	// Cada cámara por separado.
	// Imágenes inventadas: una que se mueve y otra en negro, que se distingue y se dice.
	v.preparacion().vigia().fuente = [&](const QUuid &id) -> obs_source_t * {
		if (id == general)
			return obs_source_get_ref(viva);
		return id == ptz ? obs_source_get_ref(negra) : nullptr;
	};
	const bool vistas = llega(
		[&] { return bien(p, u"Cámara general"_s) && detalle(p, u"Cámara PTZ"_s).contains(u"negro"_s); }, 6000);
	std::printf("cámara general: %s| PTZ: %s\n", qPrintable(detalle(p, u"Cámara general"_s)),
				qPrintable(detalle(p, u"Cámara PTZ"_s)));
	COMPROBAR(vistas);
	COMPROBAR(indicador->property("hechos").toInt() < indicador->property("total").toInt());
	for (const QSize tamano : {QSize(1440, 900), QSize(1366, 768)}) {
		v.resize(tamano);
		foto(&v, u"preparacion-%1x%2"_s.arg(tamano.width()).arg(tamano.height()));
		COMPROBAR(v.width() == tamano.width() && v.height() == tamano.height());
		COMPROBAR(v.minimumSizeHint().width() <= 1366 - 50);
	}
	// «Antes de transmitir» enseña lo mismo sin impedir transmitir.
	bool enDialogo = false;
	p.alDialogo([&](QDialog *d) {
		const QList<QFrame *> filas = d->findChildren<QFrame *>(u"comprobacion"_s);
		for (QFrame *f : filas)
			enDialogo |= f->property("titulo").toString() == u"Título de YouTube"_s;
		// Qué título saldrá, a la vista sin desplazar.
		COMPROBAR(filas.value(1) && filas.value(1)->property("titulo").toString() == u"Saldrá en YouTube"_s);
		foto(d, u"preparacion-antes-de-transmitir"_s);
	});
	en<QPushButton>(&v, u"transmitir"_s)->click();
	COMPROBAR(enDialogo);

	// El programa especial, desde el menú, con una imagen vertical recortada.
	p.r.archivo = dibujar(base + u"/vertical.png"_s, 1080, 1440, QColor(90, 50, 120), u"Concierto especial"_s);
	p.alDialogo([&](QDialog *d) {
		en<QLineEdit>(d, u"nombrePrograma"_s)->setText(u"Concierto"_s);
		auto *aceptar = en<QPushButton>(d, u"aceptar"_s);
		COMPROBAR(!aceptar->isEnabled()); // Falta la miniatura.
		en<QPushButton>(d, u"elegirImagen"_s)->click();
		COMPROBAR(llega([&] { return aceptar->isEnabled(); }));
		foto(d, u"especial-formulario"_s);
		auto *recortar = en<QRadioButton>(d, u"recortar"_s);
		COMPROBAR(recortar->isVisible() && !recortar->isChecked());
		recortar->setChecked(true);
		COMPROBAR(llega([&] { return aceptar->isEnabled(); }));
		foto(d, u"especial-recorte"_s);
		aceptar->click();
	});
	en<QPushButton>(&v, u"cambiarPrograma"_s)->click();
	QPointer<QMenu> menu = en<QMenu>(&v, u"menuPrograma"_s);
	QAction *especial = nullptr;
	for (QAction *a : menu->actions())
		if (a->text() == u"Programa especial…"_s)
			especial = a;
	COMPROBAR(especial);
	// Al abrirse el diálogo, el menú se cierra y se borra.
	especial->trigger();
	if (menu)
		menu->close();
	COMPROBAR(llega([&] { return yt.video(hoy)->titulo == u"Concierto - 02-01-2027"_s; }, 5000));
	COMPROBAR(llega([&] { return bien(p, u"Miniatura de YouTube"_s); }));
	COMPROBAR(en<QLabel>(&v, u"programaDeHoy"_s)->text() == u"Concierto"_s && yt.videos.size() == 1);
	foto(&v, u"preparacion-especial"_s);

	// El título que había se ve y se recupera desde la lista.
	COMPROBAR(detalle(p, u"Título de YouTube"_s).contains(u"Antes: «La semana pasada»"_s));
	auto *volver = paso(p, u"Título de YouTube"_s)->findChild<QPushButton *>(u"arreglar"_s);
	COMPROBAR(volver->isVisible() && volver->text() == u"Volver al anterior"_s);
	foto(&v, u"preparacion-anterior"_s);
	volver->click();
	COMPROBAR(llega([&] { return yt.video(hoy)->titulo == u"La semana pasada"_s; }, 5000));

	// Solo queda una sin hora: se ofrece, y crear otra avisa antes.
	yt.videos.clear();
	yt.agregar(QDateTime(), u"Emitir ahora"_s);
	en<QPushButton>(&v, u"revisarDeNuevo"_s)->click();
	QPushButton *elegir = nullptr;
	COMPROBAR(llega([&] {
		QFrame *f = paso(p, u"Título de YouTube"_s);
		elegir = f ? f->findChild<QPushButton *>(u"arreglar"_s) : nullptr;
		return elegir && elegir->isVisible() && elegir->text() == u"Elegir…"_s;
	}, 5000));
	p.r.botones = {u"Crear una nueva"_s, u"Crear"_s};
	p.r.textos.clear();
	elegir->click();
	COMPROBAR(p.r.textos.join(u' ').contains(u"misma clave"_s));
	// Se creará al transmitir, no ahora.
	COMPROBAR(llega([&] { return detalle(p, u"Título de YouTube"_s).contains(u"al transmitir"_s); }, 5000));
	COMPROBAR(!yt.escrituras.contains(u"insert"_s));

	// «Transmitir a YouTube», con el envío fingido: primero se crea el directo, con
	// el botón en espera, y después se empieza una sola vez.
	int envios = 0;
	bool creadaAntes = false;
	v.arrancarEmision = [&](const DestinoEmision &, bool *) {
		++envios;
		creadaAntes = yt.escrituras.contains(u"insert"_s);
		return QString();
	};
	p.alDialogo([](QDialog *d) {
		en<QCheckBox>(d, u"grabarTambien"_s)->setChecked(false);
		en<QPushButton>(d, u"empezar"_s)->click();
	});
	auto *transmitir = en<QPushButton>(&v, u"transmitir"_s);
	transmitir->click();
	COMPROBAR(envios == 0 && !transmitir->isEnabled() && transmitir->text().contains(u"Preparando"_s));
	v.iniciarTransmision(); // Otro intento mientras tanto no hace nada.
	COMPROBAR(llega([&] { return envios > 0; }, 5000));
	COMPROBAR(envios == 1 && creadaAntes && transmitir->isEnabled());
	indicador->click();
	auto *copiar = en<QPushButton>(&v, u"copiarEnlace"_s);
	COMPROBAR(llega([&] { return copiar->isVisible(); }, 5000));
	copiar->click();
	COMPROBAR(p.r.copiado.startsWith(u"https://youtu.be/"_s) &&
			  en<QLabel>(&v, u"enlaceDirecto"_s)->text() == p.r.copiado);
	foto(&v, u"preparacion-enlace"_s);
	v.detenerTransmision();
	COMPROBAR(!yt.videos.isEmpty() && yt.videos.last().titulo == u"Concierto - 02-01-2027"_s);

	// Nada secreto en el registro.
	const QByteArray registro = leer(motor.carpeta() + u"/registro.log"_s);
	for (const char *secreto : {"secreto-del-cliente", "permiso-secreto", "acceso-secreto", "clave-de-emision"})
		COMPROBAR(!registro.contains(secreto));

	v.preparacion().vigia().fuente = [](const QUuid &) -> obs_source_t * { return nullptr; };
	obs_source_release(viva);
	obs_source_release(negra);

	// Reabierto tras un cierre de golpe, no se pone delante.
	p.ventana.reset();
	QSettings(p.configuracion + u"/ajustes.ini"_s, QSettings::IniFormat).setValue(u"sinCerrar"_s, true);
	p.abrir();
	engancharCanal(p, yt, ahora, navegador);
	p.ventana->preparacion().iniciar();
	esperar(150);
	COMPROBAR(!p.ventana->preparacion().abierta());
	// Y sin programa hoy ni nada tocado, se muestra solo si algo necesita atención.
	p.reabrir();
	engancharCanal(p, yt, el(2027, 1, 4, 12), navegador);
	p.ventana->preparacion().esperaAvisoMs = 200;
	p.ventana->preparacion().iniciar();
	COMPROBAR(!p.ventana->preparacion().abierta());
	esperar(400);
	COMPROBAR(p.ventana->preparacion().abierta()); // La mesa no está dicha.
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
		std::this_thread::sleep_for(std::chrono::seconds(80));
		std::printf("La prueba no termina; la última comprobación fue la de la línea %d\n", ultimaLinea.load());
		std::_Exit(4);
	}).detach();

	QTemporaryDir temporal;
	QString motivo;
	const std::unique_ptr<Motor> motor = Motor::iniciar({temporal.path() + u"/motor"_s, false}, &motivo);
	if (!motor) {
		std::printf("No arranca el motor: %s\n", qPrintable(motivo));
		return 1;
	}
	probar(*motor, temporal.path());
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
