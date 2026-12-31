// El orden del culto, la lectura de programas y el motor de las automatizaciones. Sin
// pantalla y con reloj falso. Todos los textos son inventados.

#include "comun.h"
#include "automatizacion.h"
#include "lectura_programa.h"

namespace {

Paso paso(TipoPaso tipo, Rol rol = Rol::Ninguno)
{
	Paso p;
	p.tipo = tipo;
	p.rol = rol;
	return p;
}

QStringList textos(const QList<Propuesta> &lista, bool todas = false)
{
	QStringList s;
	for (const Propuesta &p : lista)
		if (todas || p.incluir)
			s.append(p.texto);
	return s;
}

QList<Propuesta> analizar(const QString &texto, const TituloDeHimno &titulo = {})
{
	return analizarPrograma(lineasDeTexto(texto), titulo);
}

QString uno(const QString &linea)
{
	return textos(analizar(linea)).join(u" | "_s);
}

void probarGuardado(const QString &carpeta)
{
	Culto c;
	const QUuid primero = c.agregarOrden(QDate(2026, 12, 19), u"Mañana"_s);
	c.orden(primero)->puntos = {{QUuid::createUuid(), TipoPunto::Himno, u"Uno"_s, 25},
								{QUuid::createUuid(), TipoPunto::Lectura, u"Juan 3:16"_s}};
	c.orden(primero)->puntos[0].destino = DestinoCulto::Sala;
	c.orden(primero)->puntos[1].nota = u"nota «ñ»"_s;
	Automatizacion a = plantillaHimno();
	a.casilla = c.casillaLibre();
	c.automatizaciones.append(a);
	c.roles.pantalla = QUuid::createUuid();
	// Varios por fecha y copiar el de otra.
	const QUuid segundo = c.agregarOrden(QDate(2026, 12, 19), u"Tarde"_s);
	const QUuid copia = c.agregarOrden(QDate(2026, 12, 26), u"Mañana"_s, primero);
	COMPROBAR(c.ordenes.size() == 3 && c.actual == copia && c.orden(segundo)->puntos.isEmpty());
	COMPROBAR(c.orden(copia)->puntos.size() == 2 && c.orden(copia)->puntos[0].himno == 25);
	COMPROBAR(c.orden(copia)->puntos[0].id != c.orden(primero)->puntos[0].id);
	COMPROBAR(c.casillaLibre() == 2);
	COMPROBAR(Culto::deJson(c.aJson()) == c);
	COMPROBAR(Culto().aJson().isEmpty());

	Proyecto p;
	p.ponerCulto(c.aJson());
	const QString ruta = carpeta + u"/culto.json"_s;
	COMPROBAR(Almacen::guardar(p, ruta).correcto);
	const ResultadoCarga carga = Almacen::cargar(ruta);
	COMPROBAR(carga.correcto && Culto::deJson(carga.proyecto.culto()) == c);
}

void probarLectura()
{
	COMPROBAR(uno(u"Himno 123"_s) == u"Himno 123"_s);
	COMPROBAR(uno(u"H. 45"_s) == u"Himno 45"_s);
	COMPROBAR(uno(u"HNO 12"_s) == u"Himno 12"_s);
	COMPROBAR(uno(u"#200"_s) == u"Himno 200"_s);
	COMPROBAR(uno(u"Himno N° 7"_s) == u"Himno 7"_s);
	COMPROBAR(uno(u"Himno nº 301"_s) == u"Himno 301"_s);
	// Lecturas torcidas: se corrigen y quedan marcadas.
	for (const auto &[leido, bien] : {std::pair{u"Himno l23"_s, u"Himno 123"_s}, std::pair{u"Himno 1O5"_s, u"Himno 105"_s},
									  std::pair{u"H1mno 2OO"_s, u"Himno 200"_s}, std::pair{u"Himn0 I4"_s, u"Himno 14"_s},
									  std::pair{u"Himno 1 2 3"_s, u"Himno 123"_s}}) {
		const QList<Propuesta> l = analizar(leido);
		COMPROBAR(l.size() == 1 && l[0].texto == bien && !l[0].duda.isEmpty());
	}
	COMPROBAR(analizar(u"Himno 33"_s).value(0).duda.isEmpty());
	// Un hermano no es un himno.
	COMPROBAR(analizar(u"Hno. Oli Sosa"_s).value(0).tipo == TipoPunto::Texto);
	COMPROBAR(analizar(u"Ofrenda: hno Iso"_s).value(0).tipo == TipoPunto::Texto);

	COMPROBAR(uno(u"Juan 3:16"_s) == u"Juan 3:16"_s);
	COMPROBAR(uno(u"Lectura bíblica: Salmos 23:1-4"_s) == u"Salmo 23:1-4"_s);
	COMPROBAR(uno(u"1 Corintios 13"_s) == u"1 Corintios 13"_s);
	COMPROBAR(uno(u"l Corintios 13:4-7"_s) == u"1 Corintios 13:4-7"_s);
	COMPROBAR(uno(u"I Pedro 2:9"_s) == u"1 Pedro 2:9"_s);
	COMPROBAR(uno(u"San Juan 14:l-3"_s) == u"Juan 14:1-3"_s);
	COMPROBAR(!analizar(u"San Juan 14:l-3"_s).value(0).duda.isEmpty());
	COMPROBAR(uno(u"Mateo 5:3 - 12"_s) == u"Mateo 5:3-12"_s);
	const QList<Propuesta> torcida = analizar(u"Romanps 8:28"_s);
	COMPROBAR(torcida.value(0).texto == u"Romanos 8:28"_s && !torcida.value(0).duda.isEmpty());
	COMPROBAR(analizar(u"Salmo 200:1"_s).value(0).duda.contains(u"capítulos"_s));
	// Nada de esto es una cita.
	for (const QString &no : {u"Reunión a las 10"_s, u"Sala 2"_s, u"Oración"_s, u"Tel. 123"_s})
		COMPROBAR(analizar(no).value(0).tipo == TipoPunto::Texto);
	// Dos cosas en una línea.
	COMPROBAR(uno(u"Himno 4 y Juan 1:1"_s) == u"Himno 4 | Juan 1:1"_s);

	// Líneas partidas.
	COMPROBAR(uno(u"Himno\n245"_s) == u"Himno 245"_s);
	COMPROBAR(uno(u"Lectura: Hebreos\n11:1-6"_s) == u"Hebreos 11:1-6"_s);
	COMPROBAR(uno(u"Génesis 1:\n3"_s) == u"Génesis 1:3"_s);

	// Fechas, encabezados y ruido no se agregan solos.
	const QList<Propuesta> culto = analizar(u"ORDEN DEL CULTO\nSábado 26 de diciembre\n..--//\n"
											"Oración ......... \nAnuncios"_s);
	COMPROBAR(textos(culto) == QStringList{u"Oración"_s, u"Anuncios"_s});
	COMPROBAR(textos(culto, true).size() == 4);

	// El título ayuda a ver un número mal leído.
	const TituloDeHimno titulo = [](int n) {
		return n == 10 ? u"Canto inventado del amanecer"_s : n == 16 ? u"Otra melodía de prueba"_s : QString();
	};
	COMPROBAR(analizar(u"Himno 10 Canto del amanecer"_s, titulo).value(0).duda.isEmpty());
	COMPROBAR(analizar(u"Himno 16 Canto del amanecer"_s, titulo).value(0).duda.contains(u"título"_s));
	COMPROBAR(analizar(u"Himno 900"_s, titulo).value(0).duda.contains(u"no está"_s));

	// Una tabla: cada fila es una parte, aunque venga en dos cajas.
	const auto linea = [](const char *t, double x, double y) {
		return LineaLeida{QString::fromUtf8(t), QRectF(x, y, 200, 30)};
	};
	const QList<Propuesta> tabla = analizarPrograma({linea("Himno", 0, 0), linea("Oración", 0, 50),
													 linea("Lectura", 0, 100), linea("12", 600, 2),
													 linea("Rosa Pino", 600, 52), linea("Juan 1:1", 600, 101)});
	COMPROBAR(textos(tabla) == QStringList{u"Himno 12"_s, u"Oración Rosa Pino"_s, u"Juan 1:1"_s});
	// Dos columnas: primero toda la izquierda.
	const QList<Propuesta> columnas = analizarPrograma(
		{linea("Himno 1", 0, 0), linea("Himno 2", 600, 0), linea("Oración", 0, 50), linea("Anuncios", 600, 50),
		 linea("Juan 3:16", 0, 100), linea("Himno 3", 600, 100)});
	COMPROBAR(textos(columnas) == QStringList{u"Himno 1"_s, u"Oración"_s, u"Juan 3:16"_s, u"Himno 2"_s,
											  u"Anuncios"_s, u"Himno 3"_s});

	// A mano.
	COMPROBAR(puntoDeTexto(u"25"_s).himno == 25 && puntoDeTexto(u"h 7"_s).himno == 7);
	COMPROBAR(puntoDeTexto(u"sal 23:1-4"_s).tipo == TipoPunto::Lectura);
	COMPROBAR(puntoDeTexto(u"Oración"_s).tipo == TipoPunto::Texto);
	COMPROBAR(puntoDeTexto(u"Job"_s).tipo == TipoPunto::Texto);
	COMPROBAR(citaDeCapitulo(u"Salmo 23"_s) && !citaDeCapitulo(u"Salmo 23:1"_s) && !citaDeCapitulo(u"Judas 3"_s));
}

struct Falsos : Mandos {
	QStringList hechos;
	QString aire = u"a"_s;
	bool ptzVisible = false;
	bool quieta = true;
	QString fallaEn;
	QString noVale;
	Falsos()
	{
		irAPosicion = [this](const QString &p) {
			hechos.append(u"ir:"_s + p);
			return fallaEn == u"ptz"_s ? u"sin respuesta"_s : QString();
		};
		camaraQuieta = [this] { return quieta; };
	}
	QString revisar(const Paso &p) override { return p.tipo == TipoPaso::Versiculo ? noVale : QString(); }
	QString hacer(const Paso &p) override
	{
		if (p.tipo == TipoPaso::Lanzar) {
			const QString que = p.rol == Rol::Ptz ? u"ptz"_s : u"general"_s;
			if (fallaEn == que)
				return u"no está"_s;
			hechos.append(que);
			ptzVisible = p.rol == Rol::Ptz;
			aire = que;
		} else {
			hechos.append(u"himno"_s);
			aire += u"+letra"_s;
		}
		return {};
	}
	QString alAire() override { return aire; }
	bool ptzAlAire() override { return ptzVisible; }
	QString taparPtz() override
	{
		hechos.append(u"tapar"_s);
		ptzVisible = false;
		aire = u"general"_s;
		return {};
	}
};

void probarCamara()
{
	Culto c;
	const Automatizacion himno = plantillaHimno();
	c.automatizaciones.append(himno);
	c.automatizaciones.append({QUuid::createUuid(), u"Sin cámara"_s, 0, {paso(TipoPaso::Himno)}});
	Automatizacion lanzar{QUuid::createUuid(), u"Lanzar PTZ"_s, 0, {paso(TipoPaso::Lanzar, Rol::Ptz)}};
	c.automatizaciones.append(lanzar);
	qint64 ahora = 0;
	const auto reloj = [&ahora] { return ahora; };
	QStringList fines;
	const auto correr = [&](Ejecutor &e, qint64 hasta) {
		for (; ahora < hasta; ahora += 100)
			e.pulso();
	};

	// Un tiempo de espera mayor que el tope de siempre no se corta.
	{
		Falsos m;
		m.quieta = false;
		m.topeCamara = [] { return qint64(125000); };
		Ejecutor e(m, reloj);
		ahora = 0;
		COMPROBAR(e.empezar(c, himno.id).isEmpty() && e.usaCamara());
		correr(e, 60000);
		COMPROBAR(e.corriendo());
		m.quieta = true;
		correr(e, 60200);
		COMPROBAR(!e.corriendo() && m.hechos.contains(u"ptz"_s));
	}
	// Si la cámara responde mal, falla con su motivo en vez de darse por llegada.
	{
		Falsos m;
		QString fallo;
		m.falloCamara = [&fallo] { return fallo; };
		Ejecutor e(m, reloj);
		fines.clear();
		e.alTerminar = [&fines](const QString &t) { fines.append(t); };
		ahora = 0;
		COMPROBAR(e.empezar(c, himno.id).isEmpty());
		fallo = u"la cámara dijo que no."_s;
		correr(e, 2000);
		COMPROBAR(!e.corriendo() && !m.hechos.contains(u"ptz"_s) && fines.value(0).contains(u"dijo que no"_s));
	}
	// Sin cámara configurada no empieza.
	{
		Falsos m;
		m.camaraAusente = [] { return u"sin configurar"_s; };
		Ejecutor e(m, reloj);
		COMPROBAR(e.empezar(c, himno.id).contains(u"sin configurar"_s) && m.hechos.isEmpty());
	}
	// La PTZ que viaja por otra razón tampoco se lanza.
	{
		Falsos m;
		m.quieta = false;
		Ejecutor e(m, reloj);
		ahora = 0;
		COMPROBAR(e.empezar(c, lanzar.id).isEmpty());
		correr(e, 1000);
		COMPROBAR(e.corriendo() && m.hechos.isEmpty());
		m.quieta = true;
		correr(e, 1200);
		COMPROBAR(!e.corriendo() && m.hechos == QStringList{u"ptz"_s});
	}
	// Un cambio que no es del operador no la detiene; que mueva la cámara, sí.
	{
		Falsos m;
		m.quieta = false;
		Ejecutor e(m, reloj);
		fines.clear();
		e.alTerminar = [&fines](const QString &t) { fines.append(t); };
		ahora = 0;
		COMPROBAR(e.empezar(c, himno.id).isEmpty());
		e.ajeno([&m] { m.aire = u"la general de la cámara"_s; });
		correr(e, 500);
		COMPROBAR(e.corriendo());
		e.interrumpir(u"moviste la cámara a mano."_s);
		COMPROBAR(!e.corriendo() && !e.usaCamara() && fines.value(0).contains(u"a mano"_s));
		const int hechos = int(m.hechos.size());
		m.quieta = true;
		correr(e, 1500);
		COMPROBAR(m.hechos.size() == hechos);
	}
}

void probarMotor()
{
	Culto c;
	const Automatizacion himno = plantillaHimno();
	c.automatizaciones.append(himno);
	qint64 ahora = 0;
	const auto reloj = [&ahora] { return ahora; };

	{
		Falsos m;
		m.quieta = false;
		Ejecutor e(m, reloj);
		QStringList fines;
		e.alTerminar = [&](const QString &motivo) { fines.append(motivo); };
		COMPROBAR(e.empezar(c, himno.id).isEmpty());
		COMPROBAR(e.corriendo() && e.paso() == 2 && m.hechos == QStringList{u"general"_s, u"ir:Músicos"_s});
		COMPROBAR(!e.empezar(c, himno.id).isEmpty());
		ahora += 3000;
		e.pulso();
		COMPROBAR(e.paso() == 2);
		m.quieta = true;
		e.pulso();
		COMPROBAR(!e.corriendo() && fines == QStringList{QString()});
		COMPROBAR(m.hechos == QStringList{u"general"_s, u"ir:Músicos"_s, u"ptz"_s, u"himno"_s});
	}
	// Recién enviada, la cámara aún dice que está quieta: no vale.
	{
		Falsos m;
		Ejecutor e(m, reloj);
		e.empezar(c, himno.id);
		COMPROBAR(e.corriendo() && e.paso() == 2);
		ahora += Ejecutor::arranqueCamaraMs;
		e.pulso();
		COMPROBAR(!e.corriendo() && m.hechos.size() == 4);
	}
	// Sin paso de espera, la PTZ tampoco se enseña moviéndose.
	{
		Falsos m;
		m.quieta = false;
		Automatizacion a{QUuid::createUuid(), u"Sin espera"_s, 0, {}};
		Paso p = paso(TipoPaso::Ptz);
		p.texto = u"Centro"_s;
		a.pasos = {p, paso(TipoPaso::Lanzar, Rol::Ptz)};
		Culto otro = c;
		otro.automatizaciones.append(a);
		Ejecutor e(m, reloj);
		e.empezar(otro, a.id);
		ahora += 2000;
		e.pulso();
		COMPROBAR(e.corriendo() && !m.hechos.contains(u"ptz"_s));
		m.quieta = true;
		e.pulso();
		COMPROBAR(!e.corriendo() && m.hechos.contains(u"ptz"_s));
	}
	// Con la PTZ al aire, antes de moverla se pone la general.
	{
		Falsos m;
		m.ptzVisible = true;
		Automatizacion a{QUuid::createUuid(), u"Mover"_s, 0, {paso(TipoPaso::Ptz)}};
		Culto otro = c;
		otro.automatizaciones.append(a);
		Ejecutor e(m, reloj);
		COMPROBAR(e.empezar(otro, a.id).isEmpty() && !e.corriendo());
		COMPROBAR(m.hechos.value(0) == u"tapar"_s && m.hechos.value(1).startsWith(u"ir:"_s));
	}
	// El operador cambia algo: se detiene y no se lo quita.
	{
		Falsos m;
		m.quieta = false;
		Ejecutor e(m, reloj);
		QString motivo;
		e.alTerminar = [&](const QString &t) { motivo = t; };
		e.empezar(c, himno.id);
		m.aire = u"video"_s;
		m.quieta = true;
		ahora += 2000;
		e.pulso();
		COMPROBAR(!e.corriendo() && motivo.contains(u"cambiaste"_s) && m.hechos.size() == 2 && m.aire == u"video"_s);
	}
	// Cancelar deja todo como está.
	{
		Falsos m;
		m.quieta = false;
		Ejecutor e(m, reloj);
		e.empezar(c, himno.id);
		e.cancelar();
		m.quieta = true;
		ahora += 2000;
		e.pulso();
		COMPROBAR(!e.corriendo() && m.hechos.size() == 2 && m.aire == u"general"_s);
	}
	// La cámara no llega: se detiene, con la general al aire, y lo explica.
	{
		Falsos m;
		m.quieta = false;
		Ejecutor e(m, reloj);
		QString motivo;
		e.alTerminar = [&](const QString &t) { motivo = t; };
		e.empezar(c, himno.id);
		ahora += Ejecutor::topeCamaraMs + 1;
		e.pulso();
		COMPROBAR(!e.corriendo() && motivo.contains(u"no llegó"_s) && motivo.contains(u"paso 3"_s));
		COMPROBAR(m.aire == u"general"_s && !m.hechos.contains(u"ptz"_s));
	}
	{
		Falsos m;
		m.fallaEn = u"ptz"_s;
		Ejecutor e(m, reloj);
		QString motivo;
		e.alTerminar = [&](const QString &t) { motivo = t; };
		e.empezar(c, himno.id);
		COMPROBAR(!e.corriendo() && motivo.contains(u"sin respuesta"_s) && m.aire == u"general"_s);
	}
	// Sin la cámara conectada o con algo que falta, no empieza ni toca nada.
	{
		Falsos m;
		m.irAPosicion = nullptr;
		m.camaraQuieta = nullptr;
		Ejecutor e(m, reloj);
		COMPROBAR(e.empezar(c, himno.id).contains(u"no está conectado"_s) && m.hechos.isEmpty());
		COMPROBAR(!noDisponible(m, paso(TipoPaso::Seguimiento)).isEmpty());
		COMPROBAR(noDisponible(m, paso(TipoPaso::Lanzar)).isEmpty());
		m.noVale = u"esa cita no está"_s;
		Automatizacion a{QUuid::createUuid(), u"V"_s, 0, {paso(TipoPaso::Lanzar), paso(TipoPaso::Versiculo)}};
		Culto otro = c;
		otro.automatizaciones.append(a);
		COMPROBAR(e.empezar(otro, a.id).contains(u"Paso 2"_s) && m.hechos.isEmpty());
	}
	// Esperar, y una automatización dentro de otra sin bucles.
	{
		Falsos m;
		Automatizacion dentro{QUuid::createUuid(), u"Dentro"_s, 0, {paso(TipoPaso::Lanzar, Rol::General)}};
		Automatizacion fuera{QUuid::createUuid(), u"Fuera"_s, 0, {paso(TipoPaso::Esperar)}};
		Paso llama = paso(TipoPaso::Automatizacion);
		llama.automatizacion = dentro.id;
		fuera.pasos.append(llama);
		Culto otro;
		otro.automatizaciones = {dentro, fuera};
		Ejecutor e(m, reloj);
		e.empezar(otro, fuera.id);
		ahora += 999;
		e.pulso();
		COMPROBAR(e.corriendo() && m.hechos.isEmpty() && e.total() == 2);
		ahora += 1;
		e.pulso();
		COMPROBAR(!e.corriendo() && m.hechos == QStringList{u"general"_s});
		Paso vuelve = paso(TipoPaso::Automatizacion);
		vuelve.automatizacion = fuera.id;
		otro.automatizaciones[0].pasos.append(vuelve);
		COMPROBAR(e.empezar(otro, fuera.id).contains(u"sí misma"_s));
	}
}

} // namespace

int main()
{
	QTemporaryDir temporal;
	probarGuardado(temporal.path());
	probarLectura();
	probarMotor();
	probarCamara();
	std::printf("%d comprobaciones, %d fallos\n", comprobaciones, fallos);
	return fallos ? 1 : 0;
}
