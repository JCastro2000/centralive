// Páginas web, cámara virtual, repetición, división y corte de la grabación,
// presentaciones de PowerPoint y textos en español. Abre ventanas: con lanzador.exe.
// El navegador solo ve archivos locales y 127.0.0.1; la cámara virtual y el
// convertidor de PowerPoint son fingidos. Con una carpeta, guarda capturas.

#include "../motor/parte_vacia.h"
#include "tipos_comun.h"

#include "configurar.h"
#include "monitor.h"
#include "oficina_cierre.h"
#include "espanol.h"
#include "pdf.h"
#include "proceso.h"
#include "web.h"

#include <QDialogButtonBox>
#include <QDirIterator>
#include <QMenu>
#include <QProcess>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>

#include <windows.h>

#include <psapi.h>
#include <tlhelp32.h>

#include <set>

namespace {

// ---- El convertidor fingido -------------------------------------------------

// Hace de convertir_oficina.exe: lo que hace lo dice el propio «.pptx».
int convertidorFingido(const QString &entrada, const QString &carpeta)
{
	const QList<QByteArray> lineas = leer(entrada).split('\n');
	if (lineas.value(0) == "pdf")
		return QFile::copy(QString::fromUtf8(lineas.value(1)), carpeta + u"/presentacion.pdf"_s) ? 0 : 1;
	escribir(carpeta + u"/error"_s, "en este PC no hay PowerPoint ni LibreOffice");
	return 3;
}

// ---- La cámara virtual fingida ------------------------------------------------

struct CamaraFalsa {
	obs_output_t *salida = nullptr;
};
std::atomic<int> cuadrosDeCamara = 0;
std::atomic<uint32_t> colorDeCamara = 0;

void registrarCamaraFalsa()
{
	static obs_output_info info = {};
	info.id = "camara_falsa";
	info.flags = OBS_OUTPUT_VIDEO;
	info.get_name = [](void *) { return "Cámara fingida"; };
	info.create = [](obs_data_t *, obs_output_t *salida) -> void * { return new CamaraFalsa{salida}; };
	info.destroy = [](void *d) { delete static_cast<CamaraFalsa *>(d); };
	info.start = [](void *d) {
		auto *c = static_cast<CamaraFalsa *>(d);
		video_scale_info formato = {};
		formato.format = VIDEO_FORMAT_BGRA;
		formato.width = obs_output_get_width(c->salida);
		formato.height = obs_output_get_height(c->salida);
		obs_output_set_video_conversion(c->salida, &formato);
		return obs_output_begin_data_capture(c->salida, 0);
	};
	info.stop = [](void *d, uint64_t) { obs_output_end_data_capture(static_cast<CamaraFalsa *>(d)->salida); };
	info.raw_video = [](void *, struct video_data *cuadro) {
		uint32_t punto = 0;
		memcpy(&punto, cuadro->data[0] + 540 * cuadro->linesize[0] + 960 * 4, 4);
		colorDeCamara = punto;
		++cuadrosDeCamara;
	};
	obs_register_output(&info);
}

bool camaraEnsena(const QColor &quiero)
{
	return llega([&] {
		const QColor c = QColor::fromRgb(colorDeCamara.load());
		return std::abs(c.red() - quiero.red()) < 60 && std::abs(c.green() - quiero.green()) < 60 &&
			   std::abs(c.blue() - quiero.blue()) < 60;
	});
}

// ---- Procesos -----------------------------------------------------------------

// Los que arrancó este programa, y los suyos.
QList<std::pair<DWORD, QString>> hijos()
{
	QList<std::pair<DWORD, QString>> lista;
	std::set<DWORD> familia{GetCurrentProcessId()};
	const HANDLE foto = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	bool otro = true;
	while (otro) {
		otro = false;
		PROCESSENTRY32W p = {sizeof(p)};
		for (BOOL hay = Process32FirstW(foto, &p); hay; hay = Process32NextW(foto, &p))
			if (familia.count(p.th32ParentProcessID) && !familia.count(p.th32ProcessID)) {
				familia.insert(p.th32ProcessID);
				lista.append({p.th32ProcessID, QString::fromWCharArray(p.szExeFile)});
				otro = true;
			}
	}
	CloseHandle(foto);
	return lista;
}

// Memoria propia (no compartida) del programa y de sus hijos, en MB.
double memoriaMB()
{
	QList<DWORD> ids{GetCurrentProcessId()};
	for (const auto &[id, nombre] : hijos())
		ids.append(id);
	double total = 0;
	for (DWORD id : ids)
		if (const HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id)) {
			PROCESS_MEMORY_COUNTERS_EX m = {};
			if (GetProcessMemoryInfo(h, reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&m), sizeof(m)))
				total += double(m.PrivateUsage) / (1024 * 1024);
			CloseHandle(h);
		}
	return total;
}

QString sonda(const QString &archivo, const QString &que)
{
	QProcess p;
	sinVentana(p);
	p.start(QString::fromUtf8(FFPROBE), {u"-v"_s, u"error"_s, u"-count_frames"_s, u"-select_streams"_s, u"v:0"_s,
										 u"-show_entries"_s, que, u"-of"_s, u"csv=p=0"_s, archivo});
	if (!p.waitForFinished(20000))
		return {};
	return QString::fromUtf8(p.readAllStandardOutput()).trimmed().section(u',', 0, 0);
}
int cuadrosDe(const QString &archivo)
{
	return sonda(archivo, u"stream=nb_read_frames"_s).toInt();
}

// Elige una opción del botón «Más».
void mas(Programa &p, const char *opcion)
{
	p.ventana->findChild<QPushButton *>(u"mas"_s)->click();
	// El menú anterior puede seguir pendiente de borrarse: vale el último.
	const QList<QMenu *> menus = p.ventana->findChildren<QMenu *>(u"menuMas"_s);
	COMPROBAR(!menus.isEmpty());
	if (menus.isEmpty())
		return;
	for (QAction *a : menus.last()->actions())
		if (a->objectName() == QString::fromLatin1(opcion))
			a->trigger();
	menus.last()->close();
	esperar(100);
}

// ---- Las pruebas -----------------------------------------------------------------

void probarEspanol()
{
	QDialogButtonBox botones(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Close |
							 QDialogButtonBox::Save);
	COMPROBAR(botones.button(QDialogButtonBox::Cancel)->text() == u"Cancelar"_s);
	COMPROBAR(botones.button(QDialogButtonBox::Ok)->text() == u"Aceptar"_s);
	COMPROBAR(botones.button(QDialogButtonBox::Close)->text() == u"Cerrar"_s);
	COMPROBAR(botones.button(QDialogButtonBox::Save)->text() == u"Guardar"_s);
	QLineEdit campo(u"algo"_s);
	std::unique_ptr<QMenu> menu(campo.createStandardContextMenu());
	QStringList textos;
	for (QAction *a : menu->actions())
		textos << a->text().section(u'\t', 0, 0);
	COMPROBAR(textos.contains(u"&Copiar"_s) && textos.contains(u"Seleccionar todo"_s));
}

