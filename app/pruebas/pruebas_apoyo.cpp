// El aviso de patente, los atajos de teclado y el informe para soporte, con la ventana
// de verdad. Abre ventanas: con lanzador.exe. Con una carpeta, guarda capturas.

#include "tipos_comun.h"

#include "atajos.h"
#include "camara_control.h"
#include "camara_falsa.h"
#include "clave.h"
#include "letra_panel.h"
#include "configurar.h"
#include "culto_panel.h"
#include "patente.h"
#include "teclado.h"

#include <QDirIterator>
#include <QKeyEvent>
#include <QMessageBox>
#include <QScreen>
#include <QTableWidget>
#include <QTcpServer>

#include <map>

namespace {

const QString PATENTE = u"ZZQX42"_s;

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

// Pulsa en «donde», como llegaría del teclado.
void tecla(QWidget *donde, Qt::Key k, Qt::KeyboardModifiers m = Qt::NoModifier, bool repetida = false)
{
	QKeyEvent e(QEvent::KeyPress, k, m, {}, repetida);
	QApplication::sendEvent(donde, &e);
	esperar(30);
}

// Ningún archivo de «carpeta» tiene «texto», ni en UTF-8 ni en UTF-16.
bool enNingunArchivo(const QString &carpeta, const QString &texto)
{
	const QByteArray ocho = texto.toUtf8().toLower();
	const QByteArray dieciseis(reinterpret_cast<const char *>(texto.toLower().utf16()), texto.size() * 2);
	QDirIterator it(carpeta, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
	bool limpio = true;
	while (it.hasNext()) {
		const QString ruta = it.next();
		const QByteArray datos = leer(ruta).toLower();
		if (datos.contains(ocho) || datos.contains(dieciseis)) {
			std::printf("«%s» está en %s\n", qPrintable(texto), qPrintable(ruta));
			limpio = false;
		}
	}
	return limpio;
}

void probarAviso(Motor &motor, Programa &p, const QString &base, const QUuid &fondo, const QUuid &otra)
{
	PanelLateral &panel = p.ventana->lateral();
	Sesion &sesion = p.ventana->sesion();
	auto *campoPatente = en<QLineEdit>(p.ventana.get(), u"patente"_s);
	sesion.lanzar(fondo);
	COMPROBAR(sale(motor, azul));
	esperar(900);
	const QImage yt = motor.capturar(YT), sala = motor.capturar(SALA);
	const QImage pantalla = motor.capturarPantalla(SALA);
	COMPROBAR(distinto(sala, pantalla).isEmpty());
	const QImage grabadoSin = cuadroGrabado(motor, base, u"sin"_s);
	// El aviso no es parte del proyecto: no entra en deshacer.
	QPushButton *deshacer = p.boton(p.ventana.get(), QString(QChar(Estilo::Icono::deshacer)));
	const bool habiaDeshacer = deshacer->isEnabled();

	// Vacío y demasiado largo no salen.
	campoPatente->setText(u"   "_s);
	COMPROBAR(!panel.mostrar());
	campoPatente->setText(u"ABCDEFGHIJKLM"_s);
	COMPROBAR(!panel.mostrar());
	COMPROBAR(!motor.avisoEnSala().puesto());

	// Se escribe en minúsculas y Enter la muestra.
	campoPatente->setText(PATENTE.toLower());
	COMPROBAR(campoPatente->text() == PATENTE);
	tecla(campoPatente, Qt::Key_Return);
	COMPROBAR(motor.avisoEnSala().puesto());
	COMPROBAR(deshacer->isEnabled() == habiaDeshacer);
	COMPROBAR(panel.restanteMs() > 18000 && panel.restanteMs() <= 20000);
	// La entrada es suave: a mitad de camino no está ni puesta ni quitada.
	esperar(150);
	const QImage entrando = motor.capturarPantalla(SALA);
	esperar(500);
	const QImage con = motor.capturarPantalla(SALA);
	COMPROBAR(!distinto(entrando, con).isEmpty() && !distinto(entrando, pantalla).isEmpty());
	const QRect recuadro = distinto(pantalla, con);
	std::printf("el aviso ocupa %d,%d %dx%d\n", recuadro.x(), recuadro.y(), recuadro.width(), recuadro.height());
	COMPROBAR(!recuadro.isEmpty() && recuadro.width() < 1100 && recuadro.height() < 450);
	COMPROBAR(recuadro.center().x() > 960 && recuadro.center().y() > 540);
	// Lo decisivo: ni YouTube ni la grabación ni los lienzos cambian.
	COMPROBAR(distinto(yt, motor.capturar(YT)).isEmpty());
	COMPROBAR(distinto(yt, motor.capturarPantalla(YT)).isEmpty());
	COMPROBAR(distinto(sala, motor.capturar(SALA)).isEmpty());
	const int d = desvio(grabadoSin, cuadroGrabado(motor, base, u"con"_s));
	std::printf("grabación con y sin aviso: desvío %d\n", d);
	COMPROBAR(d <= 6);

	// Con «Sigue a YouTube», igual.
	sesion.seguirYouTube(SALA, true);
	esperar(900);
	COMPROBAR(!distinto(motor.capturar(SALA), motor.capturarPantalla(SALA)).isEmpty());
	COMPROBAR(distinto(yt, motor.capturarPantalla(YT)).isEmpty());
	sesion.seguirYouTube(SALA, false);
	// Una salida agregada no lo lleva.
	p.ventana->agregarSalida(u"Hall"_s);
	const QUuid hall = p.proyecto().salidas().last().id;
	sesion.lanzar(fondo, {hall});
	esperar(900);
	COMPROBAR(distinto(motor.capturar(hall), motor.capturarPantalla(hall)).isEmpty());

	// Cambiar lo que está al aire ni lo quita ni le da más tiempo.
	const qint64 antes = panel.restanteMs();
	sesion.lanzar(otra);
	COMPROBAR(sale(motor, verde));
	esperar(900);
	COMPROBAR(motor.avisoEnSala().puesto() && panel.restanteMs() < antes);
	COMPROBAR(distinto(motor.capturar(SALA), motor.capturarPantalla(SALA)) == recuadro);
	// Con la sala en negro o en logo se ve igual.
	sesion.ponerNegro(SALA, true);
	esperar(900);
	COMPROBAR(distinto(motor.capturar(SALA), motor.capturarPantalla(SALA)) == recuadro);
	sesion.ponerNegro(SALA, false);
	motor.ponerTapa(SALA, Tapa::Prueba);
	esperar(300);
	COMPROBAR(!distinto(motor.capturar(SALA), motor.capturarPantalla(SALA)).isEmpty());
	motor.ponerTapa(SALA, Tapa::Ninguna);
	sesion.lanzar(fondo);
	COMPROBAR(sale(motor, azul));
	esperar(900);

	panel.escribir();
	campoPatente->clearFocus();
	COMPROBAR(en<QLabel>(p.ventana.get(), u"sinSala"_s)->isVisibleTo(p.ventana.get()));
	// Las cuatro esquinas y los tres tamaños.
	auto *esquina = en<QComboBox>(p.ventana.get(), u"esquina"_s);
	for (int i = 0; i < 4; ++i) {
		esquina->setCurrentIndex(i);
		esperar(100);
		const QRect r = distinto(pantalla, motor.capturarPantalla(SALA));
		COMPROBAR((r.center().x() > 960) == (i % 2 == 1));
		COMPROBAR((r.center().y() > 540) == (i / 2 == 1));
	}
	auto *tamano = en<QComboBox>(p.ventana.get(), u"tamanoAviso"_s);
	int ancho = 0;
	for (int i = 0; i < 3; ++i) {
		tamano->setCurrentIndex(i);
		esperar(100);
		const QRect r = distinto(pantalla, motor.capturarPantalla(SALA));
		COMPROBAR(r.width() > ancho);
		ancho = r.width();
	}
	tamano->setCurrentIndex(1);

	// Quitar: vuelve a quedar exactamente como estaba.
	en<QPushButton>(p.ventana.get(), u"quitarPatente"_s)->click();
	COMPROBAR(panel.restanteMs() == 0);
	esperar(600);
	COMPROBAR(distinto(pantalla, motor.capturarPantalla(SALA)).isEmpty());

	// Las últimas cinco, y repetir con un clic.
	auto *duracion = en<QComboBox>(p.ventana.get(), u"duracion"_s);
	duracion->setCurrentIndex(duracion->findData(0));
	for (const char *otraPatente : {"AA11", "BB22", "CC33", "DD44", "EE55"}) {
		campoPatente->setText(QString::fromLatin1(otraPatente));
		COMPROBAR(panel.mostrar());
	}
	COMPROBAR(panel.recientes() == QStringList{u"EE55"_s, u"DD44"_s, u"CC33"_s, u"BB22"_s, u"AA11"_s});
	COMPROBAR(panel.restanteMs() == -1);
	panel.quitar();
	for (QPushButton *b : p.ventana->findChildren<QPushButton *>(u"reciente"_s))
		if (b->text() == u"BB22"_s)
			b->click();
	COMPROBAR(motor.avisoEnSala().puesto() && panel.recientes().first() == u"BB22"_s);
	panel.quitar();

	// Se retira solo.
	duracion->setCurrentIndex(duracion->findData(10));
	campoPatente->setText(PATENTE);
	COMPROBAR(panel.mostrar());
	COMPROBAR(llega([&] { return !motor.avisoEnSala().puesto(); }, 11500));
	COMPROBAR(panel.restanteMs() == 0);
	duracion->setCurrentIndex(duracion->findData(20));
}

void probarPlegado(Programa &p)
{
	auto *lateral = en<QFrame>(p.ventana.get(), u"lateral"_s);
	p.ventana->resize(1280, 720);
	esperar(60);
	COMPROBAR(lateral->width() < 50);
	p.ventana->resize(1600, 900);
	esperar(60);
	COMPROBAR(lateral->width() > 200);
	// El atajo lo abre aunque esté plegado, y deja el cursor en el campo.
	en<QPushButton>(p.ventana.get(), u"plegarLateral"_s)->click();
	COMPROBAR(lateral->width() < 50);
	tecla(p.ventana.get(), Qt::Key_P, Qt::ControlModifier);
	COMPROBAR(lateral->width() > 200);
	COMPROBAR(p.ventana->focusWidget() == en<QLineEdit>(p.ventana.get(), u"patente"_s));
	p.ventana->focusWidget()->clearFocus();
	// Lo elegido se recuerda, sea cual sea el ancho.
	en<QPushButton>(p.ventana.get(), u"plegarLateral"_s)->click();
	p.reabrir();
	COMPROBAR(en<QFrame>(p.ventana.get(), u"lateral"_s)->width() < 50);
	en<QPushButton>(p.ventana.get(), u"abrirLateral"_s)->click();
}

void probarAtajos(Motor &motor, Programa &p)
{
	Sesion &sesion = p.ventana->sesion();
	QWidget *w = p.ventana.get();
	const QUuid uno = p.proyecto().entradas().at(0).id, dos = p.proyecto().entradas().at(1).id;

	// De fábrica.
	tecla(w, Qt::Key_F2);
	COMPROBAR(sesion.previo() == dos);
	tecla(w, Qt::Key_F1);
	COMPROBAR(sesion.previo() == uno);
	sesion.ponerEnPrevio(dos);
	tecla(w, Qt::Key_Space);
	COMPROBAR(sesion.alAire(YT) == dos);
	// Mantener pulsada no repite.
	sesion.ponerEnPrevio(uno);
	tecla(w, Qt::Key_Space, Qt::NoModifier, true);
	COMPROBAR(sesion.alAire(YT) == dos);
	COMPROBAR(!motor.grabando() && !motor.transmitiendo());

	// Escribiendo en un campo no actúa, ni siquiera cuando el campo no usa la tecla.
	auto *campoPatente = en<QLineEdit>(w, u"patente"_s);
	campoPatente->setFocus();
	tecla(campoPatente, Qt::Key_F2);
	tecla(campoPatente, Qt::Key_Space);
	COMPROBAR(sesion.previo() == uno && sesion.alAire(YT) == dos);
	campoPatente->clearFocus();
	// Con un diálogo abierto, tampoco.
	p.alDialogo([&](QDialog *d) {
		tecla(w, Qt::Key_F2);
		tecla(d, Qt::Key_F2);
		COMPROBAR(sesion.previo() == uno);
	});
	// Sin padre: reabrir() destruye la ventana, y Qt intentaría liberar este, que está en la
	// pila (memoria dañada, 0xc0000374).
	QDialog modal;
	modal.exec();
	// Ni en Configuración.
	p.ventana->abrirConfiguracion(u"atajos"_s);
	tecla(w, Qt::Key_F2);
	COMPROBAR(sesion.previo() == uno);
	p.ventana->cerrarConfiguracion();

	// Los botones dicen su atajo, y la lista se abre con el suyo.
	COMPROBAR(p.boton(w, u"Grabar"_s)->toolTip() == u"Grabar YouTube en un archivo"_s);
	tecla(w, Qt::Key_A, Qt::ControlModifier | Qt::ShiftModifier);
	auto *lista = en<QDialog>(w, u"listaAtajos"_s);
	auto *tabla = en<QTableWidget>(lista, u"tablaAtajos"_s);
	bool espacio = false;
	for (int i = 0; i < tabla->rowCount(); ++i)
		espacio |= tabla->item(i, 1)->text() == u"Espacio"_s;
	COMPROBAR(espacio);
	foto(lista, "atajos-lista");
	lista->close();
	esperar(60);

	// Capturar uno, con conflicto: se ofrece moverlo.
	p.ventana->resize(1440, 900);
	p.ventana->abrirConfiguracion(u"atajos"_s);
	const auto capturar = [&](const QString &nombre, Qt::Key k, Qt::KeyboardModifiers m = Qt::NoModifier) {
		auto *b = en<QPushButton>(w, nombre);
		b->click();
		tecla(b, k, m);
	};
	const int preguntas = int(p.r.titulos.size());
	p.r.botones = {u"Cancelar"_s};
	capturar(u"tecla_grabar_0"_s, Qt::Key_Space);
	COMPROBAR(p.r.titulos.size() == preguntas + 1 && p.r.titulos.last() == u"Atajo repetido"_s);
	capturar(u"tecla_grabar_0"_s, Qt::Key_G, Qt::ControlModifier);
	capturar(u"tecla_corte_0"_s, Qt::Key_K, Qt::ControlModifier);
	p.r.botones = {u"Mover"_s};
	capturar(u"tecla_negro_0"_s, Qt::Key_F2);
	en<QCheckBox>(w, u"global_grabar_0"_s)->setChecked(true);
	en<QCheckBox>(w, u"global_corte_0"_s)->setChecked(true);
	// Escape cancela.
	capturar(u"tecla_guardar_0"_s, Qt::Key_Escape);
	COMPROBAR(en<QPushButton>(w, u"tecla_guardar_0"_s)->text() == u"Ctrl+S"_s);
	// Buscar por nombre.
	en<QLineEdit>(w, u"buscarAtajo"_s)->setText(u"grabar"_s);
	COMPROBAR(en<QWidget>(w, u"atajo_grabar"_s)->isVisibleTo(w));
	COMPROBAR(!en<QWidget>(w, u"atajo_corte"_s)->isVisibleTo(w));
	en<QLineEdit>(w, u"buscarAtajo"_s)->clear();
	// Otra aplicación ya tiene la K.
	p.r.ocupados = {u"Ctrl+K"_s};
	en<QPushButton>(w, u"aplicar"_s)->click();
	esperar(60);
	COMPROBAR(p.r.globales.values() == QStringList{u"Ctrl+G"_s});
	COMPROBAR(p.ventana->alertas().contains(u"Un atajo no funciona en segundo plano"_s));
	COMPROBAR(w->findChild<QLabel *>(u"fallo_corte_0"_s) != nullptr);
	COMPROBAR(w->findChild<QLabel *>(u"fallo_grabar_0"_s) == nullptr);
	foto(w, "atajos-1440x900");
	p.ventana->resize(1366, 768);
	foto(w, "atajos-1366x768");
	p.ventana->cerrarConfiguracion();
	p.ventana->resize(1440, 900);
	const Configuracion c = p.ventana->configuracion();
	COMPROBAR(Atajos::de(c.atajos, u"previo:2"_s).isEmpty());
	tecla(w, Qt::Key_F2);
	COMPROBAR(sesion.enNegro(YT) && sesion.enNegro(SALA) && sesion.previo() == uno);
	tecla(w, Qt::Key_F2);
	COMPROBAR(!sesion.enNegro(YT) && !sesion.enNegro(SALA));

	// El atajo global graba; detener pide confirmación.
	const int id = p.r.globales.key(u"Ctrl+G"_s);
	p.ventana->teclado().pulsadoGlobal(id);
	COMPROBAR(llega([&] { return motor.grabando(); }, 5000));
	const int antes = int(p.r.titulos.size());
	p.r.botones = {u"Cancelar"_s};
	tecla(w, Qt::Key_G, Qt::ControlModifier);
	COMPROBAR(p.r.titulos.size() == antes + 1 && motor.grabando());
	p.r.botones = {u"Detener"_s};
	p.ventana->teclado().pulsadoGlobal(id);
	COMPROBAR(llega([&] { return !motor.grabando(); }, 6000));
	// Con un diálogo abierto, el global tampoco actúa.
	p.alDialogo([&](QDialog *) {
		p.ventana->teclado().pulsadoGlobal(id);
		COMPROBAR(!motor.grabando());
	});
	QDialog modal2;
	modal2.exec();

	// Se guardan en el perfil, y volver a los de fábrica los quita.
	p.reabrir();
	w = p.ventana.get();
	COMPROBAR(Atajos::de(p.ventana->configuracion().atajos, u"grabar"_s) == QList<Atajo>{{u"Ctrl+G"_s, true}});
	p.ventana->abrirConfiguracion(u"atajos"_s);
	en<QPushButton>(w, u"restablecer"_s)->click();
	en<QPushButton>(w, u"aplicar"_s)->click();
	esperar(60);
	p.ventana->cerrarConfiguracion();
	COMPROBAR(p.ventana->configuracion().atajos.isEmpty());
	COMPROBAR(p.r.globales.isEmpty());
}

void probarInforme(Motor &motor, Programa &p, const QString &base)
{
	const QString usuario = qEnvironmentVariable("USERNAME");
	const QStringList secretos{u"CLAVE-DE-YOUTUBE-9931"_s, u"servidor-secreto.ejemplo"_s, u"usuarioEmisor77"_s,
							   u"camaraUsuario55"_s,       u"camaraClave88"_s,            u"192.168.77.5"_s,
							   u"Predica del pastor Zebedeo"_s, u"Zebedeo Quintanilla"_s, u"KKPT99"_s};
	// Un proyecto con un título y una cámara por red (a este mismo PC, que no contesta).
	Proyecto proyecto;
	Entrada titulo = entrada(secretos[6], TipoContenido::Texto, secretos[6]);
	titulo.contenido.ajustes = conPersonas({}, {{secretos[7], u"Anciano"_s}}, 0);
	proyecto.agregar(titulo);
	Entrada red = entrada(u"Cámara del templo"_s, TipoContenido::CamaraRed, u"rtsp://127.0.0.1:9/camara"_s);
	red.contenido.ajustes = {{u"usuario"_s, secretos[3]}, {u"clave"_s, cifrarTexto(secretos[4])}};
	proyecto.agregar(red);
	p.ventana->usarSinGuardar(proyecto, u"Informe"_s);
	Configuracion c = p.ventana->configuracion();
	c.servicio = u"personalizado"_s;
	c.servidor = u"rtmp://"_s + secretos[1] + u"/live"_s;
	c.usuario = secretos[2];
	COMPROBAR(p.ventana->aplicarConfiguracion(c, secretos[0]).isEmpty());
	auto *campoPatente = en<QLineEdit>(p.ventana.get(), u"patente"_s);
	campoPatente->setText(secretos[8]);
	COMPROBAR(p.ventana->lateral().mostrar());
	// Como si algo los hubiera escrito en el registro.
	for (const QString &s : secretos)
		blog(LOG_INFO, "linea de prueba: %s fin", s.toUtf8().constData());
	blog(LOG_INFO, "abre C:\\Users\\%s\\Videos\\x.mp4 y %s/y.mp4, camara en 192.168.77.5",
		 usuario.toUtf8().constData(), QDir::homePath().toUtf8().constData());
	blog(LOG_INFO, "marca-que-si-va");

	const QString zip = base + u"/informe.zip"_s, fuera = base + u"/informe"_s;
	p.r.guardar = zip;
	p.r.botones = {u"Cancelar"_s};
	p.ventana->guardarInforme();
	COMPROBAR(!QFile::exists(zip));
	// Con un volcado de un cierre: la pila va siempre; la memoria, solo si se pide.
	const QString volcados = motor.carpeta() + u"/volcados"_s;
	QDir().mkpath(volcados);
	for (const char *nombre : {"cierre.txt", "cierre.dmp"}) {
		QFile archivo(volcados + u'/' + QString::fromLatin1(nombre));
		COMPROBAR(archivo.open(QIODevice::WriteOnly));
		archivo.write("contenido del volcado");
	}
	const QString tar = qEnvironmentVariable("SystemRoot") + u"/System32/tar.exe"_s;
	for (const bool conMemoria : {false, true}) {
		p.r.botones = {u"Guardar…"_s, conMemoria ? u"Incluir el volcado"_s : u"Cancelar"_s};
		p.ventana->guardarInforme();
		// Avisa antes de lo que puede llevar.
		COMPROBAR(p.r.textos.last().contains(u"clave de YouTube"_s));
		const QString dentro = base + (conMemoria ? u"/con-volcado"_s : u"/sin-volcado"_s);
		QDir().mkpath(dentro);
		COMPROBAR(hecho(tar, {u"-xf"_s, zip, u"-C"_s, dentro}));
		COMPROBAR(QFile::exists(dentro + u"/cierres/cierre.txt"_s));
		COMPROBAR(QFile::exists(dentro + u"/cierres/cierre.dmp"_s) == conMemoria);
		QFile::remove(zip);
	}
	QDir(volcados).removeRecursively();
	p.r.botones = {u"Guardar…"_s};
	p.ventana->guardarInforme();
	// Antes de guardar dice qué lleva y qué no.
	COMPROBAR(p.r.textos.last().contains(u"sin claves"_s) && p.r.textos.last().contains(u"no lo envía"_s));
	COMPROBAR(QFile::exists(zip));
	QDir().mkpath(fuera);
	// Lo abre el «tar» de Windows, que no sabe nada de cómo se hizo.
	COMPROBAR(hecho(qEnvironmentVariable("SystemRoot") + u"/System32/tar.exe"_s, {u"-xf"_s, zip, u"-C"_s, fuera}));
	for (const char *nombre : {"informe.txt", "configuracion.json", "registro.log"})
		COMPROBAR(QFile::exists(fuera + u'/' + QString::fromLatin1(nombre)));
	for (const QString &s : secretos)
		COMPROBAR(enNingunArchivo(fuera, s));
	// También lo abre lo que trae Windows.
	const QString otra = base + u"/informe-ps"_s;
	COMPROBAR(hecho(qEnvironmentVariable("SystemRoot") + u"/System32/WindowsPowerShell/v1.0/powershell.exe"_s,
					{u"-NoProfile"_s, u"-NonInteractive"_s, u"-Command"_s,
					 u"Expand-Archive -LiteralPath '%1' -DestinationPath '%2'"_s.arg(zip, otra)}));
	const QStringList hay = QDir(fuera).entryList(QDir::Files, QDir::Name);
	COMPROBAR(!hay.isEmpty() && QDir(otra).entryList(QDir::Files, QDir::Name) == hay);
	for (const QString &nombre : hay)
		COMPROBAR(leer(otra + u'/' + nombre) == leer(fuera + u'/' + nombre));
	COMPROBAR(enNingunArchivo(fuera, cifrarTexto(secretos[4]).left(40)));
	COMPROBAR(enNingunArchivo(fuera, u"Users\\"_s + usuario));
	COMPROBAR(enNingunArchivo(fuera, u"Users/"_s + usuario));
	const QByteArray registro = leer(fuera + u"/registro.log"_s);
	COMPROBAR(registro.contains("marca-que-si-va") && registro.contains("linea de prueba: <oculto> fin"));
	const QString texto = QString::fromUtf8(leer(fuera + u"/informe.txt"_s));
	COMPROBAR(texto.contains(u"Tarjeta gráfica: "_s + Motor::tarjeta()) && !Motor::tarjeta().isEmpty());
	COMPROBAR(texto.contains(u"Cámara por red: 1"_s) && texto.contains(u"Entradas: 2"_s));
	COMPROBAR(leer(fuera + u"/configuracion.json"_s).contains("\"cuadros\""));
	p.ventana->lateral().quitar();
	Q_UNUSED(motor);
}

// En segundo plano solo lo que no le quita una tecla a todo Windows, y cada fallo con su
// motivo.
void probarSegundoPlano(Programa &p)
{
	p.r.ocupados.clear();
	// La Configuración que se cerró antes ya no debe estar.
	esperar(60);
	QWidget *w = p.ventana.get();
	const auto avisa = [&](const QString &que) {
		for (QLabel *l : w->findChildren<QLabel *>())
			if (l->text().contains(que))
				return true;
		return false;
	};
	const auto aplicar = [&] {
		en<QPushButton>(w, u"aplicar"_s)->click();
		esperar(60);
	};
	Configuracion c = p.ventana->configuracion();
	c.atajos = {};
	Atajos::poner(c.atajos, u"grabar"_s, {{u"Space"_s, true}});
	Atajos::poner(c.atajos, u"corte"_s, {{u"Shift+K"_s, true}});
	Atajos::poner(c.atajos, u"negro"_s, {{u"Del"_s, true}});
	Atajos::poner(c.atajos, u"logo:youtube"_s, {{u"F9"_s, true}});
	COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
	COMPROBAR(p.r.globales.values() == QStringList{u"F9"_s});
	COMPROBAR(p.ventana->alertas().contains(u"Un atajo no funciona en segundo plano"_s));
	COMPROBAR(avisa(u"hace falta Ctrl, Alt, Windows"_s));

	// En Configuración la casilla sale apagada y sin poder marcarse.
	p.ventana->abrirConfiguracion(u"atajos"_s);
	auto *casilla = en<QCheckBox>(w, u"global_grabar_0"_s);
	COMPROBAR(!casilla->isEnabled() && !casilla->isChecked() && casilla->text().contains(u"pide Ctrl"_s));
	aplicar();
	COMPROBAR(Atajos::de(p.ventana->configuracion().atajos, u"grabar"_s) == QList<Atajo>{{u"Space"_s, false}});
	COMPROBAR(!p.ventana->alertas().contains(u"Un atajo no funciona en segundo plano"_s));

	// Al cambiar las teclas de uno global por otras que no se admiten, se apaga y se dice.
	const auto capturar = [&](Qt::Key k, Qt::KeyboardModifiers m) {
		auto *b = en<QPushButton>(w, u"tecla_grabar_0"_s);
		b->click();
		tecla(b, k, m);
	};
	capturar(Qt::Key_K, Qt::ControlModifier);
	en<QCheckBox>(w, u"global_grabar_0"_s)->setChecked(true);
	capturar(Qt::Key_J, Qt::NoModifier);
	casilla = en<QCheckBox>(w, u"global_grabar_0"_s);
	COMPROBAR(!casilla->isEnabled() && !casilla->isChecked());
	COMPROBAR(en<QLabel>(w, u"fallo_grabar_0"_s)->text().contains(u"Se apagó"_s));

	// Lo que Windows no admite no se confunde con lo que ya usa otro.
	p.r.rechazados = {u"Ctrl+K"_s};
	capturar(Qt::Key_K, Qt::ControlModifier);
	en<QCheckBox>(w, u"global_grabar_0"_s)->setChecked(true);
	aplicar();
	COMPROBAR(en<QLabel>(w, u"fallo_grabar_0"_s)->text() == u"Windows no admite esas teclas"_s);
	COMPROBAR(avisa(u"Windows no admite esas teclas: "_s) && !avisa(u"Otra aplicación ya usa"_s));
	p.r.rechazados.clear();
	p.ventana->cerrarConfiguracion();
	c = p.ventana->configuracion();
	c.atajos = {};
	COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
	COMPROBAR(p.r.globales.isEmpty());
}

// Lo que se hace con el ratón no deja el teclado atrapado en un campo.
void probarFoco(Programa &p)
{
	QWidget *w = p.ventana.get();
	Sesion &sesion = p.ventana->sesion();
	const QUuid uno = p.proyecto().entradas().at(0).id, dos = p.proyecto().entradas().at(1).id;
	auto *campo = en<QLineEdit>(w, u"patente"_s);
	const auto lanza = [&] {
		const QUuid otra = sesion.alAire(YT) == uno ? dos : uno;
		sesion.ponerEnPrevio(otra);
		tecla(w->focusWidget() ? w->focusWidget() : w, Qt::Key_Space);
		return sesion.alAire(YT) == otra;
	};
	const auto trasBoton = [&](QPushButton *b) {
		campo->setFocus();
		COMPROBAR(w->focusWidget() == campo);
		b->click();
		COMPROBAR(w->focusWidget() != campo);
		COMPROBAR(lanza());
	};
	campo->setText(u"FOCO1"_s);
	trasBoton(en<QPushButton>(w, u"mostrarPatente"_s));
	trasBoton(en<QPushButton>(w, u"quitarPatente"_s));
	trasBoton(w->findChildren<QPushButton *>(u"reciente"_s).first());
	p.ventana->lateral().quitar();

	auto *buscar = en<QLineEdit>(w, u"buscar"_s);
	const auto pulsarEn = [](QWidget *donde) {
		Programa::raton(donde, QEvent::MouseButtonPress);
		Programa::raton(donde, QEvent::MouseButtonRelease);
	};
	for (QLineEdit *c : {buscar, campo}) {
		c->setFocus();
		tecla(c, Qt::Key_Escape);
		COMPROBAR(w->focusWidget() != c);
		COMPROBAR(lanza());
		c->setFocus();
		// Un clic en el propio campo no se lo quita.
		pulsarEn(c);
		COMPROBAR(w->focusWidget() == c);
		pulsarEn(en<QFrame>(w, u"estado"_s));
		COMPROBAR(w->focusWidget() != c);
	}
	COMPROBAR(lanza());
}

// Cada acción de la lista, pulsada, hace lo suyo. Una nueva sin su caso aquí es un fallo.
void probarTodasLasAcciones(Motor &motor, Programa &p, const QString &base, const QString &video,
							const QString &imagen)
{
	Proyecto proyecto;
	Entrada pelicula = entrada(u"Película"_s, TipoContenido::Video, video);
	pelicula.reproduccion.empezarAlLanzar = true;
	pelicula.contenido.repetir = true;
	const QUuid cine = proyecto.agregar(pelicula);
	for (int i = 2; i <= Atajos::entradas; ++i)
		proyecto.agregar(entrada(u"Cuadro %1"_s.arg(i), TipoContenido::Imagen, imagen));
	proyecto.ponerMesa(cine);
	for (const char *nombre : {"Hall", "Cuna", "Patio", "Sótano"})
		proyecto.agregarSalida(QString::fromUtf8(nombre));
	p.ventana->usarSinGuardar(proyecto, u"Acciones"_s);
	esperar(300);

	QWidget *w = p.ventana.get();
	Sesion &sesion = p.ventana->sesion();
	const auto &entradas = [&]() -> const QList<Entrada> & { return p.proyecto().entradas(); };
	QList<QUuid> agregadas;
	for (const Salida &s : p.proyecto().salidas())
		if (s.id != YT && s.id != SALA)
			agregadas.append(s.id);
	COMPROBAR(agregadas.size() == 4);
	Configuracion c = p.ventana->configuracion();
	for (const Salida &s : p.proyecto().salidas())
		c.logos.insert(s.id.toString(QUuid::WithoutBraces), imagen);
	COMPROBAR(p.ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());

	const auto pulsar = [&] { tecla(w, Qt::Key_J, Qt::ControlModifier); };
	const auto negro = [&](const QUuid &salida) {
		COMPROBAR(!sesion.enNegro(salida));
		pulsar();
		COMPROBAR(sesion.enNegro(salida));
		pulsar();
		COMPROBAR(!sesion.enNegro(salida));
	};
	const auto logo = [&](const QUuid &salida) {
		COMPROBAR(motor.tapa(salida) != Tapa::Logo);
		pulsar();
		COMPROBAR(motor.tapa(salida) == Tapa::Logo);
		pulsar();
		COMPROBAR(motor.tapa(salida) != Tapa::Logo);
	};
	const auto capturas = [&] {
		return QDir(base + u"/configuracion/grabaciones"_s).entryList({u"captura *.png"_s}, QDir::Files).size();
	};
	const auto nombreSalida = [&] { return p.proyecto().buscarSalida(agregadas.first())->nombre; };
	const auto ponerAlAire = [&] {
		sesion.lanzar(cine);
		COMPROBAR(llega([&] { return motor.medio(cine).reproduciendo && motor.medio(cine).posicionMs > 800; }, 6000));
	};

	std::map<QString, std::function<void()>> casos;
	casos[u"lanzar"_s] = [&] {
		sesion.ponerEnPrevio(entradas().at(1).id);
		pulsar();
		COMPROBAR(sesion.alAire(YT) == entradas().at(1).id);
	};
	casos[u"corte"_s] = [&] {
		sesion.ponerEnPrevio(entradas().at(2).id);
		pulsar();
		COMPROBAR(sesion.alAire(YT) == entradas().at(2).id);
	};
	casos[u"negro"_s] = [&] {
		const auto en = [&](bool si) {
			return std::ranges::all_of(p.proyecto().salidas(),
									   [&](const Salida &s) { return sesion.enNegro(s.id) == si; });
		};
		COMPROBAR(en(false));
		pulsar();
		COMPROBAR(en(true));
		pulsar();
		COMPROBAR(en(false));
	};
	casos[u"negro:youtube"_s] = [&] { negro(YT); };
	casos[u"negro:sala"_s] = [&] { negro(SALA); };
	casos[u"logo:youtube"_s] = [&] { logo(YT); };
	casos[u"logo:sala"_s] = [&] { logo(SALA); };
	for (int n = 1; n <= 4; ++n) {
		casos[u"negro:agregada:%1"_s.arg(n)] = [&, n] { negro(agregadas.at(n - 1)); };
		casos[u"logo:agregada:%1"_s.arg(n)] = [&, n] { logo(agregadas.at(n - 1)); };
	}
	casos[u"pausa"_s] = [&] {
		ponerAlAire();
		pulsar();
		COMPROBAR(llega([&] { return !motor.medio(cine).reproduciendo; }));
		pulsar();
		COMPROBAR(llega([&] { return motor.medio(cine).reproduciendo; }));
	};
	casos[u"inicio"_s] = [&] {
		ponerAlAire();
		pulsar();
		COMPROBAR(llega([&] { return motor.medio(cine).posicionMs < 500; }, 700));
	};
	casos[u"silencio:mesa"_s] = [&] {
		COMPROBAR(p.proyecto().buscar(cine)->contenido.audio);
		pulsar();
		COMPROBAR(!p.proyecto().buscar(cine)->contenido.audio);
		pulsar();
		COMPROBAR(p.proyecto().buscar(cine)->contenido.audio);
	};
	casos[u"silencio:general"_s] = [&] {
		COMPROBAR(!p.proyecto().generalSilenciado());
		pulsar();
		COMPROBAR(p.proyecto().generalSilenciado());
		pulsar();
		COMPROBAR(!p.proyecto().generalSilenciado());
	};
	casos[u"grabar"_s] = [&] {
		pulsar();
		COMPROBAR(llega([&] { return motor.grabando(); }, 5000));
		p.r.botones = {u"Detener"_s};
		pulsar();
		COMPROBAR(llega([&] { return !motor.grabando(); }, 6000));
	};
	casos[u"repeticion"_s] = [&] {
		pulsar();
		COMPROBAR(motor.repeticion());
		pulsar();
		COMPROBAR(!motor.repeticion());
	};
	casos[u"repeticion:guardar"_s] = [&] {
		p.ventana->alternarRepeticion();
		esperar(1500);
		pulsar();
		COMPROBAR(llega([&] { return w->findChild<QPushButton *>(u"agregarRepeticion"_s) != nullptr; }, 6000));
		p.ventana->alternarRepeticion();
		COMPROBAR(!motor.repeticion());
	};
	// Con un tipo de salida que no existe: nunca la cámara virtual de verdad.
	casos[u"camaraVirtual"_s] = [&] {
		pulsar();
		COMPROBAR(!motor.camaraVirtual());
	};
	casos[u"transmitir"_s] = [&] {
		bool visto = false;
		p.alDialogo([&](QDialog *d) { visto = d->objectName() == u"antesDeTransmitir"_s; });
		pulsar();
		COMPROBAR(visto && !motor.transmitiendo());
		// A un servidor de este PC que no contesta: basta para que esté transmitiendo.
		QTcpServer mudo;
		COMPROBAR(mudo.listen(QHostAddress::LocalHost));
		Configuracion t = p.ventana->configuracion();
		t.servicio = u"personalizado"_s;
		t.servidor = u"rtmp://127.0.0.1:%1/vivo"_s.arg(mudo.serverPort());
		t.reconectar = false;
		COMPROBAR(p.ventana->aplicarConfiguracion(t, u"clave-de-prueba"_s).isEmpty());
		p.ventana->iniciarTransmision();
		COMPROBAR(llega([&] { return motor.transmitiendo(); }, 5000));
		const int antes = int(p.r.titulos.size());
		p.r.botones = {u"Cancelar"_s};
		pulsar();
		COMPROBAR(p.r.titulos.size() == antes + 1 && p.r.titulos.last() == u"Detener la transmisión"_s);
		COMPROBAR(motor.transmitiendo());
		p.r.botones = {u"Detener"_s};
		pulsar();
		COMPROBAR(llega([&] { return !motor.transmitiendo(); }, 8000));
	};
	const auto captura = [&](const QString &de) {
		const auto antes = capturas();
		pulsar();
		COMPROBAR(capturas() == antes + 1);
		COMPROBAR(!QDir(base + u"/configuracion/grabaciones"_s).entryList({u"captura "_s + de + u" *.png"_s}).isEmpty());
	};
	casos[u"captura:youtube"_s] = [&] { captura(u"YouTube"_s); };
	casos[u"captura:sala"_s] = [&] { captura(u"Sala"_s); };
	casos[u"sala"_s] = [&] {
		// En el escritorio de la prueba, que no se ve.
		p.ventana->sala().abrirEn(SalidaSala::identificador(QGuiApplication::primaryScreen()), true);
		COMPROBAR(p.ventana->sala().visible());
		pulsar();
		COMPROBAR(!p.ventana->sala().visible());
		// La pantalla recordada es la principal y por atajo no se tapa.
		pulsar();
		COMPROBAR(!p.ventana->sala().visible());
	};
	casos[u"patente"_s] = [&] {
		en<QPushButton>(w, u"plegarLateral"_s)->click();
		pulsar();
		COMPROBAR(en<QFrame>(w, u"lateral"_s)->width() > 200);
		COMPROBAR(w->focusWidget() == en<QLineEdit>(w, u"patente"_s));
		w->focusWidget()->clearFocus();
	};
	casos[u"himnos"_s] = [&] {
		en<QPushButton>(w, u"plegarLateral"_s)->click();
		pulsar();
		COMPROBAR(en<QFrame>(w, u"lateral"_s)->width() > 200);
		COMPROBAR(w->focusWidget() == en<QLineEdit>(w, u"himnosCampo"_s));
		w->focusWidget()->clearFocus();
	};
	casos[u"biblia"_s] = [&] {
		en<QPushButton>(w, u"plegarLateral"_s)->click();
		pulsar();
		COMPROBAR(en<QFrame>(w, u"lateral"_s)->width() > 200);
		COMPROBAR(w->focusWidget() == en<QLineEdit>(w, u"bibliaCampo"_s));
		w->focusWidget()->clearFocus();
	};
	// Con un himno inventado puesto, las teclas van a la letra.
	const auto ponerHimno = [&] {
		auto *campoHimno = en<QLineEdit>(w, u"himnosCampo"_s);
		if (!p.ventana->lateral().himnos().himnario().cuantos()) {
			p.r.archivo = himnarioInventado(base, 3);
			en<QPushButton>(w, u"elegirHimnario"_s)->click();
		}
		campoHimno->setText(u"2"_s);
		emit campoHimno->returnPressed();
		COMPROBAR(motor.letra().pie.endsWith(u"1 de 4"_s));
	};
	casos[u"letra:siguiente"_s] = [&] {
		ponerHimno();
		pulsar();
		COMPROBAR(motor.letra().pie.endsWith(u"2 de 4"_s));
	};
	casos[u"letra:anterior"_s] = [&] {
		ponerHimno();
		en<QPushButton>(w, u"himnosSiguiente"_s)->click();
		pulsar();
		COMPROBAR(motor.letra().pie.endsWith(u"1 de 4"_s));
	};
	casos[u"letra:quitar"_s] = [&] {
		ponerHimno();
		pulsar();
		COMPROBAR(!motor.hayLetra());
	};
	// El retorno, activado sin segunda pantalla: la sesión lo lleva igual.
	const auto conRetorno = [&](const std::function<void()> &probar) {
		p.ventana->ponerRetorno(true);
		probar();
		p.ventana->ponerRetorno(false);
		COMPROBAR(!p.ventana->sesion().retornoDistinto());
	};
	casos[u"retorno:previo"_s] = [&] {
		conRetorno([&] {
			const QUuid id = entradas().at(1).id;
			p.ventana->sesion().ponerEnPrevio(id);
			pulsar();
			COMPROBAR(p.ventana->sesion().alAire(Salidas::retorno) == id);
			COMPROBAR(p.ventana->sesion().retornoDistinto());
		});
	};
	casos[u"retorno:igual"_s] = [&] {
		conRetorno([&] {
			p.ventana->sesion().ponerNegro(Salidas::retorno, true);
			pulsar();
			COMPROBAR(!p.ventana->sesion().retornoDistinto());
		});
	};
	casos[u"retorno:negro"_s] = [&] {
		conRetorno([&] {
			pulsar();
			COMPROBAR(p.ventana->sesion().negroPropio(Salidas::retorno));
			pulsar();
			COMPROBAR(!p.ventana->sesion().negroPropio(Salidas::retorno));
		});
	};
	// El orden del culto y las automatizaciones, con textos sin contenido y una espera.
	PanelCulto &culto = p.ventana->culto();
	const auto partes = [&culto] {
		culto.agregarEscrito(u"Parte de prueba"_s);
		culto.agregarEscrito(u"Otra parte de prueba"_s);
		culto.irA(0);
	};
	casos[u"culto:siguiente"_s] = [&] {
		partes();
		pulsar();
		COMPROBAR(culto.punto() == 1);
	};
	casos[u"culto:anterior"_s] = [&] {
		culto.irA(1);
		pulsar();
		COMPROBAR(culto.punto() == 0);
	};
	const auto esperando = [&culto](int casilla) {
		Paso espera;
		espera.ms = 60000;
		const Automatizacion a{QUuid::createUuid(), u"Espera %1"_s.arg(casilla), casilla, {espera}};
		culto.cambiarCulto(u"Prueba"_s, [&a](Culto &c) { c.automatizaciones = {a}; });
		return a.id;
	};
	casos[u"automatizacion:cancelar"_s] = [&] {
		culto.ejecutar(esperando(0));
		COMPROBAR(culto.corriendo());
		pulsar();
		COMPROBAR(!culto.corriendo());
	};
	for (int n = 1; n <= Culto::casillas; ++n)
		casos[u"automatizacion:%1"_s.arg(n)] = [&, n] {
			esperando(n);
			pulsar();
			COMPROBAR(culto.corriendo());
			culto.detener();
		};
	casos[u"deshacer"_s] = [&] {
		const QString antes = nombreSalida();
		p.ventana->renombrarSalida(agregadas.first(), u"Otro nombre"_s);
		pulsar();
		COMPROBAR(nombreSalida() == antes);
	};
	casos[u"rehacer"_s] = [&] {
		p.ventana->renombrarSalida(agregadas.first(), u"Vestíbulo"_s);
		p.deshacer();
		pulsar();
		COMPROBAR(nombreSalida() == u"Vestíbulo"_s);
	};
	casos[u"guardar"_s] = [&] {
		p.r.guardar = base + u"/por-atajo.json"_s;
		pulsar();
		COMPROBAR(QFile::exists(p.r.guardar));
	};
	casos[u"atajos"_s] = [&] {
		pulsar();
		auto *lista = en<QDialog>(w, u"listaAtajos"_s);
		COMPROBAR(lista->isVisible());
		lista->close();
		esperar(60);
	};
	for (int n = 1; n <= Atajos::entradas; ++n) {
		casos[u"previo:%1"_s.arg(n)] = [&, n] {
			sesion.ponerEnPrevio(entradas().at(n == 1 ? 1 : 0).id);
			pulsar();
			COMPROBAR(sesion.previo() == entradas().at(n - 1).id);
		};
		casos[u"lanzar:%1"_s.arg(n)] = [&, n] {
			sesion.lanzar(entradas().at(n == 1 ? 1 : 0).id);
			pulsar();
			COMPROBAR(sesion.alAire(YT) == entradas().at(n - 1).id);
		};
	}

	// La cámara PTZ: una inventada en este PC, con todas las posiciones puestas.
	CamaraFalsa camara;
	{
		Configuracion con = p.ventana->configuracion();
		con.ptzIp = u"127.0.0.1"_s;
		con.ptzPuerto = camara.puerto();
		con.ptzTipo = u"udp"_s;
		for (int n = 0; n < Visca::memorias; ++n)
			con.ptzPosiciones.insert(QString::number(n), u"Posición de prueba"_s);
		COMPROBAR(p.ventana->aplicarConfiguracion(con, std::nullopt).isEmpty());
	}
	casos[u"verTodo"_s] = [&] {
		pulsar();
		COMPROBAR(llega([&] { return p.ventana->vista() != nullptr; }, 1500));
		pulsar();
		COMPROBAR(llega([&] { return p.ventana->vista() == nullptr; }, 1500));
	};
	casos[u"camara"_s] = [&] {
		pulsar();
		auto *pagina = en<QWidget>(w, u"paginaCamara"_s);
		COMPROBAR(pagina->isVisible());
		p.ventana->cerrarCamara();
		esperar(60);
	};
	casos[u"ptz:detener"_s] = [&] {
		camara.olvidar();
		pulsar();
		COMPROBAR(llega([&] { return camara.llego(Visca::detener()) >= 0; }, 500));
	};
	for (int n = 1; n <= Visca::memorias; ++n)
		casos[u"ptz:%1"_s.arg(n)] = [&, n] {
			camara.olvidar();
			pulsar();
			COMPROBAR(llega([&] { return camara.llego(Visca::recordarMemoria(n - 1)) >= 0; }, 1500));
		};

	casos[u"ptz:alternar"_s] = [&] {
		p.ventana->ponerCamaras(entradas().at(0).id, entradas().at(1).id);
		sesion.lanzar(entradas().at(0).id, {YT});
		pulsar();
		COMPROBAR(sesion.alAire(YT) == entradas().at(1).id);
		p.ventana->ponerCamaras({}, {});
	};
	for (const char *cual : {"ptz:anterior", "ptz:siguiente"})
		casos[QString::fromLatin1(cual)] = [&] {
			camara.olvidar();
			pulsar();
			COMPROBAR(llega([&] { return camara.movimientos() == 0 && std::ranges::any_of(
								  camara.recibidos(), [](const CamaraFalsa::Recibido &r) {
									  return r.visca.startsWith(QByteArray::fromHex("8101043f02"));
								  }); }, 1500));
		};

	// Con un ayudante sin detector: la primera pulsación sigue y la segunda pausa.
	casos[u"ptz:seguir"_s] = [&] {
		ControlPtz &control = p.ventana->camara();
		control.seguidorDeLaPagina().seguidor().ayudante().ponerPrograma(
			QCoreApplication::applicationDirPath() + u"/seguimiento_falso.exe"_s);
		p.ventana->ponerCamaras(entradas().at(0).id, {});
		pulsar();
		COMPROBAR(control.seguimiento());
		pulsar();
		COMPROBAR(!control.seguimiento());
	};

	// «guardar» cambia de dónde vive el proyecto: al final.
	QStringList orden;
	for (const AccionTeclado &a : accionesDeTeclado())
		if (a.id != u"guardar"_s)
			orden.append(a.id);
	orden.append(u"guardar"_s);
	for (const QString &accion : orden) {
		if (!casos.contains(accion)) {
			std::printf("La acción «%s» no tiene su caso de prueba\n", qPrintable(accion));
			COMPROBAR(false);
			continue;
		}
		Configuracion una = p.ventana->configuracion();
		una.atajos = {};
		Atajos::poner(una.atajos, accion, {{u"Ctrl+J"_s}});
		COMPROBAR(p.ventana->aplicarConfiguracion(una, std::nullopt).isEmpty());
		const int antes = fallos;
		casos[accion]();
		if (fallos != antes)
			std::printf("  (en la acción «%s»)\n", qPrintable(accion));
		for (const Salida &s : p.proyecto().salidas())
			sesion.ponerNegro(s.id, false);
	}
	Configuracion fin = p.ventana->configuracion();
	fin.atajos = {};
	COMPROBAR(p.ventana->aplicarConfiguracion(fin, std::nullopt).isEmpty());
}

// El registro puede nombrar cosas de un proyecto que ya no está abierto.
void probarInformeDeOtroProyecto(std::unique_ptr<Motor> &motor, const QString &base, const QString &video,
								 const QString &imagen)
{
	const QString carpeta = base + u"/Carpeta de Zutano"_s;
	QDir().mkpath(carpeta);
	const QString suVideo = carpeta + u"/boda de Zutano.final.mp4"_s;
	COMPROBAR(QFile::copy(video, suVideo));
	const QString nombre = u"D'Zutano y el niño"_s;
	auto p = std::make_unique<Programa>(*motor, base + u"/configuracion2"_s);
	Proyecto suyo;
	const QUuid id = suyo.agregar(entrada(nombre, TipoContenido::Video, suVideo));
	suyo.agregar(entrada(u"Foto de Zutano"_s, TipoContenido::Imagen, carpeta + u"/no está Zutano.png"_s));
	suyo.agregar(entrada(u"Saludo a Zutano"_s, TipoContenido::Texto, u"Feliz aniversario, Zutano"_s));
	p->ventana->usarSinGuardar(suyo, u"El de Zutano"_s);
	p->ventana->sesion().lanzar(id);
	esperar(1500);
	// Lo que el motor de OBS escribe en otras situaciones.
	for (const QString &linea :
		 {u"\t- source: '%1' (ffmpeg_source)"_s.arg(nombre),
		  u"WASAPI: Device 'Consola USB' [48000 Hz] initialized (source: %1)"_s.arg(nombre),
		  u"%1: device.SetVideoConfig failed"_s.arg(nombre),
		  u"no se pudo abrir \\\\servidor-zutano\\Zutano\\acta.pdf (0x80070057)"_s,
		  u"Cargando D:/Fotos de Zutano/una.jpg"_s, u"\ttitle: Carta de Zutano - Bloc de notas"_s})
		blog(LOG_INFO, "%s", linea.toUtf8().constData());
	p->ventana->usarSinGuardar(Proyecto(), u"Otro"_s);
	esperar(200);
	COMPROBAR(leer(base + u"/motor/registro.log"_s).contains("Zutano"));
	// Se cierra todo y se vuelve a abrir: aquello queda en el registro anterior.
	p.reset();
	motor.reset();
	QString motivo;
	OpcionesMotor opciones;
	opciones.configuracion = base + u"/motor"_s;
	opciones.escuchar = false;
	opciones.tipoCamaraVirtual = u"sin_camara"_s;
	motor = Motor::iniciar(opciones, &motivo);
	COMPROBAR(motor != nullptr);
	if (!motor)
		return;
	p = std::make_unique<Programa>(*motor, base + u"/configuracion3"_s);
	Configuracion c = p->ventana->configuracion();
	c.logos.insert(YT.toString(QUuid::WithoutBraces), carpeta + u"/logo de Zutano.png"_s);
	c.carpeta = carpeta;
	COMPROBAR(p->ventana->aplicarConfiguracion(c, std::nullopt).isEmpty());
	COMPROBAR(leer(base + u"/motor/registro.anterior.log"_s).contains("Zutano"));

	const QString zip = base + u"/informe2.zip"_s, fuera = base + u"/informe2"_s;
	p->r.guardar = zip;
	p->r.botones = {u"Guardar…"_s};
	p->ventana->guardarInforme();
	QDir().mkpath(fuera);
	COMPROBAR(hecho(qEnvironmentVariable("SystemRoot") + u"/System32/tar.exe"_s, {u"-xf"_s, zip, u"-C"_s, fuera}));
	COMPROBAR(enNingunArchivo(fuera, u"Zutano"_s));
	const QByteArray anterior = leer(fuera + u"/registro.anterior.log"_s);
	// Lo que sirve para soporte sigue ahí.
	for (const char *queda : {"ffmpeg_source", "Device 'Consola USB' [48000 Hz] initialized", "<ruta>.mp4",
							  "<ruta>.pdf (0x80070057)", "<ruta>.jpg", "device.SetVideoConfig failed"})
		COMPROBAR(anterior.contains(queda));
	COMPROBAR(leer(fuera + u"/configuracion.json"_s).contains("<ruta>.png"));
	Q_UNUSED(imagen);
}

// Las capturas para comparar con los bocetos.
void retratar(Motor &motor, Programa &p, const QString &base)
{
	const QString carpeta = qEnvironmentVariable("CAPTURAS");
	if (carpeta.isEmpty())
		return;
	QDir().mkpath(carpeta);
	for (const QSize &tamano : {QSize(1440, 900), QSize(1366, 768)}) {
		const QString medida = u"%1x%2"_s.arg(tamano.width()).arg(tamano.height());
		p.ventana->resize(tamano);
		esperar(100);
		// Algo al aire, como en un culto.
		p.ventana->sesion().lanzar(p.proyecto().entradas().at(0).id);
		p.ventana->sesion().ponerEnPrevio(p.proyecto().entradas().at(1).id);
		en<QPushButton>(p.ventana.get(), u"abrirLateral"_s)->click();
		for (const char *patente : {"HJKL23", "XY9876", "ABCD12"}) {
			en<QLineEdit>(p.ventana.get(), u"patente"_s)->setText(QString::fromLatin1(patente));
			COMPROBAR(p.ventana->lateral().mostrar());
		}
		// La barra de estado se escribe cada segundo.
		esperar(1100);
		foto(p.ventana.get(), ("panel-" + medida.toLatin1()).constData());
		auto *engranaje = en<QPushButton>(p.ventana.get(), u"ajustesAviso"_s);
		engranaje->click();
		foto(p.ventana.get(), ("panel-ajustes-" + medida.toLatin1()).constData());
		engranaje->click();
		COMPROBAR(motor.capturarPantalla(SALA).save(carpeta + u"/sala-con-aviso-"_s + medida + u".png"_s));
		// El diálogo del informe, con la pregunta de verdad.
		auto preguntar = p.ventana->dialogos.elegir;
		p.ventana->dialogos.elegir = Dialogos().elegir;
		p.alDialogo([&](QDialog *d) { foto(d, ("informe-" + medida.toLatin1()).constData()); });
		p.ventana->guardarInforme();
		p.ventana->dialogos.elegir = preguntar;
		p.ventana->lateral().quitar();
	}
	Q_UNUSED(base);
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
		std::this_thread::sleep_for(std::chrono::seconds(150));
		std::printf("La prueba no termina; la última comprobación fue la de la línea %d\n", ultimaLinea.load());
		std::_Exit(4);
	}).detach();

