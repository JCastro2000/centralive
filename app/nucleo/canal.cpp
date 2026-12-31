#include "canal.h"

#include <QJsonArray>
#include <QTimeZone>
#include <QLocale>
#include <QUuid>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace Canal {

namespace {

// Dos transmisiones a menos de esto de la misma distancia a la hora: hay duda.
constexpr qint64 dudaS = 15 * 60;

QLocale espanol()
{
	return QLocale(QLocale::Spanish, QLocale::Chile);
}

} // namespace

Ajustes Ajustes::deFabrica()
{
	Ajustes a;
	const auto poner = [&a](const char *id, int dia, QTime hora) {
		Programa p;
		p.id = QString::fromLatin1(id);
		p.dia = dia;
		p.hora = hora;
		a.programas.append(p);
	};
	poner("sabado-manana", 6, {10, 0});
	poner("sabado-tarde", 6, {17, 0});
	poner("miercoles-tarde", 3, {19, 30});
	return a;
}

const Programa *Ajustes::programa(const QString &id) const
{
	for (const QList<Programa> *lista : {&programas, &especiales})
		for (const Programa &p : *lista)
			if (p.id == id)
				return &p;
	return nullptr;
}

QJsonObject Programa::aJson() const
{
	QJsonObject o{{u"id"_s, id},
				  {u"nombre"_s, nombre},
				  {u"dia"_s, dia},
				  {u"hora"_s, hora.toString(u"HH:mm"_s)},
				  {u"antes"_s, antesMin},
				  {u"despues"_s, despuesMin},
				  {u"miniatura"_s, miniatura},
				  {u"privacidad"_s, privacidad},
				  {u"descripcion"_s, descripcion}};
	if (especial) {
		o.insert(u"tituloEntero"_s, tituloEntero);
		o.insert(u"fecha"_s, fecha.toString(Qt::ISODate));
		o.insert(u"conHora"_s, conHora);
		o.insert(u"usado"_s, usado);
	}
	return o;
}

Programa Programa::deJson(const QJsonObject &x)
{
	Programa p;
	p.id = x.value(u"id"_s).toString();
	if (p.id.isEmpty())
		p.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	p.nombre = x.value(u"nombre"_s).toString();
	p.dia = std::clamp(x.value(u"dia"_s).toInt(6), 1, 7);
	const QTime hora = QTime::fromString(x.value(u"hora"_s).toString(), u"HH:mm"_s);
	if (hora.isValid())
		p.hora = hora;
	p.antesMin = std::clamp(x.value(u"antes"_s).toInt(180), 0, 12 * 60);
	p.despuesMin = std::clamp(x.value(u"despues"_s).toInt(120), 0, 12 * 60);
	// Solo el nombre: nunca una ruta que salga de la carpeta.
	const QString miniatura = x.value(u"miniatura"_s).toString();
	if (!miniatura.contains(u'/') && !miniatura.contains(u'\\') && !miniatura.contains(u':'))
		p.miniatura = miniatura;
	const QString privacidad = x.value(u"privacidad"_s).toString();
	if (privacidad == u"unlisted" || privacidad == u"private")
		p.privacidad = privacidad;
	p.descripcion = x.value(u"descripcion"_s).toString();
	p.tituloEntero = x.value(u"tituloEntero"_s).toString();
	p.fecha = QDate::fromString(x.value(u"fecha"_s).toString(), Qt::ISODate);
	p.conHora = x.value(u"conHora"_s).toBool();
	p.usado = x.value(u"usado"_s).toBool();
	return p;
}

QJsonObject Ajustes::aJson() const
{
	const auto como = [](const QList<Programa> &programas) {
		QJsonArray lista;
		for (const Programa &p : programas)
			lista.append(p.aJson());
		return lista;
	};
	return {{u"programas"_s, como(programas)}, {u"especiales"_s, como(especiales)},
			{u"formato"_s, formato},           {u"fecha"_s, fecha},
			{u"preparar"_s, preparar},         {u"alTransmitir"_s, alTransmitir},
			{u"paraNinos"_s, paraNinos},       {u"mostrar"_s, mostrar}};
}