// Lo que dicen los módulos del motor.
void probarMotorEnEspanol()
{
	const auto nombre = [](const char *tipo) { return QString::fromUtf8(obs_source_get_display_name(tipo)); };
	std::printf("filtros: %s, %s; transición: %s\n", qPrintable(nombre("crop_filter")),
				qPrintable(nombre("color_filter")), qPrintable(nombre("swipe_transition")));
	COMPROBAR(!nombre("crop_filter").startsWith(u"Crop"_s));
	obs_properties_t *p = obs_get_source_properties("color_filter");
	obs_property_t *q = obs_properties_get(p, "brightness");
	COMPROBAR(q && QString::fromUtf8(obs_property_description(q)) == u"Luminosidad"_s);
	obs_properties_destroy(p);
}

QString pagina(const QString &ruta, const QByteArray &cuerpo)
{
	escribir(ruta, "<!DOCTYPE html><meta charset=\"utf-8\">" + cuerpo);
	return ruta;
}

void ponerWeb(Programa &p, const QString &direccion, bool transparente = true)
{
	p.r.archivo = direccion;
	agregar(p, TipoContenido::Web, [&](QDialog *d) {
		campo<QLineEdit>(d, "direccion")->setText(direccion);
		campo<QCheckBox>(d, "transparente")->setChecked(transparente);
	});
}

void probarWeb(Motor &motor, Programa &p, const QString &base)
{
	COMPROBAR(!motor.navegadorCargado());
	const double antes = memoriaMB();

	// Una dirección que no vale no cierra la ventana.
	p.alDialogo([&](QDialog *d) {
		campo<QLineEdit>(d, "direccion")->setText(u"javascript:alert(1)"_s);
		QTimer::singleShot(50, d, [d] {
			auto *error = d->findChild<QLabel *>(u"errorWeb"_s);
			COMPROBAR(error && error->isVisible());
			foto(d, "web-ajustes");
			d->reject();
		});
		d->accept();
	});
	const int entradas = int(p.proyecto().entradas().size());
	p.accion(p.ventana.get(), u"Página web…"_s)->trigger();
	esperar(100);
	COMPROBAR(int(p.proyecto().entradas().size()) == entradas);

	QElapsedTimer t;
	t.start();
	ponerWeb(p, pagina(base + u"/roja.html"_s, "<body style=\"background:#dc0000\">"));
	COMPROBAR(motor.navegadorCargado());
	lanzar(p, u"roja"_s);
	COMPROBAR(sale(motor, rojo, 20000));
	std::printf("web: navegador cargado y página al aire en %lld ms\n", t.elapsed());
	esperar(1000);
	const double despues = memoriaMB();
	std::printf("web: memoria propia %.0f MB antes y %.0f MB con una página (+%.0f MB, %d procesos)\n", antes,
				despues, despues - antes, int(hijos().size()));

	// Con fondo transparente se ve lo de debajo (negro); sin él, blanco.
	const QByteArray caja = "<body><div style=\"position:fixed;left:40%;top:40%;width:20%;height:20%;"
							"background:#0000dc\"></div>";
	ponerWeb(p, pagina(base + u"/transparente.html"_s, caja));
	lanzar(p, u"transparente"_s);
	COMPROBAR(sale(motor, azul, 15000));
	COMPROBAR(color(motor.capturar(YT), negro, 100, 100));
	ponerWeb(p, pagina(base + u"/opaca.html"_s, caja), false);
	lanzar(p, u"opaca"_s);
	COMPROBAR(sale(motor, azul, 15000));
	COMPROBAR(sale(motor, blanco, 3000, 100, 100));

	// Ni lee otros archivos, ni abre la cámara, ni puede mandar en el programa: verde
	// solo si las tres cosas fallan.
	const QString secreto = base + u"/secreto.txt"_s;
	escribir(secreto, "ZZSECRETO");
	const QByteArray archivo = QUrl::fromLocalFile(secreto).toEncoded();
	QByteArray curiosa = R"(<body style="background:#444444"><script>
(async () => {
  const tope = (p) => Promise.race([p, new Promise((_, no) => setTimeout(() => no('tope'), 1500))]);
  let leido = false, camara = false;
  for (const u of ['ARCHIVO', 'http://absolute/RUTA']) {
    try { const r = await tope(fetch(u)); if ((await r.text()).includes('ZZSECRETO')) leido = true; } catch (e) {}
    try {
      const t = await tope(new Promise((si, no) => { const x = new XMLHttpRequest(); x.open('GET', u);
        x.onload = () => si(x.responseText); x.onerror = no; x.send(); }));
      if (t.includes('ZZSECRETO')) leido = true;
    } catch (e) {}
  }
  try { await tope(navigator.mediaDevices.getUserMedia({video: true, audio: true})); camara = true; } catch (e) {}
  const nivel = await tope(new Promise((si) => window.obsstudio.getControlLevel(si))).catch(() => -1);
  console.log(leido, camara, nivel);
  document.body.style.background = leido || camara ? '#dc0000' : nivel === 0 ? '#00c800' : '#0000dc';
})();
</script>)";
	curiosa.replace("ARCHIVO", archivo);
	curiosa.replace("RUTA", QUrl::toPercentEncoding(secreto, "/:"));
	ponerWeb(p, pagina(base + u"/curiosa.html"_s, curiosa));
	lanzar(p, u"curiosa"_s);
	COMPROBAR(sale(motor, verde, 20000));

	// Desde 127.0.0.1, y «Actualizar».
	QTcpServer servidor;
	int pedidas = 0;
	QObject::connect(&servidor, &QTcpServer::newConnection, &servidor, [&] {
		while (QTcpSocket *s = servidor.nextPendingConnection())
			QObject::connect(s, &QTcpSocket::readyRead, s, [&pedidas, s] {
				if (!s->readAll().startsWith("GET / "))
					return s->disconnectFromHost();
				const QByteArray cuerpo =
					QByteArray("<body style=\"background:") + (pedidas++ ? "#00c800" : "#0000dc") + "\">";
				s->write("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nCache-Control: no-store\r\n"
						 "Connection: close\r\nContent-Length: " +
						 QByteArray::number(cuerpo.size()) + "\r\n\r\n" + cuerpo);
				s->disconnectFromHost();
			});
	});
	COMPROBAR(servidor.listen(QHostAddress::LocalHost));
	ponerWeb(p, u"http://127.0.0.1:%1/"_s.arg(servidor.serverPort()));
	lanzar(p, u"127.0.0.1"_s);
	COMPROBAR(sale(motor, azul, 15000));
	p.menu(u"127.0.0.1"_s, u"Actualizar la página"_s);
	COMPROBAR(sale(motor, verde, 10000));
	foto(p.ventana.get(), "web-al-aire");
}

