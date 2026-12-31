#include "telefonos.h"

#include "biblia_panel.h"
#include "camara_control.h"
#include "clave.h"
#include "culto_panel.h"
#include "imagen.h"
#include "letra_panel.h"
#include "patente.h"
#include "ventana.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDate>
#include <QDialog>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QPushButton>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace {

Resultado no(const QString &motivo)
{
	return {false, motivo};
}

// Vacío es que fue bien.
Resultado segun(const QString &motivo, const QString &bien = {})
{
	return motivo.isEmpty() ? Resultado{true, bien} : no(motivo);
}

QString nombreDeTipo(TipoContenido tipo)
{
	switch (tipo) {
	case TipoContenido::Camara: return u"Cámara"_s;
	case TipoContenido::Video: return u"Video"_s;
	case TipoContenido::Imagen: return u"Imagen"_s;
	case TipoContenido::Texto: return u"Texto"_s;
	case TipoContenido::Composicion: return u"Composición"_s;
	case TipoContenido::Audio: return u"Audio"_s;
	default: return u"Entrada"_s;
	}
}

} // namespace

Telefonos::Telefonos(Ventana &ventana, const QString &carpeta, QSettings &ajustes)
	: ventana_(ventana), carpeta_(carpeta), ajustes_(ajustes), recibidos_(carpeta),
	  descargador_(recibidos_.carpeta()), herramientas_(carpeta + u"/herramientas"_s)
{
	// Lo que quedó a medias de otra vez.
	QDir dir(recibidos_.carpeta());
	for (const QString &resto : dir.entryList({u"*.llegando"_s, u"*.part"_s}, QDir::Files))
		dir.remove(resto);

	descargador_.calidad = ajustes_.value(u"telefonos/calidad"_s, calidadPredeterminada).toInt();
	descargador_.rutas = [this] {
		return RutasDescarga{herramientas_.ytdlp(), herramientas_.deno(), QCoreApplication::applicationDirPath()};
	};
	descargador_.alCambiar = [this] {
		if (pintarRecibidos_)
			pintarRecibidos_();
	};
	descargador_.alTerminar = [this](const Descarga &d) { terminoDescarga(d); };
	herramientas_.ocupado = [this] { return ventana_.motor().ocupado() || descargador_.ocupado(); };
	servidor_ = std::make_unique<ServidorTelefonos>(*this, recibidos_.carpeta());

	// La cámara PTZ y el seguimiento, por la misma puerta que la página y los atajos.
	camara.hay = [this] { return ventana_.camara().configurada(); };
	camara.posiciones = [this] {
		QList<std::pair<int, QString>> lista;
		const QJsonObject &nombres = ventana_.configuracion().ptzPosiciones;
		for (int memoria = 0; memoria < Visca::memorias; ++memoria)
			if (const QString nombre = nombres.value(QString::number(memoria)).toString(); !nombre.isEmpty())
				lista.append({memoria, nombre});
		return lista;
	};
	camara.ir = [this](int memoria) {
		ControlPtz &control = ventana_.camara();
		if (control.estado() == ConexionEstado::NoResponde)
			return u"La cámara no responde."_s;
		control.ir(memoria);
		return QString();
	};
	camara.ultima = [this] { return ventana_.camara().ultima(); };
	camara.estado = [this] { return ventana_.camara().textoEstado(); };
	camara.detener = [this] { ventana_.camara().detener(); };
	camara.alternar = [this] { return ventana_.camara().alternar(); };
	camara.generalPuesta = [this] { return ventana_.camara().generalAlAire(); };
	camara.seguimientoPausado = [this] { return !ventana_.camara().seguimiento(); };
	camara.pausarSeguimiento = [this](bool pausar) {
		// Una automatización manda más que un teléfono que quiere reanudar.
		if (!pausar && ventana_.culto().usaCamara())
			return u"Una automatización está usando la cámara: espera o detenla."_s;
		const QString motivo = ventana_.camara().seguimientoSolo(!pausar);
		return motivo.isEmpty() ? motivo : u"No se puede seguir: "_s + motivo;
	};

	// Después de que la ventana esté armada.
	QTimer::singleShot(0, this, [this] {
		cambiaronRecibidos();
		if (ajustes_.value(u"telefonos/encendido"_s, false).toBool()) {
			if (const QString motivo = encender(); !motivo.isEmpty())
				ventana_.avisar(u"Teléfonos: %1"_s.arg(motivo));
		}
	});
	QTimer::singleShot(30'000, this, [this] { revisarHerramientas(); });
}

Telefonos::~Telefonos()
{
	// Primero el servidor: deja de pedir cosas.
	servidor_.reset();
	pintarAjustes_ = nullptr;
	pintarRecibidos_ = nullptr;
}

// ---- El servidor --------------------------------------------------------------

QList<Red> Telefonos::redes() const
{
	return ventana_.dialogos.redes();
}

QHostAddress Telefonos::red() const
{
	const QList<Red> todas = redes();
	const QString elegida = ajustes_.value(u"telefonos/red"_s).toString();
	for (const Red &r : todas)
		if (r.ip.toString() == elegida)
			return r.ip;
	return todas.isEmpty() ? QHostAddress() : todas.first().ip;
}

void Telefonos::ponerRed(const QString &ip)
{
	ajustes_.setValue(u"telefonos/red"_s, ip);
	if (servidor_->encendido())
		encender();
}

quint16 Telefonos::puerto() const
{
	return quint16(ajustes_.value(u"telefonos/puerto"_s, puertoPredeterminado).toInt());
}

void Telefonos::ponerPuerto(int puerto)
{
	ajustes_.setValue(u"telefonos/puerto"_s, puerto);
}

QString Telefonos::claveEn(Acceso nivel) const
{
	return carpeta_ + (nivel == Acceso::Operador ? u"/telefonos-operador.clave"_s : u"/telefonos-ayudante.clave"_s);
}

QString Telefonos::clave(Acceso nivel) const
{
	return leerClave(claveEn(nivel));
}

QString Telefonos::ponerClaves(const QString &ayudante, const QString &operador)
{
	if (const QString motivo = motivoDeClaves(ayudante, operador); !motivo.isEmpty())
		return motivo;
	QString error = guardarClave(claveEn(Acceso::Ayudante), ayudante);
	if (error.isEmpty())
		error = guardarClave(claveEn(Acceso::Operador), operador);
	if (!error.isEmpty())
		return error;
	ventana_.motor().ocultar({ventana_.clave(), ayudante, operador});
	servidor_->ponerClaves(ayudante, operador);
	return {};
}

QString Telefonos::encender()
{
	// La primera vez se inventan las claves; se ven en la misma ventana.
	if (!motivoDeClaves(clave(Acceso::Ayudante), clave(Acceso::Operador)).isEmpty()) {
		if (const QString error = ponerClaves(claveNueva(), claveNueva()); !error.isEmpty())
			return error;
	}
	const QHostAddress donde = red();
	if (donde.isNull())
		return u"Este PC no está en ninguna red. Conéctalo al Wi-Fi o al cable y vuelve a intentarlo."_s;
	const QString motivo =
		servidor_->encender(donde, puerto(), clave(Acceso::Ayudante), clave(Acceso::Operador));
	encendidoHace_.start();
	ajustes_.setValue(u"telefonos/encendido"_s, motivo.isEmpty());
	conectadosCambiaron();
	return motivo;
}

void Telefonos::apagar()
{
	servidor_->apagar();
	ajustes_.setValue(u"telefonos/encendido"_s, false);
	conectadosCambiaron();
}

void Telefonos::conectadosCambiaron()
{
	ventana_.pintarTelefonos(servidor_->encendido(), int(servidor_->conectados().size()));
	if (pintarAjustes_)
		pintarAjustes_();
}

// ---- Lo que ve la página ------------------------------------------------------

QJsonObject Telefonos::estado(Acceso nivel)
{
	Sesion &sesion = ventana_.sesion();
	const Proyecto &proyecto = ventana_.proyecto();
	Motor &motor = ventana_.motor();
	QJsonObject o;
	QJsonArray salidas;
	QList<QUuid> alAire;
	for (const Salida &s : proyecto.salidas()) {
		const QUuid puesta = sesion.alAire(s.id);
		const Entrada *e = proyecto.buscar(puesta);
		salidas.append(QJsonObject{
			{u"id"_s, s.id.toString()},
			{u"nombre"_s, s.nombre},
			{u"clase"_s, s.id == Salidas::youtube ? u"youtube"_s : s.id == Salidas::sala ? u"sala"_s : QString()},
			{u"puesto"_s, e ? e->nombre : QString()},
			{u"entrada"_s, puesta.isNull() ? QString() : puesta.toString()},
			{u"negro"_s, sesion.enNegro(s.id)},
			{u"logo"_s, motor.tapa(s.id) == Tapa::Logo},
			{u"hayLogo"_s, !ventana_.configuracion()
								.logos.value(s.id.toString(QUuid::WithoutBraces))
								.toString()
								.isEmpty()},
		});
		if (e && !alAire.contains(puesta))
			alAire.append(puesta);
	}
	o[u"salidas"_s] = salidas;
	if (motor.hayLetra())
		o[u"letra"_s] = QJsonObject{{u"texto"_s, motor.letra().texto}, {u"pie"_s, motor.letra().pie}};
	o[u"patente"_s] = ventana_.lateral().puesta();
	QStringList destinos;
	for (const QUuid &id : ventana_.lateral().destinos())
		if (const Salida *s = proyecto.buscarSalida(id))
			destinos.append(s->nombre);
	o[u"destinosLetra"_s] = destinos.join(u", "_s);

	// El orden del culto lo ven los dos; lanzarlo, solo el Operador.
	PanelCulto &culto = ventana_.culto();
	if (const OrdenCulto *orden = culto.culto().orden(culto.culto().actual)) {
		QJsonArray puntos;
		for (int i = 0; i < orden->puntos.size(); ++i) {
			const Punto &p = orden->puntos.at(i);
			puntos.append(QJsonObject{{u"id"_s, p.id.toString()},
									  {u"nombre"_s, culto.nombreDelPunto(p)},
									  {u"puesto"_s, i == culto.punto()},
									  {u"falta"_s, culto.falta(p)}});
		}
		o[u"orden"_s] = QJsonObject{{u"nombre"_s, orden->nombre}, {u"puntos"_s, puntos}};
	}
	if (culto.corriendo())
		o[u"marcha"_s] = culto.marcha();
	if (nivel == Acceso::Operador) {
		QJsonArray automatizaciones;
		for (const Automatizacion &a : culto.culto().automatizaciones)
			automatizaciones.append(QJsonObject{{u"id"_s, a.id.toString()}, {u"nombre"_s, a.nombre}});
		o[u"automatizaciones"_s] = automatizaciones;
	}
	if (nivel != Acceso::Operador)
		return o;

	QJsonArray entradas, videos;
	int numero = 0;
	for (const Entrada &e : proyecto.entradas()) {
		++numero;
		entradas.append(QJsonObject{
			{u"id"_s, e.id.toString()},
			{u"numero"_s, numero},
			{u"nombre"_s, e.nombre},
			{u"tipo"_s, nombreDeTipo(e.contenido.tipo)},
			{u"soloAudio"_s, soloAudio(e.contenido)},
			// Cambia cuando cambia lo que se ve, para que el teléfono la vuelva a pedir.
			{u"miniatura"_s, motor.ultimaMiniatura(e.id).isNull()
								 ? 0
								 : int(qHash(e.contenido.dato) % 1'000'000) + 1},
		});
		if (sesion.suena(e.id) && !alAire.contains(e.id))
			alAire.append(e.id);
	}
	for (const QUuid &id : std::as_const(alAire)) {
		const EstadoMedio medio = motor.medio(id);
		if (!medio.hay || medio.duracionMs <= 0)
			continue;
		const qint64 s = std::max<qint64>(0, medio.duracionMs - medio.posicionMs) / 1000;
		videos.append(QJsonObject{{u"id"_s, id.toString()},
								  {u"nombre"_s, proyecto.buscar(id)->nombre},
								  {u"reproduciendo"_s, medio.reproduciendo},
								  {u"restante"_s, u"%1:%2"_s.arg(s / 60).arg(s % 60, 2, 10, QChar(u'0'))}});
	}
	o[u"entradas"_s] = entradas;
	o[u"videos"_s] = videos;
	if (ventana_.retornoActivo()) {
		const Entrada *puesta = proyecto.buscar(sesion.alAire(Salidas::retorno));
		o[u"retorno"_s] = QJsonObject{
			{u"distinto"_s, motor.retornoDistinto()},
			{u"negro"_s, sesion.negroPropio(Salidas::retorno)},
			{u"puesto"_s, puesta ? puesta->nombre : QString()},
			{u"previo"_s, !sesion.previo().isNull()},
		};
	}
	const bool hay = camara.hay && camara.hay();
	const bool sigue = hay && camara.seguimientoPausado && camara.pausarSeguimiento;
	if (hay) {
		QJsonArray posiciones;
		if (hay && camara.posiciones && camara.ir)
			for (const auto &[memoria, nombre] : camara.posiciones())
				posiciones.append(QJsonObject{{u"memoria"_s, memoria}, {u"nombre"_s, nombre}});
		QJsonObject c{{u"posiciones"_s, posiciones},
					  {u"detener"_s, hay && camara.detener},
					  {u"ultima"_s, hay && camara.ultima ? camara.ultima() : -1},
					  {u"estado"_s, hay && camara.estado ? camara.estado() : QString()}};
		if (camara.alternar)
			c[u"generalPuesta"_s] = camara.generalPuesta && camara.generalPuesta();
		if (sigue)
			c[u"seguimientoPausado"_s] = camara.seguimientoPausado();
		o[u"camara"_s] = c;
	}
	return o;
}

QJsonObject Telefonos::consultar(const QString &consulta, const QString &texto)
{
	QJsonObject o;
	if (consulta == u"himnos"_s) {
		const Himnario &h = ventana_.lateral().himnos().himnario();
		QJsonArray lista;
		for (const int n : h.buscar(texto, 30))
			if (const Himno *himno = h.buscar(n))
				lista.append(QJsonObject{{u"numero"_s, n}, {u"titulo"_s, himno->titulo}});
		o[u"himnos"_s] = lista;
		if (!h.cuantos())
			o[u"mensaje"_s] = u"El PC todavía no tiene himnario."_s;
		else if (lista.isEmpty())
			o[u"mensaje"_s] = u"Ningún himno dice eso."_s;
	} else if (consulta == u"himno"_s) {
		const Himno *h = ventana_.lateral().himnos().himnario().buscar(texto.toInt());
		if (!h) {
			o[u"mensaje"_s] = u"Ese himno no está."_s;
			return o;
		}
		QJsonArray partes;
		for (const Parte &p : partesDe(*h))
			partes.append(QJsonObject{{u"nombre"_s, p.nombre}, {u"texto"_s, p.texto}});
		o[u"titulo"_s] = h->titulo;
		o[u"partes"_s] = partes;
	} else if (consulta == u"biblia"_s) {
		return ventana_.lateral().biblia().buscarRemoto(texto);
	}
	return o;
}

QByteArray Telefonos::miniatura(const QUuid &entrada)
{
	if (!ventana_.proyecto().buscar(entrada))
		return {};
	const QImage imagen = ventana_.motor().ultimaMiniatura(entrada);
	if (imagen.isNull())
		return {};
	QByteArray datos;
	QBuffer buffer(&datos);
	buffer.open(QIODevice::WriteOnly);
	imagen.scaledToWidth(std::min(imagen.width(), 320), Qt::SmoothTransformation)
		.convertToFormat(QImage::Format_RGB32)
		.save(&buffer, "jpg", 80);
	return datos;
}

// ---- Las órdenes --------------------------------------------------------------

// Aquí no se pregunta nada con ventanas: la orden llega de otro equipo.
Resultado Telefonos::ordenar(const QString &orden, const QJsonObject &datos, const QString &quien)
{
	Sesion &sesion = ventana_.sesion();
	Motor &motor = ventana_.motor();
	PanelLateral &lateral = ventana_.lateral();
	const QUuid entrada = QUuid::fromString(datos[u"entrada"_s].toString());
	const Entrada *e = ventana_.proyecto().buscar(entrada);
	const QUuid salida = QUuid::fromString(datos[u"salida"_s].toString());
	const Salida *s = ventana_.proyecto().buscarSalida(salida);
	// En el PC se ve quién lo hizo; en el teléfono, qué pasó.
	const auto hecho = [this, &quien](const QString &que) {
		ventana_.avisar(u"%1: %2"_s.arg(quien, que));
		ventana_.actualizar();
		return Resultado{true, que.left(1).toUpper() + que.mid(1) + u'.'};
	};
	const auto donde = [this, &lateral] {
		QStringList nombres;
		for (const QUuid &id : lateral.destinos())
			if (const Salida *d = ventana_.proyecto().buscarSalida(id))
				nombres.append(d->id == Salidas::sala ? u"la sala"_s : d->nombre);
		return nombres.join(u" y "_s);
	};

	if (orden == u"himno.poner"_s) {
		const int numero = datos[u"numero"_s].toInt();
		if (const QString motivo = lateral.himnos().ponerRemoto(numero, datos[u"parte"_s].toInt()); !motivo.isEmpty())
			return no(motivo);
		return hecho(u"himno %1 en %2"_s.arg(numero).arg(donde()));
	}
	if (orden == u"biblia.poner"_s) {
		const Cita cita{datos[u"libro"_s].toInt(), datos[u"capitulo"_s].toInt(), datos[u"versiculo"_s].toInt(),
						datos[u"hasta"_s].toInt()};
		if (const QString motivo = lateral.biblia().ponerRemoto(cita); !motivo.isEmpty())
			return no(motivo);
		return hecho(u"%1 en %2"_s.arg(nombreDeCita(cita.libro, cita.capitulo, cita.versiculo), donde()));
	}
	if (orden == u"letra.quitar"_s) {
		motor.quitarLetra();
		return hecho(u"quitó la letra"_s);
	}
	if (orden == u"patente.mostrar"_s) {
		if (const QString motivo = lateral.mostrarRemota(datos[u"patente"_s].toString()); !motivo.isEmpty())
			return no(motivo);
		// La patente no se repite en el aviso: es un dato de una persona.
		Resultado r = hecho(u"aviso de vehículo en la sala"_s);
		if (!ventana_.sala().visible())
			r.mensaje = u"El aviso está puesto, pero la sala no está en ninguna pantalla: nadie lo verá."_s;
		return r;
	}
	if (orden == u"patente.quitar"_s) {
		lateral.quitar();
		return hecho(u"quitó el aviso de vehículo"_s);
	}
	if (orden == u"lanzar"_s) {
		if (!e)
			return no(u"Esa entrada ya no está en la bóveda."_s);
		const QString nombre = e->nombre;
		const QString destino = datos[u"destino"_s].toString();
		if (soloAudio(e->contenido) && sesion.suena(entrada)) {
			sesion.detenerAudio(entrada);
			return hecho(u"detuvo «%1»"_s.arg(nombre));
		}
		if (esArchivo(e->contenido.tipo) && !QFileInfo::exists(e->contenido.dato))
			return no(u"El archivo de «%1» ya no está en el PC."_s.arg(nombre));
		if (soloAudio(e->contenido)) {
			if (!sesion.lanzar(entrada))
				return no(u"No se pudo poner a sonar."_s);
			return hecho(u"puso a sonar «%1»"_s.arg(nombre));
		}
		const Destinos destinos = destino == u"youtube"_s ? Destinos{Salidas::youtube}
								  : destino == u"sala"_s  ? Destinos{Salidas::sala}
								  : destino == u"ambas"_s ? Destinos{Salidas::youtube, Salidas::sala}
														  : Destinos{};
		if (destinos.isEmpty() || !sesion.lanzar(entrada, destinos))
			return no(u"No se pudo lanzar."_s);
		return hecho(u"«%1» en %2"_s.arg(
			nombre, destino == u"ambas"_s ? u"YouTube y la sala"_s
					: destino == u"sala"_s ? u"la sala"_s
										   : u"YouTube"_s));
	}
	if (orden == u"video.reproducir"_s || orden == u"video.inicio"_s) {
		if (!e || !motor.medio(entrada).hay)
			return no(u"Ese video ya no está."_s);
		if (orden == u"video.inicio"_s) {
			motor.irA(entrada, 0);
			return hecho(u"volvió al inicio «%1»"_s.arg(e->nombre));
		}
		const bool reproducir = datos[u"reproducir"_s].toBool();
		motor.reproducir(entrada, reproducir);
		return hecho(u"%1 «%2»"_s.arg(reproducir ? u"reprodujo"_s : u"pausó"_s, e->nombre));
	}
	if (orden == u"negro"_s) {
		if (!s)
			return no(u"Esa salida ya no está."_s);
		const bool poner = datos[u"poner"_s].toBool();
		sesion.ponerNegro(salida, poner);
		return hecho(u"%1 %2"_s.arg(s->nombre, poner ? u"en negro"_s : u"sin negro"_s));
	}
	if (orden == u"logo"_s) {
		const bool poner = datos[u"poner"_s].toBool();
		if (!s || (poner && ventana_.configuracion().logos.value(salida.toString(QUuid::WithoutBraces))
								.toString()
								.isEmpty()))
			return no(u"Esa salida no tiene logo elegido en el PC."_s);
		motor.ponerTapa(salida, poner ? Tapa::Logo : Tapa::Ninguna);
		return hecho(u"%1 %2"_s.arg(s->nombre, poner ? u"con el logo"_s : u"sin logo"_s));
	}
	if (orden.startsWith(u"retorno."_s)) {
		if (!ventana_.retornoActivo())
			return no(u"El retorno está apagado en el PC."_s);
		if (orden == u"retorno.previo"_s) {
			const Entrada *previo = ventana_.proyecto().buscar(sesion.previo());
			if (!previo || soloAudio(previo->contenido))
				return no(u"En el Previo no hay nada que enviar al retorno."_s);
			const QString nombre = previo->nombre;
			ventana_.enviarPrevioAlRetorno();
			return hecho(u"«%1» solo en el retorno"_s.arg(nombre));
		}
		if (orden == u"retorno.igual"_s) {
			ventana_.retornoIgual();
			return hecho(u"retorno igual a la sala"_s);
		}
		const bool poner = datos[u"poner"_s].toBool();
		sesion.ponerNegro(Salidas::retorno, poner);
		return hecho(poner ? u"retorno en negro"_s : u"retorno sin negro"_s);
	}
	if (orden.startsWith(u"orden."_s) || orden.startsWith(u"automatizacion."_s)) {
		QString que;
		if (const QString motivo = ordenDelCulto(orden, datos, &que); !motivo.isEmpty())
			return no(motivo);
		return hecho(que);
	}
	const bool hayCamara = camara.hay && camara.hay();
	if (orden == u"camara.posicion"_s && hayCamara && camara.ir && camara.posiciones) {
		const int memoria = datos[u"memoria"_s].toInt(-1);
		for (const auto &[suya, nombre] : camara.posiciones()) {
			if (suya != memoria)
				continue;
			if (const QString motivo = camara.ir(memoria); !motivo.isEmpty())
				return no(motivo);
			return hecho(u"la cámara va a «%1»"_s.arg(nombre));
		}
		return no(u"Esa posición ya no está guardada."_s);
	}
	if (orden == u"camara.detener"_s && hayCamara && camara.detener) {
		camara.detener();
		return hecho(u"detuvo la cámara"_s);
	}
	if (orden == u"camara.alternar"_s && hayCamara && camara.alternar) {
		if (const QString motivo = camara.alternar(); !motivo.isEmpty())
			return no(u"No se cambia de cámara: "_s + motivo);
		return hecho(u"alternó la cámara general y la PTZ"_s);
	}
	if (orden == u"seguimiento.pausar"_s && camara.pausarSeguimiento) {
		const bool pausar = datos[u"pausar"_s].toBool();
		if (const QString motivo = camara.pausarSeguimiento(pausar); !motivo.isEmpty())
			return no(motivo);
		return hecho(pausar ? u"pausó el seguimiento"_s : u"reanudó el seguimiento"_s);
	}
	return no(u"Eso no está disponible ahora."_s);
}

// Por identificador, no por su sitio en la lista: pudo cambiar mientras se miraba.
QString Telefonos::ordenDelCulto(const QString &orden, const QJsonObject &datos, QString *que)
{
	PanelCulto &culto = ventana_.culto();
	const Culto &c = culto.culto();
	if (orden == u"automatizacion.detener"_s) {
		if (!culto.corriendo())
			return u"No hay ninguna automatización en marcha."_s;
		culto.detener();
		*que = u"detuvo la automatización"_s;
		return {};
	}
	if (culto.corriendo())
		return u"Hay una automatización en marcha: espera o detenla."_s;
	if (orden == u"automatizacion.ejecutar"_s) {
		const Automatizacion *a = c.automatizacion(QUuid::fromString(datos[u"automatizacion"_s].toString()));
		if (!a)
			return u"Esa automatización ya no está."_s;
		const QUuid id = a->id;
		const QString nombre = a->nombre;
		culto.ejecutar(id);
		*que = u"ejecutó «%1»"_s.arg(nombre);
		return culto.avisoVisible();
	}
	const OrdenCulto *o = c.orden(c.actual);
	if (!o || o->puntos.isEmpty())
		return u"En el PC no hay ningún orden del culto."_s;
	const auto puesto = [&culto, &c]() -> QString {
		const OrdenCulto *o = c.orden(c.actual);
		const int i = culto.punto();
		return o && i >= 0 && i < o->puntos.size() ? culto.nombreDelPunto(o->puntos.at(i)) : QString();
	};
	if (orden == u"orden.punto"_s) {
		const QUuid id = QUuid::fromString(datos[u"punto"_s].toString());
		for (int i = 0; i < o->puntos.size(); ++i) {
			if (o->puntos.at(i).id != id)
				continue;
			if (const QString falta = culto.falta(o->puntos.at(i)); !falta.isEmpty())
				return u"No se puede lanzar: "_s + falta;
			culto.irA(i);
			if (culto.punto() != i || !culto.avisoVisible().isEmpty())
				return culto.avisoVisible().isEmpty() ? u"No se pudo lanzar."_s : culto.avisoVisible();
			*que = u"puso «%1» del orden"_s.arg(puesto());
			return {};
		}
		return u"Ese punto ya no está en el orden."_s;
	}
	const int sentido = orden == u"orden.siguiente"_s ? 1 : -1;
	const int punto = culto.punto(), parte = culto.parte();
	culto.avanzar(sentido);
	if (culto.punto() == punto && culto.parte() == parte && !culto.corriendo()) {
		// Puede haber pasado una lámina de la entrada, que no cambia de punto.
		const bool lamina = punto >= 0 && punto < o->puntos.size() &&
							o->puntos.at(punto).tipo == TipoPunto::Entrada &&
							ventana_.motor().medio(o->puntos.at(punto).entrada).elementos > 1;
		if (!culto.avisoVisible().isEmpty())
			return culto.avisoVisible();
		if (!lamina)
			return sentido > 0 ? u"Es el final del orden."_s : u"Es el principio del orden."_s;
	}
	*que = u"%1 en el orden: «%2»"_s.arg(sentido > 0 ? u"avanzó"_s : u"retrocedió"_s, puesto());
	return {};
}

void Telefonos::leerComoOrden(const QUuid &id)
{
	const auto r = recibidos_.buscar(id);
	if (!r || r->tipo != Recibido::Tipo::Foto)
		return;
	PanelCulto &culto = ventana_.culto();
	if (culto.leyendo()) {
		ventana_.avisar(u"Ya se está leyendo una foto."_s);
		return;
	}
	// A la vista, para que se lea cómo va y lo que falle.
	if (auto *pestana = ventana_.findChild<QPushButton *>(u"pestanaOrden"_s))
		pestana->click();
	ventana_.avisar(u"Leyendo la foto: se abrirá la revisión antes de agregar nada."_s);
	culto.leerFoto(r->archivo);
}

// ---- Recibidos ----------------------------------------------------------------

Resultado Telefonos::recibir(const Recibido &recibido)
{
	if (!recibidos_.hayHueco() || recibidos_.agregar(recibido).isNull())
		return no(u"Hay demasiadas cosas sin revisar en el PC."_s);
	const QString que = recibido.tipo == Recibido::Tipo::Foto    ? u"una foto"_s
						: recibido.tipo == Recibido::Tipo::Video ? u"un video"_s
																 : u"un enlace"_s;
	ventana_.avisar(u"Llegó %1 de %2: está en «Recibidos»."_s.arg(que, recibido.quien));
	cambiaronRecibidos();
	return {true, u"Llegó al PC. Está en «Recibidos» y no se muestra hasta que lo acepten."_s};
}

void Telefonos::cambiaronRecibidos()
{
	ventana_.pintarRecibidos(int(recibidos_.lista().size()));
	if (pintarRecibidos_)
		pintarRecibidos_();
}

void Telefonos::pegar()
{
	const Portapapeles p = ventana_.dialogos.portapapeles();
	Recibido r;
	r.quien = u"Este PC"_s;
	const QString base = recibidos_.carpeta() + u"/pegada-"_s + QUuid::createUuid().toString(QUuid::Id128);
	QString motivo;
	if (!p.archivos.isEmpty()) {
		// Una foto copiada en el Explorador. Los videos se arrastran a la bóveda.
		if (!extensiones(TipoContenido::Imagen).contains(QFileInfo(p.archivos.first()).suffix().toLower()))
			return;
		QDir().mkpath(recibidos_.carpeta());
		r.archivo = limpiarImagen(p.archivos.first(), base, &motivo);
		r.titulo = Recibidos::tituloLimpio(QFileInfo(p.archivos.first()).completeBaseName());
	} else if (!p.imagen.isNull()) {
		QDir().mkpath(recibidos_.carpeta());
		r.archivo = guardarImagen(p.imagen, base);
		r.titulo = u"Imagen pegada"_s;
		motivo = u"No se pudo guardar la imagen pegada."_s;
	} else {
		const QString texto = p.texto.trimmed();
		if (!texto.startsWith(u"http://"_s) && !texto.startsWith(u"https://"_s))
			return;
		if (const QString mal = motivoDeEnlace(texto); !mal.isEmpty()) {
			ventana_.avisar(mal);
			return;
		}
		r.tipo = Recibido::Tipo::Enlace;
		r.enlace = texto;
		r.titulo = QUrl(texto).host();
	}
	if (r.tipo != Recibido::Tipo::Enlace && r.archivo.isEmpty()) {
		ventana_.avisar(motivo);
		return;
	}
	if (const Resultado hecho = recibir(r); !hecho.bien) {
		QFile::remove(r.archivo);
		ventana_.avisar(hecho.mensaje);
	}
}

void Telefonos::aceptar(const QUuid &id)
{
	const auto r = recibidos_.buscar(id);
	if (!r)
		return;
	if (r->tipo == Recibido::Tipo::Enlace) {
		if (const Descarga *d = descargador_.buscar(id)) {
			if (d->estado == Descarga::Estado::Lista)
				terminoDescarga(*d);
			else
				descargador_.reintentar(id);
			return;
		}
		if (ventana_.motor().transmitiendo() &&
			!ventana_.dialogos.confirmar(
				&ventana_, u"Descargar durante la transmisión"_s,
				u"Descargar ahora usa la misma conexión a internet que la transmisión y puede afectarla. ¿Descargar?"_s,
				u"Descargar"_s))
			return;
		if (const QString motivo = descargador_.agregar(id, r->enlace); !motivo.isEmpty())
			ventana_.avisar(motivo);
		return;
	}
	if (!ventana_.agregarRecibido(r->archivo, r->titulo)) {
		ventana_.avisar(u"Ese archivo no se pudo agregar a la bóveda."_s);
		return;
	}
	recibidos_.aceptar(id);
	cambiaronRecibidos();
}

void Telefonos::descartar(const QUuid &id)
{
	descargador_.quitar(id);
	recibidos_.descartar(id);
	cambiaronRecibidos();
}

void Telefonos::terminoDescarga(const Descarga &d)
{
	// Se copia: al quitarla de la cola deja de existir.
	const Descarga lista = d;
	const auto r = recibidos_.buscar(lista.id);
	if (!r)
		return;
	const QString titulo = Recibidos::tituloLimpio(lista.titulo);
	if (!ventana_.agregarRecibido(lista.archivo, titulo.isEmpty() ? r->titulo : titulo)) {
		ventana_.avisar(u"Se descargó el video, pero no se pudo agregar a la bóveda."_s);
		return;
	}
	recibidos_.aceptar(lista.id);
	ventana_.avisar(u"Video descargado: ya está en la bóveda."_s);
	cambiaronRecibidos();
}

// ---- Las herramientas de descarga ---------------------------------------------

void Telefonos::ponerCalidad(int alto)
{
	ajustes_.setValue(u"telefonos/calidad"_s, alto);
	descargador_.calidad = alto;
}

void Telefonos::revisarHerramientas()
{
	// Una vez al día, solo si ya se usan y nunca al aire.
	const QString hoy = QDate::currentDate().toString(Qt::ISODate);
	if (herramientas_.ytdlp().isEmpty() || !ajustes_.value(u"telefonos/revisar"_s, true).toBool() ||
		ajustes_.value(u"telefonos/revisado"_s).toString() == hoy || herramientas_.ocupado())
		return;
	herramientas_.revisar([this, hoy](const QString &nuevo, const QString &error) {
		if (!error.isEmpty())
			return;
		ajustes_.setValue(u"telefonos/revisado"_s, hoy);
		if (nuevo.isEmpty())
			return;
		avisoHerramientas_ = u"Hay versión nueva: %1."_s.arg(nuevo);
		ventana_.avisar(u"Hay una versión nueva de la herramienta de descarga. Actualízala en «Teléfonos»."_s);
		if (pintarAjustes_)
			pintarAjustes_();
	});
}

void Telefonos::instalarHerramientas()
{
	const auto decir = [this](const QString &texto) {
		avisoHerramientas_ = texto;
		if (pintarAjustes_)
			pintarAjustes_();
	};
	herramientas_.instalar(decir, [decir](const QString &error) {
		decir(error.isEmpty() ? u"Herramientas al día."_s : error);
	});
}