Ajustes Ajustes::deJson(const QJsonObject &o)
{
	Ajustes a = deFabrica();
	if (o.value(u"programas"_s).isArray()) {
		a.programas.clear();
		for (const QJsonValue &v : o.value(u"programas"_s).toArray())
			a.programas.append(Programa::deJson(v.toObject()));
	}
	for (const QJsonValue &v : o.value(u"especiales"_s).toArray()) {
		Programa p = Programa::deJson(v.toObject());
		p.especial = true;
		a.especiales.append(p);
	}
	a.formato = o.value(u"formato"_s).toString(a.formato);
	a.fecha = o.value(u"fecha"_s).toString(a.fecha);
	a.preparar = o.value(u"preparar"_s).toBool(false);
	a.alTransmitir = o.value(u"alTransmitir"_s).toBool(true);
	a.paraNinos = o.value(u"paraNinos"_s).toBool(false);
	a.mostrar = o.value(u"mostrar"_s).toString(a.mostrar);
	return a;
}

QString nombreDelDia(int dia)
{
	QString n = espanol().dayName(dia);
	if (!n.isEmpty())
		n[0] = n.at(0).toUpper();
	return n;
}

QString etiqueta(const Programa &p)
{
	const QString parte = p.hora.hour() < 12 ? u"en la mañana"_s
						  : p.hora.hour() < 19 ? u"en la tarde"_s
											   : u"en la noche"_s;
	// Las 19:30 de un miércoles siguen siendo «la tarde».
	return nombreDelDia(p.dia) + u' ' + (p.hora.hour() == 19 ? u"en la tarde"_s : parte);
}

QList<FormatoFecha> formatosDeFecha()
{
	QList<FormatoFecha> lista;
	const QDate ejemplo(2027, 1, 2);
	for (const char16_t *f : {u"dd-MM-yyyy", u"dd/MM/yyyy", u"d 'de' MMMM 'de' yyyy", u"dddd d 'de' MMMM",
							  u"dddd d 'de' MMMM 'de' yyyy", u"yyyy-MM-dd"}) {
		const QString id = QString::fromUtf16(f);
		lista.append({id, escribirFecha(ejemplo, id)});
	}
	return lista;
}

QString escribirFecha(const QDate &fecha, const QString &formato)
{
	return espanol().toString(fecha, formato);
}

QString titulo(const QString &formato, const QString &programa, const QDate &fecha, const QString &formatoFecha)
{
	QString t = formato;
	// La fecha primero: el nombre podría traer «{fecha}» escrito.
	t.replace(u"{fecha}"_s, escribirFecha(fecha, formatoFecha));
	t.replace(u"{programa}"_s, programa.trimmed());
	return t.simplified();
}

QString tituloDe(const Ajustes &a, const Programa &p, const QDate &fecha)
{
	return p.tituloEntero.trimmed().isEmpty() ? titulo(a.formato, p.nombre, fecha, a.fecha)
											  : p.tituloEntero.simplified();
}

QString revisarTitulo(const QString &t)
{
	if (t.trimmed().isEmpty())
		return u"El título está vacío."_s;
	if (t.contains(u'<') || t.contains(u'>'))
		return u"YouTube no admite los signos < ni > en un título."_s;
	const qsizetype largo = t.toUcs4().size();
	if (largo > 100)
		return u"El título tiene %1 caracteres y YouTube admite 100."_s.arg(largo);
	return {};
}

Ocurrencia ocurrencia(const Programa &p, const QDate &fecha, const QDateTime &zona)
{
	Ocurrencia o;
	o.programa = p.id;
	o.fecha = fecha;
	o.inicio = QDateTime(fecha, p.hora, zona.timeRepresentation());
	// La hora que se salta al adelantar el reloj.
	if (!o.inicio.isValid())
		o.inicio = QDateTime(fecha, p.hora.addSecs(3600), zona.timeRepresentation());
	// Las ventanas son tiempo de verdad, aunque en medio cambie el reloj.
	o.desde = o.inicio.addSecs(-60LL * p.antesMin);
	o.hasta = o.inicio.addSecs(60LL * p.despuesMin);
	return o;
}

QList<Ocurrencia> cercanas(const Ajustes &a, const QDateTime &ahora)
{
	QList<Ocurrencia> lista;
	for (const Programa &p : a.programas) {
		if (!p.completo())
			continue;
		for (int d = -1; d <= 1; ++d) {
			const QDate fecha = ahora.date().addDays(d);
			if (fecha.dayOfWeek() == p.dia)
				lista.append(ocurrencia(p, fecha, ahora));
		}
	}
	return lista;
}