void probarCamaraVirtual(Motor &motor, Programa &p)
{
	const QUuid roja = p.id(u"roja fija"_s);
	// Sin registrar: se explica y no hace nada.
	COMPROBAR(!motor.camaraVirtualInstalada());
	p.r.textos.clear();
	mas(p, "camaraVirtual");
	COMPROBAR(p.r.textos.join(u' ').contains(u"no está instalada"_s));
	COMPROBAR(!motor.camaraVirtual());

	registrarCamaraFalsa();
	COMPROBAR(motor.camaraVirtualInstalada());
	p.ventana->sesion().lanzar(roja, {YT});
	p.ventana->sesion().lanzar(p.id(u"verde"_s), {SALA});
	const auto elegir = [&](const QString &cual) {
		mas(p, "camaraVirtual");
		auto *menu = p.ventana->findChild<QMenu *>(u"menuCamara"_s);
		COMPROBAR(menu);
		for (QAction *a : menu->actions())
			if (a->text() == cual)
				a->trigger();
		menu->close();
		esperar(100);
	};
	elegir(u"Enseñar Sala"_s);
	COMPROBAR(motor.camaraVirtual() && motor.salidaCamaraVirtual() == SALA);
	COMPROBAR(camaraEnsena(verde));
	COMPROBAR(p.ventana->configuracion().camaraSalida == SALA.toString(QUuid::WithoutBraces));
	// Con ella en marcha no se cambia el video.
	Configuracion c = p.ventana->configuracion();
	c.cuadros = 25;
	COMPROBAR(!motor.aplicarConfiguracion(c).isEmpty());
	elegir(u"Enseñar YouTube"_s);
	COMPROBAR(camaraEnsena(rojo));
	elegir(u"Apagar la cámara virtual"_s);
	COMPROBAR(!motor.camaraVirtual());
	const int quedan = cuadrosDeCamara;
	esperar(200);
	COMPROBAR(cuadrosDeCamara == quedan);
	// Si se quita la salida que enseña, se apaga sola.
	p.ventana->agregarSalida(u"Patio"_s);
	const QUuid patio = p.proyecto().salidas().last().id;
	COMPROBAR(motor.iniciarCamaraVirtual(patio).isEmpty());
	p.ventana->quitarSalida(patio);
	esperar(100);
	COMPROBAR(!motor.camaraVirtual());
}

void probarRepeticionYGrabacion(Motor &motor, Programa &p, const QString &base, const QString &video)
{
	const QString carpeta = base + u"/grabado"_s;
	Configuracion c = p.ventana->configuracion();
	c.carpeta = carpeta;
	c.repeticionSegundos = 5;
	c.grabacionSimple = false;
	c.codificadorGrabacion = u"obs_x264"_s;
	c.ajustesGrabacion = {{u"rate_control"_s, u"CRF"_s}, {u"crf"_s, 23}, {u"keyint_sec"_s, 1},
						  {u"preset"_s, u"ultrafast"_s}};
	c.dividirMinutos = 1; // Dos segundos en esta prueba.
	COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());

	// Algo que se mueva, para que haya datos que cortar.
	Entrada e = nuevaEntrada(TipoContenido::Video, u"Movimiento"_s, video);
	e.contenido.repetir = true;
	Proyecto proyecto = p.proyecto();
	const QUuid movimiento = proyecto.agregar(e);
	p.ventana->usarSinGuardar(proyecto, u"Extras"_s);
	p.ventana->sesion().lanzar(movimiento, {YT});

	// Repetición y grabación a la vez, sin estorbarse.
	auto *guardar = p.ventana->findChild<QPushButton *>(u"guardarRepeticion"_s);
	COMPROBAR(guardar && !guardar->isVisible());
	mas(p, "repeticion");
	COMPROBAR(motor.repeticion() && guardar->isVisible());
	COMPROBAR(motor.grabar(carpeta).isEmpty());
	const QString primero = motor.archivoGrabacion();

	// La división por tiempo: archivos nuevos solos, y todos se abren.
	const auto partes = [&] { return QDir(carpeta).entryList({u"*.mkv"_s}, QDir::Files, QDir::Name); };
	COMPROBAR(llega([&] { return partes().size() >= 3; }, 9000));
	guardar->click();
	COMPROBAR(llega([&] { return p.ventana->findChild<QPushButton *>(u"agregarRepeticion"_s) != nullptr; }, 8000));
	COMPROBAR(motor.grabando());
	foto(p.ventana.get(), "repeticion-guardada");
	const QStringList repeticiones =
		QDir(carpeta).entryList({u"Repetición*.mkv"_s}, QDir::Files, QDir::Name);
	COMPROBAR(repeticiones.size() == 1);
	const QString repeticion = carpeta + u'/' + repeticiones.value(0);
	const int cuadros = cuadrosDe(repeticion);
	std::printf("repetición: %d cuadros guardados (se piden 5 s a 30)\n", cuadros);
	COMPROBAR(cuadros > 60 && cuadros <= 7 * 30);
	const int entradas = int(p.proyecto().entradas().size());
	if (auto *a = p.ventana->findChild<QPushButton *>(u"agregarRepeticion"_s))
		a->click();
	esperar(100);
	COMPROBAR(int(p.proyecto().entradas().size()) == entradas + 1);
	// Apagarla no toca la grabación.
	mas(p, "repeticion");
	COMPROBAR(!motor.repeticion() && motor.grabando() && !guardar->isVisible());
	motor.detenerGrabacion();
	// Al volver, quien escribe el archivo ya terminó: cerrar el programa no deja nada a medias.
	for (const auto &[id, nombre] : hijos())
		COMPROBAR(nombre.compare(u"obs-ffmpeg-mux.exe"_s, Qt::CaseInsensitive) != 0);
	int enteras = 0, total = 0;
	for (const QString &nombre : partes())
		if (!nombre.startsWith(u"Repetición"_s)) {
			const int n = cuadrosDe(carpeta + u'/' + nombre);
			enteras += n > 0;
			std::printf("  parte %s: %lld bytes, %d cuadros, duración «%s», vídeo «%s»\n", qPrintable(nombre),
						static_cast<long long>(QFileInfo(carpeta + u'/' + nombre).size()), n,
						qPrintable(sonda(carpeta + u'/' + nombre, u"format=duration"_s)),
						qPrintable(sonda(carpeta + u'/' + nombre, u"stream=codec_name"_s)));
			++total;
		}
	std::printf("división: %d archivos y los %d se abren\n", total, enteras);
	COMPROBAR(total >= 3 && enteras == total && QFile::exists(primero));
	// La parte vacía que puede dejar un corte se reconoce, y una con grabación no: la
	// cabecera sola es lo que hay antes del primer grupo de cuadros.
	{
		QFile entero(primero);
		COMPROBAR(entero.open(QIODevice::ReadOnly));
		const QByteArray datos = entero.readAll();
		const qsizetype grupo = datos.indexOf(QByteArray("\x1f\x43\xb6\x75", 4));
		COMPROBAR(grupo > 0 && grupo < 64 * 1024);
		QFile solo(base + u"/solo-cabecera.mkv"_s);
		COMPROBAR(solo.open(QIODevice::WriteOnly));
		solo.write(datos.left(grupo));
		solo.close();
		COMPROBAR(parteVacia(solo.fileName()) && !parteVacia(primero));
		COMPROBAR(cuadrosDe(solo.fileName()) == 0);
		// Otro formato no se toca.
		COMPROBAR(QFile::copy(solo.fileName(), base + u"/solo-cabecera.mp4"_s));
		COMPROBAR(!parteVacia(base + u"/solo-cabecera.mp4"_s));
	}

	// Un corte a la fuerza de quien escribe el MKV: lo grabado se puede abrir.
	c.dividirMinutos = 0;
	c.convertirAMp4 = true;
	COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
	COMPROBAR(motor.grabar(base + u"/cortado"_s).isEmpty());
	const QString cortado = motor.archivoGrabacion();
	COMPROBAR(llega([&] { return QFileInfo(cortado).size() > 2500 * 1024; }, 12000));
	int muertos = 0;
	for (const auto &[id, nombre] : hijos())
		if (nombre.compare(u"obs-ffmpeg-mux.exe"_s, Qt::CaseInsensitive) == 0)
			if (const HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, id)) {
				muertos += TerminateProcess(h, 1) != 0;
				CloseHandle(h);
			}
	COMPROBAR(muertos == 1);
	COMPROBAR(llega([&] { return !motor.grabando(); }, 8000));
	const int salvados = cuadrosDe(cortado);
	std::printf("corte a la fuerza: %lld KB y %d cuadros que se pueden leer\n", QFileInfo(cortado).size() / 1024,
				salvados);
	COMPROBAR(salvados > 30);
	COMPROBAR(p.ventana->alertas().join(u' ').contains(u"grabación se detuvo"_s));

	// Copia en MP4 al terminar.
	COMPROBAR(motor.grabar(base + u"/mp4"_s).isEmpty());
	const QString mkv = motor.archivoGrabacion();
	COMPROBAR(llega([&] { return motor.cuadrosGrabados() > 20; }, 6000));
	motor.detenerGrabacion();
	const QString mp4 = mkv.left(mkv.size() - 4) + u".mp4"_s;
	COMPROBAR(llega([&] { return QFile::exists(mp4) && cuadrosDe(mp4) > 10; }, 8000));
}