	QTemporaryDir temporal;
	const QString base = temporal.path();
	const QString imagenAzul = pintar(base + u"/azul.png"_s, azul);
	const QString imagenVerde = pintar(base + u"/verde.png"_s, verde);
	const QString video = base + u"/pelicula.mp4"_s;
	COMPROBAR(hecho(QString::fromUtf8(FFMPEG),
					{u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s, u"color=0x808000:s=320x180:r=30:d=20"_s,
					 u"-pix_fmt"_s, u"yuv420p"_s, video}));
	QString motivo;
	OpcionesMotor opciones;
	opciones.configuracion = base + u"/motor"_s;
	opciones.escuchar = false;
	opciones.tipoCamaraVirtual = u"sin_camara"_s;
	std::unique_ptr<Motor> motor = Motor::iniciar(opciones, &motivo);
	if (!motor) {
		std::printf("No arranca el motor: %s\n", qPrintable(motivo));
		return 1;
	}
	{
		Programa p(*motor, base + u"/configuracion"_s);
		motor->ponerTransicion(YT, Transicion::Corte);
		motor->ponerTransicion(SALA, Transicion::Corte);
		Proyecto proyecto;
		const QUuid fondo = proyecto.agregar(entrada(u"Fondo"_s, TipoContenido::Imagen, imagenAzul));
		const QUuid otra = proyecto.agregar(entrada(u"Otra"_s, TipoContenido::Imagen, imagenVerde));
		p.ventana->usarSinGuardar(proyecto, u"Apoyo"_s);
		p.ventana->resize(1600, 900);
		esperar(200);

		probarAviso(*motor, p, base, fondo, otra);
		// Las patentes no quedan en ningún sitio del disco.
		p.reabrir();
		COMPROBAR(p.ventana->lateral().recientes().isEmpty());
		COMPROBAR(enNingunArchivo(base + u"/configuracion"_s, PATENTE));
		COMPROBAR(enNingunArchivo(base + u"/motor"_s, PATENTE));
		p.ventana->usarSinGuardar(proyecto, u"Apoyo"_s);
		probarPlegado(p);
		p.ventana->usarSinGuardar(proyecto, u"Apoyo"_s);
		retratar(*motor, p, base);
		p.ventana->usarSinGuardar(proyecto, u"Apoyo"_s);
		probarAtajos(*motor, p);
		probarInforme(*motor, p, base);
		p.ventana->usarSinGuardar(proyecto, u"Apoyo"_s);
		probarSegundoPlano(p);
		probarFoco(p);
		probarTodasLasAcciones(*motor, p, base, video, imagenVerde);
	}
	probarInformeDeOtroProyecto(motor, base, video, imagenVerde);
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