std::optional<Ocurrencia> especialDeHoy(const Ajustes &a, const QDateTime &ahora)
{
	for (const Programa &p : a.especiales) {
		if (p.usado || !p.completo() || !p.fecha.isValid())
			continue;
		if (p.conHora) {
			const Ocurrencia o = ocurrencia(p, p.fecha, ahora);
			if (o.contiene(ahora))
				return o;
		} else if (p.fecha == ahora.date()) {
			// Sin hora, todo el día; y como no se sabe cuál es, ante dos se pregunta.
			Ocurrencia o = ocurrencia(p, p.fecha, ahora);
			o.inicio = QDateTime(p.fecha, QTime(0, 0), ahora.timeRepresentation());
			o.desde = o.inicio;
			o.hasta = QDateTime(p.fecha, QTime(23, 59, 59), ahora.timeRepresentation());
			o.fueraDeHorario = true;
			return o;
		}
	}
	return std::nullopt;
}

std::optional<Ocurrencia> enHorario(const Ajustes &a, const QDateTime &ahora)
{
	std::optional<Ocurrencia> mejor;
	for (const Ocurrencia &o : cercanas(a, ahora)) {
		if (!o.contiene(ahora))
			continue;
		if (!mejor || std::abs(ahora.secsTo(o.inicio)) < std::abs(ahora.secsTo(mejor->inicio)))
			mejor = o;
	}
	return mejor;
}

bool hoyToca(const Ajustes &a, const QDateTime &ahora)
{
	return std::ranges::any_of(a.programas, [&](const Programa &p) {
			   return p.completo() && p.dia == ahora.date().dayOfWeek();
		   }) ||
		   std::ranges::any_of(a.especiales, [&](const Programa &p) {
			   return !p.usado && p.completo() && p.fecha == ahora.date();
		   });
}

std::optional<Ocurrencia> siguiente(const Ajustes &a, const QDateTime &ahora)
{
	std::optional<Ocurrencia> mejor;
	for (const Programa &p : a.programas) {
		if (!p.completo())
			continue;
		for (int d = 0; d <= 7; ++d) {
			const QDate fecha = ahora.date().addDays(d);
			if (fecha.dayOfWeek() != p.dia)
				continue;
			const Ocurrencia o = ocurrencia(p, fecha, ahora);
			if (o.desde > ahora && (!mejor || o.desde < mejor->desde))
				mejor = o;
		}
	}
	return mejor;
}

Transmision Transmision::deJson(const QJsonObject &r)
{
	const QJsonObject s = r.value(u"snippet"_s).toObject();
	const QJsonObject e = r.value(u"status"_s).toObject();
	const auto fecha = [](const QJsonValue &v) { return QDateTime::fromString(v.toString(), Qt::ISODate); };
	Transmision t;
	t.id = r.value(u"id"_s).toString();
	t.titulo = s.value(u"title"_s).toString();
	t.descripcion = s.value(u"description"_s).toString();
	t.categoria = s.value(u"categoryId"_s).toString();
	t.inicio = fecha(s.value(u"scheduledStartTime"_s));
	t.fin = fecha(s.value(u"scheduledEndTime"_s));
	t.empezo = fecha(s.value(u"actualStartTime"_s));
	t.privacidad = e.value(u"privacyStatus"_s).toString();
	t.estado = e.value(u"lifeCycleStatus"_s).toString();
	t.flujo = r.value(u"contentDetails"_s).toObject().value(u"boundStreamId"_s).toString();
	return t;
}