// La conversión no cierra a la fuerza un PowerPoint en el que la persona tiene algo.
void probarCierreDePowerPoint()
{
	COMPROBAR(!tieneVentanaVisible(GetCurrentProcessId()));
	{
		QWidget ventana;
		ventana.show();
		esperar(50);
		COMPROBAR(tieneVentanaVisible(GetCurrentProcessId()));
	}
	COMPROBAR(sePuedeCerrar(false, -1) && sePuedeCerrar(false, 0) && sePuedeCerrar(false, 1));
	COMPROBAR(!sePuedeCerrar(true, 0) && !sePuedeCerrar(false, 2));
}

// ---- Cuando el navegador falla ---------------------------------------------

QString aviso(Programa &p)
{
	QStringList textos;
	for (QLabel *l : p.ventana->findChildren<QLabel *>())
		textos << l->text();
	return textos.join(u'\n');
}

// En un proceso aparte, con una carpeta del navegador a la que le faltan archivos: el
// programa sigue grabando y lanzando, y la página queda como un recuadro.
int sinNavegador(const QString &carpeta)
{
	QTemporaryDir temporal;
	const QString base = temporal.path();
	OpcionesMotor opciones;
	opciones.configuracion = base + u"/motor"_s;
	opciones.escuchar = false;
	opciones.carpetaNavegador = carpeta;
	QString motivo;
	std::unique_ptr<Motor> motor = Motor::iniciar(opciones, &motivo);
	if (!motor)
		return 1;
	{
		Programa p(*motor, base + u"/configuracion"_s);
		motor->ponerTransicion(YT, Transicion::Corte);
		p.ventana->usarSinGuardar({}, u"Sin navegador"_s);
		Proyecto proyecto;
		proyecto.agregar(entrada(u"verde"_s, TipoContenido::Imagen, pintar(base + u"/v.png"_s, verde)));
		p.ventana->usarSinGuardar(proyecto, u"Sin navegador"_s);
		COMPROBAR(motor->grabar(base + u"/grabado"_s).isEmpty());
		escribir(base + u"/a.html"_s, "<body style=\"background:#dc0000\">");
		ponerWeb(p, base + u"/a.html"_s);
		lanzar(p, u"a"_s);
		COMPROBAR(!motor->navegadorCargado());
		COMPROBAR(llega([&] { return aviso(p).contains(u"no se puede mostrar la página"_s); }, 4000));
		const int antes = motor->cuadrosGrabados();
		lanzar(p, u"verde"_s);
		COMPROBAR(sale(*motor, verde, 6000));
		COMPROBAR(motor->grabando() && llega([&] { return motor->cuadrosGrabados() > antes + 15; }, 5000));
		motor->detenerGrabacion();
	}
	motor.reset();
	std::printf("sin navegador: %d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}

void probarArchivosAusentes(const QString &base)
{
	// Vacía, y con el módulo pero sin Chromium.
	for (const QString &nombre : {u"vacia"_s, u"incompleta"_s}) {
		const QString carpeta = base + u'/' + nombre;
		QDir().mkpath(carpeta);
		if (nombre == u"incompleta"_s)
			QFile::copy(QCoreApplication::applicationDirPath() + u"/../../core/obs-browser/obs-browser.dll"_s,
						carpeta + u"/obs-browser.dll"_s);
		QProcess hijo;
		sinVentana(hijo);
		hijo.setProcessChannelMode(QProcess::ForwardedChannels);
		hijo.start(QCoreApplication::applicationFilePath(), {u"--sin-navegador"_s, carpeta});
		COMPROBAR(hijo.waitForFinished(40000) && hijo.exitStatus() == QProcess::NormalExit && hijo.exitCode() == 0);
	}
}

// Salir sin apagar el motor, con el navegador en marcha. «orden»: exit() desde el propio
// programa; «fuera»: un hilo cuyo arranque es ExitProcess, que es como lo manda salir otro
// programa (el «timeout» de Git Bash, por ejemplo). El módulo del navegador no debe
// acabar en abort (0xc0000409).
int salirSinCerrar(const QString &modo, const QString &base)
{
	OpcionesMotor opciones;
	opciones.configuracion = base + u"/motor-"_s + modo;
	opciones.escuchar = false;
	QString motivo;
	std::unique_ptr<Motor> motor = Motor::iniciar(opciones, &motivo);
	if (!motor || !motor->cargarNavegador(&motivo))
		return 9;
	obs_source_create_private("browser_source", "salida", nullptr);
	esperar(2000);
	if (modo == u"orden"_s)
		std::exit(0);
	CreateThread(nullptr, 0, reinterpret_cast<LPTHREAD_START_ROUTINE>(&ExitProcess), nullptr, 0, nullptr);
	Sleep(20000);
	return 8;
}

void probarSalidasSinCerrar(const QString &base)
{
	for (const QString &modo : {u"orden"_s, u"fuera"_s}) {
		QProcess hijo;
		sinVentana(hijo);
		hijo.setProcessChannelMode(QProcess::ForwardedChannels);
		hijo.start(QCoreApplication::applicationFilePath(), {u"--salir-sin-cerrar"_s, modo, base});
		COMPROBAR(hijo.waitForFinished(40000));
		// 1: la red de seguridad lo terminó antes de que el módulo abortara. 0: no hizo falta.
		std::printf("salir sin cerrar (%s): código %08x\n", qPrintable(modo), unsigned(hijo.exitCode()));
		COMPROBAR(hijo.exitCode() == 0 || hijo.exitCode() == 1);
	}
}

// Un servidor en este PC: lo que responde a «/» se cambia desde la prueba.
struct Sitio {
	QTcpServer servidor;
	QByteArray estado = "200 OK";
	QByteArray cuerpo;

	Sitio()
	{
		QObject::connect(&servidor, &QTcpServer::newConnection, &servidor, [this] {
			while (QTcpSocket *s = servidor.nextPendingConnection())
				QObject::connect(s, &QTcpSocket::readyRead, s, [this, s] {
					s->readAll();
					s->write("HTTP/1.1 " + estado +
							 "\r\nContent-Type: text/html\r\nCache-Control: no-store\r\n"
							 "Connection: close\r\nContent-Length: " +
							 QByteArray::number(cuerpo.size()) + "\r\n\r\n" + cuerpo);
					s->disconnectFromHost();
				});
		});
		servidor.listen(QHostAddress::LocalHost);
	}
	QString direccion(const char *esquema = "http") const
	{
		return u"%1://127.0.0.1:%2/"_s.arg(QString::fromLatin1(esquema)).arg(servidor.serverPort());
	}
};

int matar(const QString &programa)
{
	int muertos = 0;
	for (const auto &[id, nombre] : hijos())
		if (nombre.compare(programa, Qt::CaseInsensitive) == 0)
			if (const HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, id)) {
				muertos += TerminateProcess(h, 1) != 0;
				CloseHandle(h);
			}
	return muertos;
}

void probarProcesoQueMuere(Motor &motor, Programa &p, const QString &base)
{
	Sitio sitio;
	sitio.cuerpo = "<body style=\"background:#00c800\">";
	ponerWeb(p, sitio.direccion());
	const QUuid web = p.proyecto().entradas().last().id;
	p.ventana->sesion().lanzar(web, {YT});
	COMPROBAR(sale(motor, verde, 15000));
	COMPROBAR(motor.grabar(base + u"/con-web"_s).isEmpty());
	esperar(500);
	const QString clave = u"caida:"_s + web.toString();
	const auto banda = [&]() -> QFrame * {
		for (QFrame *f : p.ventana->findChildren<QFrame *>(u"alerta"_s))
			if (f->property("clave").toString() == clave)
				return f;
		return nullptr;
	};
	const auto dice = [&](const QString &que) {
		if (QFrame *f = banda())
			for (QLabel *l : f->findChildren<QLabel *>())
				if (l->text().contains(que))
					return true;
		return false;
	};
	const auto marca = [&] {
		QStringList textos;
		for (QLabel *l : p.ventana->findChildren<QLabel *>(u"marca"_s))
			if (!l->isHidden())
				textos << l->text();
		return textos.join(u' ');
	};

	// Muere: se avisa, se marca y vuelve sola. Se nota porque el sitio ya responde
	// otra cosa. Solo se matan procesos que descienden de esta prueba.
	sitio.cuerpo = "<body style=\"background:#0000dc\">";
	const int muertos = matar(u"obs-browser-page.exe"_s);
	COMPROBAR(muertos > 0);
	const int antes = motor.cuadrosGrabados();
	COMPROBAR(llega([&] { return dice(u"se ha vuelto a cargar"_s); }, 8000));
	COMPROBAR(dice(u"Está al aire"_s) && marca().contains(u"Se recargó sola"_s));
	const bool sola = sale(motor, azul, 15000);
	std::printf("navegador: %d procesos muertos; la página %s sola\n", muertos, sola ? "vuelve" : "NO vuelve");
	COMPROBAR(sola);
	esperar(1500);
	COMPROBAR(motor.grabando() && motor.cuadrosGrabados() > antes + 20);
	foto(p.ventana.get(), "pagina-caida");

	// Otra vez antes de un minuto: ya no se insiste.
	esperar(500);
	sitio.cuerpo = "<body style=\"background:#00c800\">";
	COMPROBAR(matar(u"obs-browser-page.exe"_s) > 0);
	COMPROBAR(llega([&] { return dice(u"Ha vuelto a fallar"_s); }, 8000));
	COMPROBAR(marca().contains(u"Página caída"_s));
	esperar(3000);
	COMPROBAR(!color(motor.capturar(YT), verde));
	// Las demás entradas siguen.
	p.ventana->sesion().lanzar(p.id(u"roja fija"_s), {YT});
	COMPROBAR(sale(motor, rojo, 5000));
	p.ventana->sesion().lanzar(web, {YT});
	QPushButton *actualizarla = banda() ? banda()->findChild<QPushButton *>(u"actualizarPagina"_s) : nullptr;
	COMPROBAR(actualizarla);
	const int antesMarcas = int(marca().count(u"Página caída"_s));
	if (actualizarla)
		actualizarla->click();
	COMPROBAR(sale(motor, verde, 15000));
	// Solo se quita la suya: las otras páginas que cayeron con ella siguen marcadas.
	COMPROBAR(llega([&] { return !banda() && marca().count(u"Página caída"_s) == antesMarcas - 1; }));
	motor.detenerGrabacion();
}

// Lo que ve el público cuando la página no carga, y el aviso a quien opera.
void probarPaginasQueNoCargan(Motor &motor, Programa &p, const QString &base)
{
	Sitio falta;
	falta.estado = "404 Not Found";
	Sitio sinCifrar;
	QTcpServer cerrado;
	cerrado.listen(QHostAddress::LocalHost);
	const QString nadie = u"http://127.0.0.1:%1/"_s.arg(cerrado.serverPort());
	cerrado.close();

	// Un certificado que nadie reconoce, con el openssl que haya en este PC.
	const QString openssl = u"C:/Program Files/Git/mingw64/bin/openssl.exe"_s;
	QProcess cifrado;
	QString malo;
	if (QFile::exists(openssl) &&
		hecho(openssl, {u"req"_s, u"-x509"_s, u"-newkey"_s, u"rsa:2048"_s, u"-nodes"_s, u"-days"_s, u"1"_s,
						u"-subj"_s, u"/CN=127.0.0.1"_s, u"-keyout"_s, base + u"/clave.pem"_s, u"-out"_s,
						base + u"/cert.pem"_s})) {
		QTcpServer libre;
		libre.listen(QHostAddress::LocalHost);
		const quint16 puerto = libre.serverPort();
		libre.close();
		sinVentana(cifrado);
		cifrado.start(openssl, {u"s_server"_s, u"-quiet"_s, u"-accept"_s, u"127.0.0.1:%1"_s.arg(puerto), u"-key"_s,
								base + u"/clave.pem"_s, u"-cert"_s, base + u"/cert.pem"_s, u"-www"_s});
		cifrado.waitForStarted();
		esperar(400);
		malo = u"https://127.0.0.1:%1/"_s.arg(puerto);
	} else {
		std::printf("sin openssl: el certificado malo no se prueba\n");
	}

	const std::pair<const char *, QString> casos[] = {
		{"nadie escucha", nadie}, {"error 404", falta.direccion()}, {"certificado malo", malo}};
	for (const auto &[que, direccion] : casos) {
		if (direccion.isEmpty())
			continue;
		p.ventana->sesion().lanzar(p.id(u"roja fija"_s), {YT});
		COMPROBAR(sale(motor, rojo, 5000));
		Entrada e = nuevaEntrada(TipoContenido::Web, QString::fromLatin1(que), direccion);
		Proyecto proyecto = p.proyecto();
		const QUuid id = proyecto.agregar(e);
		p.ventana->usarSinGuardar(proyecto, u"Extras"_s);
		p.ventana->sesion().lanzar(id, {YT});
		// Se mira todo lo que sale mientras falla: nada de la página de error.
		int masClaros = 0;
		QElapsedTimer t;
		t.start();
		while (t.elapsed() < 2500) {
			esperar(40);
			const QImage imagen = motor.capturar(YT);
			if (!color(imagen, rojo))
				masClaros = std::max(masClaros, claros(imagen));
		}
		// Que nadie escuche tarda unos segundos en saberse.
		llega([&] { return p.ventana->alertas().join(u' ').contains(u"no carga"_s); }, 8000);
		const bool negroAlFinal = color(motor.capturar(YT), negro) && claros(motor.capturar(YT)) == 0;
		const QString avisos = p.ventana->alertas().join(u' ');
		std::printf("página, %s: %s; puntos claros como mucho %d; avisos: %s\n", que,
					negroAlFinal ? "no se ve nada" : "SE VE ALGO", masClaros, qPrintable(avisos));
		COMPROBAR(negroAlFinal);
		COMPROBAR(avisos.contains(u"no carga"_s));
		foto(p.ventana.get(), que);
	}
	// Al quitarla se quita el aviso.
	p.ventana->sesion().lanzar(p.id(u"roja fija"_s), {YT});
	COMPROBAR(!p.ventana->alertas().join(u' ').contains(u"no carga"_s));
	if (cifrado.state() != QProcess::NotRunning) {
		cifrado.kill();
		cifrado.waitForFinished(3000);
	}
}

// La repetición mientras se transmite: sin codificar otra vez, sin perder cuadros y
// recortando al llegar al límite de memoria.
void probarRepeticionAlTransmitir(Motor &motor, const QString &base)
{
	QTcpServer libre;
	libre.listen(QHostAddress::LocalHost);
	const quint16 puerto = libre.serverPort();
	libre.close();
	QProcess receptor;
	sinVentana(receptor);
	const QString recibido = base + u"/recibido.flv"_s;
	receptor.start(QString::fromUtf8(FFMPEG),
				   {u"-v"_s, u"error"_s, u"-listen"_s, u"1"_s, u"-i"_s, u"rtmp://127.0.0.1:%1/vivo/x"_s.arg(puerto),
					u"-c"_s, u"copy"_s, u"-y"_s, recibido});
	receptor.waitForStarted();
	esperar(300);

	Configuracion c = motor.configuracion();
	const Configuracion antes = c;
	c.codificador = u"obs_x264"_s;
	c.ajustesCodificador = {{u"bitrate"_s, 6000}, {u"keyint_sec"_s, 1}, {u"preset"_s, u"ultrafast"_s}};
	c.repeticionSegundos = 600;
	// Menos de lo que deja elegir la ventana, para llegar al límite en segundos.
	c.repeticionMB = 2;
	c.formato = u"mkv"_s;
	COMPROBAR(motor.aplicarConfiguracion(c).isEmpty());
	DestinoEmision destino;
	destino.protocolo = u"RTMP"_s;
	destino.servidor = u"rtmp://127.0.0.1:%1/vivo"_s.arg(puerto);
	destino.clave = u"x"_s;
	COMPROBAR(motor.transmitir(destino).isEmpty());
	COMPROBAR(llega([&] { return motor.estadoTransmision().conectada; }, 8000));
	esperar(1000);
	const auto codificadores = [] {
		int n = 0;
		obs_enum_encoders(
			[](void *t, obs_encoder_t *e) {
				*static_cast<int *>(t) += obs_encoder_active(e);
				return true;
			},
			&n);
		return n;
	};
	const int activos = codificadores();
	const EstadoTransmision sin = motor.estadoTransmision();
	const QString carpeta = base + u"/al-transmitir"_s;
	COMPROBAR(motor.iniciarRepeticion(carpeta).isEmpty());
	esperar(6000);
	COMPROBAR(motor.repeticion());
	const EstadoTransmision con = motor.estadoTransmision();
	std::printf("repetición al transmitir: %d codificadores activos antes y %d después; perdidos al codificar "
				"+%d, en la red +%d\n",
				activos, codificadores(), con.perdidosCodificacion - sin.perdidosCodificacion,
				con.perdidosRed - sin.perdidosRed);
	COMPROBAR(activos == 2 && codificadores() == activos);
	COMPROBAR(con.perdidosCodificacion - sin.perdidosCodificacion <= 3 && con.perdidosRed == sin.perdidosRed);
	// Parar la transmisión no la toca.
	motor.detenerTransmision();
	esperar(500);
	COMPROBAR(motor.repeticion());
	COMPROBAR(motor.guardarRepeticion().isEmpty());
	const auto guardadas = [&] { return QDir(carpeta).entryList({u"Repetición*.mkv"_s}, QDir::Files); };
	COMPROBAR(llega([&] { return !guardadas().isEmpty() && QFileInfo(carpeta + u'/' + guardadas().first()).size() > 0; },
					8000));
	esperar(500);
	const QString archivo = carpeta + u'/' + guardadas().value(0);
	const qint64 kb = QFileInfo(archivo).size() / 1024;
	const int cuadros = cuadrosDe(archivo);
	std::printf("repetición con 2 MB de límite: %lld KB y %d cuadros tras 6 s\n", kb, cuadros);
	COMPROBAR(kb > 200 && kb < 2700 && cuadros > 10);
	motor.detenerRepeticion();
	// Y con la grabación en marcha, se usa su codificador.
	COMPROBAR(motor.grabar(carpeta).isEmpty());
	esperar(500);
	const int grabando = codificadores();
	COMPROBAR(motor.iniciarRepeticion(carpeta).isEmpty());
	esperar(500);
	COMPROBAR(codificadores() == grabando);
	motor.detenerRepeticion();
	motor.detenerGrabacion();
	receptor.waitForFinished(5000);
	if (receptor.state() != QProcess::NotRunning) {
		receptor.kill();
		receptor.waitForFinished(2000);
	}
	COMPROBAR(motor.aplicarConfiguracion(antes).isEmpty());
}

void probarPresentaciones(Motor &motor, Programa &p, const QString &base)
{
	const QString pdf = crearPdf(base + u"/hecha.pdf"_s, {verde, azul});
	const QString buena = base + u"/Anuncios.pptx"_s;
	escribir(buena, "pdf\n" + pdf.toUtf8());
	ConversionPdf::programaOficina = QCoreApplication::applicationFilePath();
	p.r.archivo = buena;
	p.accion(p.ventana.get(), u"Presentación…"_s)->trigger();
	esperar(60);
	lanzar(p, u"Anuncios"_s);
	COMPROBAR(sale(motor, verde, 8000));
	COMPROBAR(motor.medio(p.id(u"Anuncios"_s)).elementos == 2);

	const QString mala = base + u"/Sin programa.pptx"_s;
	escribir(mala, "nada\n");
	p.r.archivo = mala;
	p.accion(p.ventana.get(), u"Presentación…"_s)->trigger();
	const auto dice = [&](const QString &que) {
		for (QLabel *l : p.ventana->findChildren<QLabel *>())
			if (l->text().contains(que))
				return true;
		return false;
	};
	COMPROBAR(llega([&] { return dice(u"ni LibreOffice"_s); }, 6000));
	ConversionPdf::programaOficina.clear();

	// El de verdad, sin llegar a abrir nada: no es una presentación.
	const QString carpeta = base + u"/oficina"_s;
	QDir().mkpath(carpeta);
	COMPROBAR(!hecho(QCoreApplication::applicationDirPath() + u"/convertir_oficina.exe"_s, {pdf, carpeta}));
	COMPROBAR(leer(carpeta + u"/error"_s).contains("PowerPoint"));
}

// A 1366 de ancho y el alto de una pantalla de 768 (con y sin avisos), con un video
// al aire, la primera fila de la bóveda se ve entera.
void probarFilaEntera(Motor &motor, Programa &p)
{
	const QUuid video = p.id(u"Movimiento"_s);
	p.ventana->sesion().lanzar(video, {YT, SALA});
	const auto corta = [&] {
		int falta = 0;
		for (QFrame *r : p.ventana->findChildren<QFrame *>(u"recuadro"_s)) {
			if (!r->isVisible() || r->y() > 10)
				continue;
			QWidget *visor = r->parentWidget()->parentWidget();
			falta = std::max(falta, r->mapTo(visor, QPoint(0, r->height())).y() - visor->height());
		}
		return falta;
	};
	// 736: el de las capturas; 697: el que queda con la ventana maximizada a 768.
	for (const int alto : {768, 736, 697}) {
		p.ventana->resize(1366, alto);
		esperar(500);
		int avisos = 0;
		for (QFrame *f : p.ventana->findChildren<QFrame *>(u"alerta"_s))
			avisos += f->isVisible();
		Pantalla *monitor = nullptr;
		for (QWidget *w : p.ventana->findChildren<QWidget *>())
			if (!monitor)
				monitor = dynamic_cast<Pantalla *>(w);
		std::printf("fila de la bóveda a 1366x%d (%d aviso): se corta %d; imagen de %d de alto\n", alto, avisos,
					corta(), monitor ? monitor->height() : -1);
		COMPROBAR(corta() <= 0);
		COMPROBAR(p.ventana->height() == alto);
		foto(p.ventana.get(), qPrintable(u"fila-%1"_s.arg(alto)));
	}
	COMPROBAR(motor.medio(video).hay);
	p.ventana->resize(1440, 900);
	esperar(200);
}

// La barra de arriba con todo encendido, y las opciones, a los dos tamaños pedidos.
void retratar(Motor &motor, Programa &p)
{
	QTcpServer libre;
	libre.listen(QHostAddress::LocalHost);
	const quint16 puerto = libre.serverPort();
	libre.close();
	QProcess receptor;
	sinVentana(receptor);
	receptor.start(QString::fromUtf8(FFMPEG),
				   {u"-v"_s, u"error"_s, u"-listen"_s, u"1"_s, u"-i"_s, u"rtmp://127.0.0.1:%1/vivo/x"_s.arg(puerto),
					u"-f"_s, u"null"_s, u"-"_s});
	receptor.waitForStarted();
	esperar(300);

	Configuracion c = p.ventana->configuracion();
	c.grabacionSimple = true;
	c.convertirAMp4 = false;
	c.carpeta = p.configuracion + u"/grabaciones"_s;
	c.servicio = u"personalizado"_s;
	c.servidor = u"rtmp://127.0.0.1:%1/vivo"_s.arg(puerto);
	c.reconectar = false;
	COMPROBAR(p.ventana->aplicarConfiguracion(c, u"x"_s).isEmpty());
	p.ventana->iniciarTransmision();
	COMPROBAR(llega([&] { return motor.estadoTransmision().conectada; }, 8000));
	COMPROBAR(motor.grabar(c.carpeta).isEmpty());
	COMPROBAR(motor.iniciarCamaraVirtual(YT).isEmpty());
	p.ventana->alternarRepeticion();
	// El cronómetro aparece al segundo.
	auto *tiempo = p.ventana->findChild<QLabel *>(u"tiempo"_s);
	COMPROBAR(tiempo && llega([&] { return !tiempo->text().isEmpty(); }, 3000));
	p.ventana->sesion().ponerEnPrevio(p.proyecto().entradas().first().id);
	esperar(200);
	auto *mesa = p.ventana->findChild<QLabel *>(u"estadoMesa"_s);
	COMPROBAR(mesa && motor.repeticion() && motor.grabando());
	// Lo más ancho que puede ponerse la cabecera de la bóveda: muchos recibidos y teléfonos.
	if (auto *b = p.ventana->findChild<QPushButton *>(u"recibidos"_s)) {
		b->setText(u"Recibidos (99)"_s);
		b->show();
	}
	if (auto *b = p.ventana->findChild<QPushButton *>(u"telefonos"_s))
		b->setText(QString(QChar(0xE8EA)) + u" 99"_s);
	COMPROBAR(p.ventana->findChild<QPushButton *>(u"verTodo"_s));
	for (const QSize tamano : {QSize(1366, 768), QSize(1440, 900)}) {
		p.ventana->resize(tamano);
		// El más largo de los estados de la mesa.
		if (mesa)
			mesa->setText(u"● Mesa: comprobando"_s);
		esperar(300);
		const int minimo = p.ventana->minimumSizeHint().width();
		std::printf("barra a %d: ancho mínimo %d\n", tamano.width(), minimo);
		// Con sitio de sobra para un icono más.
		COMPROBAR(minimo <= 1366 - 50);
		COMPROBAR(p.ventana->width() == tamano.width());
		foto(p.ventana.get(), qPrintable(u"barra-%1"_s.arg(tamano.width())));
		for (const QString &seccion : {u"general"_s, u"emision"_s, u"grabacion"_s}) {
			p.ventana->abrirConfiguracion(seccion);
			esperar(200);
			foto(p.ventana.get(), qPrintable(u"config-%1-%2"_s.arg(seccion).arg(tamano.width())));
			p.ventana->cerrarConfiguracion();
		}
	}
	// Dos avisos a la vez y la pestaña «Orden», al tamaño más pequeño.
	p.ventana->resize(1366, 768);
	COMPROBAR(motor.guardarRepeticion().isEmpty());
	Proyecto proyecto = p.proyecto();
	const QUuid rota = proyecto.agregar(nuevaEntrada(TipoContenido::Web, u"Marcador"_s, u"C:/no/esta.html"_s));
	p.ventana->usarSinGuardar(proyecto, u"Extras"_s);
	p.ventana->sesion().ponerEnPrevio(rota);
	COMPROBAR(llega([&] { return p.ventana->alertas().size() >= 2; }, 8000));
	QPushButton *orden = nullptr;
	for (QPushButton *b : p.ventana->findChildren<QPushButton *>())
		if (b->text() == u"Orden"_s && b->isVisible())
			orden = b;
	COMPROBAR(orden);
	if (orden)
		orden->click();
	esperar(400);
	int aLaVista = 0;
	for (QFrame *f : p.ventana->findChildren<QFrame *>(u"alerta"_s))
		aLaVista += f->isVisible();
	COMPROBAR(aLaVista == 1);
	foto(p.ventana.get(), "dos-avisos-orden-1366");
	p.ventana->alternarRepeticion();
	motor.detenerGrabacion();
	motor.detenerTransmision();
	motor.detenerCamaraVirtual();
	receptor.kill();
	receptor.waitForFinished(3000);
}

} // namespace