Eleccion elegirTransmision(const QList<Transmision> &proximas, const QString &flujo, const Ocurrencia &oc,
						   const QList<Ocurrencia> &otras, const QDateTime &ahora)
{
	Eleccion e;
	if (flujo.isEmpty())
		return e;
	for (const Transmision &t : proximas) {
		if (t.flujo != flujo || !t.proxima() || !t.inicio.isValid())
			continue;
		const bool dentro = oc.fueraDeHorario ? t.inicio.toTimeZone(oc.inicio.timeZone()).date() == oc.fecha
											  : oc.contiene(t.inicio);
		if (!dentro)
			continue;
		const qint64 suya = std::abs(t.inicio.secsTo(oc.inicio));
		// La que está más cerca de la hora de otro programa es de ese (un especial, no).
		const bool deOtro = !oc.fueraDeHorario && std::ranges::any_of(otras, [&](const Ocurrencia &o) {
			return o.clave() != oc.clave() && std::abs(t.inicio.secsTo(o.inicio)) < suya;
		});
		if (!deOtro)
			e.candidatas.append(t);
	}
	std::ranges::stable_sort(e.candidatas, {}, [&](const Transmision &t) { return std::abs(t.inicio.secsTo(oc.inicio)); });
	if (e.candidatas.isEmpty()) {
		for (const Transmision &t : proximas)
			if (t.flujo == flujo && t.proxima() && (t.sinHora() || (ahora.isValid() && t.inicio < ahora)))
				e.sueltas.append(t);
		// La más reciente, primero.
		std::ranges::stable_sort(e.sueltas, [](const Transmision &a, const Transmision &b) { return a.inicio > b.inicio; });
		return e;
	}
	// Fuera de horario no hay hora con la que comparar: con dos, se pregunta.
	const bool duda = e.candidatas.size() > 1 &&
					  (oc.fueraDeHorario || std::abs(e.candidatas.at(1).inicio.secsTo(oc.inicio)) -
													std::abs(e.candidatas.at(0).inicio.secsTo(oc.inicio)) <
												dudaS);
	e.tipo = duda ? Eleccion::Tipo::Dudosa : Eleccion::Tipo::Una;
	if (!duda)
		e.candidatas.resize(1);
	return e;
}

QJsonObject Recuerdo::aJson() const
{
	const auto fecha = [](const QDateTime &d) { return d.isValid() ? d.toUTC().toString(Qt::ISODate) : QString(); };
	return {{u"transmision"_s, transmision},
			{u"elegida"_s, elegida},
			{u"tituloManual"_s, tituloManual},
			{u"miniaturaManual"_s, miniaturaManual},
			{u"tituloAntes"_s, tituloAntes},
			{u"tituloEnviado"_s, tituloEnviado},
			{u"tituloPuesto"_s, tituloPuesto},
			{u"respetarTitulo"_s, respetarTitulo},
			{u"tituloRestaurado"_s, tituloRestaurado},
			{u"escrito"_s, escrito},
			{u"tituloOriginal"_s, tituloOriginal},
			{u"miniaturaPuesta"_s, miniaturaPuesta},
			{u"horaTitulo"_s, fecha(horaTitulo)},
			{u"horaMiniatura"_s, fecha(horaMiniatura)},
			{u"creandoTitulo"_s, creandoTitulo},
			{u"creandoInicio"_s, fecha(creandoInicio)},
			{u"creada"_s, creada}};
}

Recuerdo Recuerdo::deJson(const QJsonObject &o)
{
	const auto texto = [&o](const char *n) { return o.value(QLatin1StringView(n)).toString(); };
	const auto fecha = [&](const char *n) { return QDateTime::fromString(texto(n), Qt::ISODate).toLocalTime(); };
	Recuerdo r;
	r.transmision = texto("transmision");
	r.elegida = o.value(u"elegida"_s).toBool();
	r.tituloManual = texto("tituloManual");
	r.miniaturaManual = texto("miniaturaManual");
	r.tituloAntes = texto("tituloAntes");
	r.tituloEnviado = texto("tituloEnviado");
	r.tituloPuesto = texto("tituloPuesto");
	r.respetarTitulo = o.value(u"respetarTitulo"_s).toBool();
	r.tituloRestaurado = o.value(u"tituloRestaurado"_s).toBool();
	r.escrito = o.value(u"escrito"_s).toBool();
	r.tituloOriginal = texto("tituloOriginal");
	r.miniaturaPuesta = texto("miniaturaPuesta");
	r.horaTitulo = fecha("horaTitulo");
	r.horaMiniatura = fecha("horaMiniatura");
	r.creandoTitulo = texto("creandoTitulo");
	r.creandoInicio = fecha("creandoInicio");
	r.creada = o.value(u"creada"_s).toBool();
	return r;
}

Accion queHacerConElTitulo(const Recuerdo &r, const QString &actual, const QString &deseado)
{
	if (actual == deseado)
		return Accion::YaEsta;
	if (r.respetarTitulo)
		return Accion::Respetar;
	// Ya se había puesto y ahora dice otra cosa: la cambió alguien.
	if (!r.tituloPuesto.isEmpty())
		return actual == r.tituloPuesto ? Accion::Escribir : Accion::Respetar;
	// Se envió sin llegar a confirmarlo.
	if (!r.tituloEnviado.isEmpty() && actual != r.tituloEnviado && actual != r.tituloAntes)
		return Accion::Respetar;
	return Accion::Escribir;
}

} // namespace Canal