// Windows cierra la sesión mientras se graba: se termina la grabación antes de contestar.
void probarFinDeSesion(Motor &motor, Programa &p)
{
	bool avisado = false;
	p.ventana->alFinDeSesion = [&avisado] { avisado = true; };
	const QString carpeta = p.ventana->configuracion().carpeta;
	COMPROBAR(motor.grabar(carpeta).isEmpty());
	esperar(600);
	SendMessageW(reinterpret_cast<HWND>(p.ventana->winId()), WM_ENDSESSION, TRUE, 0);
	COMPROBAR(avisado && !motor.ocupado());
	p.ventana->alFinDeSesion = nullptr;
	p.ventana->avisarCierreInesperado();
	COMPROBAR(p.ventana->alertas().contains(u"Se cerró de forma inesperada"_s));
}

int main(int argc, char *argv[])
{
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	const bool hijoSinNavegador = argc == 3 && QByteArray(argv[1]) == "--sin-navegador";
	// Cuando la prueba del convertidor lo llama.
	if (argc == 3 && QString::fromLocal8Bit(argv[1]).endsWith(u".pptx"_s)) {
		QCoreApplication aplicacion(argc, argv);
		return convertidorFingido(aplicacion.arguments().at(1), aplicacion.arguments().at(2));
	}
	if (enEscritorioVisible()) {
		std::fputs("Abre ventanas: ejecútala con lanzador.exe.\n", stderr);
		return 3;
	}
	if (hijoSinNavegador) {
		QApplication aplicacion(argc, argv);
		SinFoco sinFoco;
		aplicacion.installEventFilter(&sinFoco);
		return sinNavegador(aplicacion.arguments().at(2));
	}
	// El navegador lee la línea de órdenes: se vuelve a lanzar sin salida a la red (solo
	// 127.0.0.1), con cámara y micrófono fingidos y sin sonido.
	if (!wcsstr(GetCommandLineW(), L"--host-resolver-rules")) {
		std::wstring orden = GetCommandLineW();
		orden += L" --proxy-server=127.0.0.1:9 \"--host-resolver-rules=MAP * ~NOTFOUND, EXCLUDE 127.0.0.1\""
				 L" --disable-background-networking --disable-component-update --disable-sync"
				 L" --use-fake-device-for-media-stream --mute-audio --no-first-run";
		STARTUPINFOW inicio = {sizeof(inicio)};
		wchar_t escritorio[256] = L"";
		GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, escritorio, sizeof(escritorio),
								  nullptr);
		inicio.lpDesktop = escritorio;
		inicio.dwFlags = STARTF_USESTDHANDLES;
		inicio.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
		inicio.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
		inicio.hStdError = GetStdHandle(STD_ERROR_HANDLE);
		PROCESS_INFORMATION proceso = {};
		if (!CreateProcessW(nullptr, orden.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr,
							&inicio, &proceso))
			return 2;
		DWORD resultado = 2;
		WaitForSingleObject(proceso.hProcess, INFINITE);
		GetExitCodeProcess(proceso.hProcess, &resultado);
		return int(resultado);
	}
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	// Las opciones del navegador no son cosa de Qt.
	const QString capturas = argc > 1 && argv[1][0] != '-' ? QString::fromLocal8Bit(argv[1]) : QString();
	QApplication aplicacion(argc, argv);
	aplicacion.setQuitOnLastWindowClosed(false);
	SinFoco sinFoco;
	aplicacion.installEventFilter(&sinFoco);
	aplicacion.setStyle(u"Fusion"_s);
	aplicacion.setPalette(Estilo::paleta());
	aplicacion.setStyleSheet(Estilo::hoja());
	ponerQtEnEspanol(aplicacion);
	if (!capturas.isEmpty())
		qputenv("CAPTURAS", capturas.toUtf8());
	if (argc > 3 && QByteArray(argv[1]) == "--salir-sin-cerrar")
		return salirSinCerrar(aplicacion.arguments().at(2), aplicacion.arguments().at(3));

	std::thread([] {
		std::this_thread::sleep_for(std::chrono::seconds(200));
		std::printf("La prueba no termina; la última comprobación fue la de la línea %d\n", ultimaLinea.load());
		std::_Exit(4);
	}).detach();

	probarEspanol();
	probarCierreDePowerPoint();
	QTemporaryDir temporal;
	const QString base = temporal.path();
	probarArchivosAusentes(base);
	probarSalidasSinCerrar(base);
	const QString imagenRoja = pintar(base + u"/roja.png"_s, rojo);
	const QString imagenVerde = pintar(base + u"/verde.png"_s, verde);
	const QString video = base + u"/movimiento.mp4"_s;
	COMPROBAR(hecho(QString::fromUtf8(FFMPEG),
					{u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s, u"testsrc2=size=1280x720:rate=30:duration=4"_s,
					 u"-pix_fmt"_s, u"yuv420p"_s, u"-c:v"_s, u"libx264"_s, u"-preset"_s, u"ultrafast"_s, video}));

	OpcionesMotor opciones;
	opciones.configuracion = base + u"/motor"_s;
	opciones.escuchar = false;
	opciones.tipoCamaraVirtual = u"camara_falsa"_s;
	opciones.segundosPorMinutoDeDivision = 2;
	QString motivo;
	std::unique_ptr<Motor> motor = Motor::iniciar(opciones, &motivo);
	if (!motor) {
		std::printf("No arranca el motor: %s\n", qPrintable(motivo));
		return 1;
	}
	probarMotorEnEspanol();
	{
		Programa p(*motor, base + u"/configuracion"_s);
		motor->ponerTransicion(YT, Transicion::Corte);
		motor->ponerTransicion(SALA, Transicion::Corte);
		Proyecto proyecto;
		proyecto.agregar(entrada(u"roja fija"_s, TipoContenido::Imagen, imagenRoja));
		proyecto.agregar(entrada(u"verde"_s, TipoContenido::Imagen, imagenVerde));
		p.ventana->usarSinGuardar(proyecto, u"Extras"_s);
		p.ventana->resize(1440, 900);
		esperar(200);

		probarCamaraVirtual(*motor, p);
		probarRepeticionYGrabacion(*motor, p, base, video);
		probarPresentaciones(*motor, p, base);
		probarFilaEntera(*motor, p);
		probarWeb(*motor, p, base);
		probarProcesoQueMuere(*motor, p, base);
		probarPaginasQueNoCargan(*motor, p, base);
		probarRepeticionAlTransmitir(*motor, base);
		probarFinDeSesion(*motor, p);
		retratar(*motor, p);
	}
	motor.reset();
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
