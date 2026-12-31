#include "almacen.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QSet>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>
#include <limits>
#include <optional>

using namespace Qt::StringLiterals;

namespace {

// El orden coincide con el de las enumeraciones.
const QStringList tipos{u"camara"_s,          u"video"_s,  u"imagen"_s,       u"texto"_s,
						u"himnos"_s,          u"composicion"_s, u"fotos"_s,    u"lista"_s,
						u"audio"_s,           u"color"_s,  u"pantalla"_s,     u"ventana"_s,
						u"web"_s,             u"cuentaRegresiva"_s, u"reloj"_s, u"titulo"_s,
						u"presentacion"_s,    u"camaraRed"_s, u"entradaAudio"_s};
const QStringList finales{u"ultimoCuadro"_s, u"volverAnterior"_s, u"irAEntrada"_s, u"negro"_s};

QString comoTexto(const QUuid &id)
{
	return id.toString(QUuid::WithoutBraces);
}

void escribirRelativa(QJsonObject &objeto, const QString &clave, const QString &ruta,
					  const Proyecto &proyecto, const QDir &carpeta)
{
	if (!QDir::isAbsolutePath(ruta))
		return;
	// Si el archivo no aparece, manda la que ya traía.
	QString relativa = QFileInfo::exists(ruta) ? QString() : proyecto.relativaRecordada(ruta);
	if (relativa.isEmpty())
		relativa = carpeta.relativeFilePath(ruta);
	// En otra unidad no hay ruta relativa posible.
	if (QDir::isRelativePath(relativa))
		objeto[clave] = relativa;
}

void escribirContenido(QJsonObject &objeto, const Contenido &contenido, const Proyecto &proyecto,
					   const QDir &carpeta)
{
	objeto[u"tipo"_s] = tipos[static_cast<int>(contenido.tipo)];
	objeto[u"dato"_s] = contenido.dato;
	if (esArchivo(contenido.tipo))
		escribirRelativa(objeto, u"datoRelativo"_s, contenido.dato, proyecto, carpeta);
	QJsonArray elementos;
	for (const Elemento &elemento : contenido.elementos) {
		QJsonObject uno{{u"ruta"_s, elemento.ruta}, {u"activo"_s, elemento.activo}};
		escribirRelativa(uno, u"rutaRelativa"_s, elemento.ruta, proyecto, carpeta);
		elementos.append(uno);
	}
	objeto[u"elementos"_s] = elementos;
	objeto[u"audio"_s] = contenido.audio;
	objeto[u"volumen"_s] = contenido.volumen;
	// Los de siempre no se escriben: así los proyectos anteriores no cambian.
	if (contenido.recorrido != Recorrido::Transmision)
		objeto[u"recorrido"_s] = contenido.recorrido == Recorrido::Mesa ? u"mesa"_s : u"ambos"_s;
	if (contenido.mono)
		objeto[u"mono"_s] = true;
	if (contenido.balance != 0.5)
		objeto[u"balance"_s] = contenido.balance;
	objeto[u"retrasoAudioMs"_s] = contenido.retrasoAudioMs;
	objeto[u"inicioMs"_s] = contenido.inicioMs;
	objeto[u"finMs"_s] = contenido.finMs;
	objeto[u"repetir"_s] = contenido.repetir;
	QJsonArray filtros;
	for (const Filtro &filtro : contenido.filtros)
		filtros.append(QJsonObject{{u"id"_s, comoTexto(filtro.id)},
								   {u"nombre"_s, filtro.nombre},
								   {u"tipo"_s, filtro.tipo},
								   {u"activo"_s, filtro.activo},
								   {u"ajustes"_s, filtro.ajustes}});
	objeto[u"ajustes"_s] = contenido.ajustes;
	objeto[u"filtros"_s] = filtros;

	// Máscaras, tablas de color y cualquier otro archivo dentro de los ajustes.
	QJsonArray rutas;
	QSet<QString> vistas;
	const auto anotar = [&](const QString &texto) {
		if (QDir::isAbsolutePath(texto) && !vistas.contains(texto) &&
			(QFileInfo(texto).isFile() || !proyecto.relativaRecordada(texto).isEmpty())) {
			vistas.insert(texto);
			QJsonObject uno{{u"ruta"_s, texto}};
			escribirRelativa(uno, u"relativa"_s, texto, proyecto, carpeta);
			rutas.append(uno);
		}
		return texto;
	};
	cambiandoTextos(contenido.ajustes, anotar);
	for (const Filtro &filtro : contenido.filtros)
		cambiandoTextos(filtro.ajustes, anotar);
	if (!rutas.isEmpty())
		objeto[u"rutasDeAjustes"_s] = rutas;
}

QByteArray serializar(const Proyecto &proyecto, const QDir &carpeta)
{
	QJsonArray entradas;
	for (const Entrada &entrada : proyecto.entradas()) {
		QJsonArray piezas;
		for (const Pieza &pieza : entrada.piezas) {
			const QMargins &r = pieza.recorte;
			QJsonObject objeto{{u"id"_s, comoTexto(pieza.id)},
							   {u"nombre"_s, pieza.nombre},
							   {u"x"_s, pieza.rectangulo.x()},
							   {u"y"_s, pieza.rectangulo.y()},
							   {u"ancho"_s, pieza.rectangulo.width()},
							   {u"alto"_s, pieza.rectangulo.height()},
							   {u"visible"_s, pieza.visible},
							   {u"recorte"_s, QJsonObject{{u"izquierda"_s, r.left()},
														  {u"arriba"_s, r.top()},
														  {u"derecha"_s, r.right()},
														  {u"abajo"_s, r.bottom()}}},
							   {u"giro"_s, pieza.giro},
							   {u"volteoHorizontal"_s, pieza.volteoHorizontal},
							   {u"volteoVertical"_s, pieza.volteoVertical},
							   {u"bloqueada"_s, pieza.bloqueada},
							   {u"estirar"_s, pieza.estirar}};
			escribirContenido(objeto, pieza.contenido, proyecto, carpeta);
			piezas.append(objeto);
		}
		// En el orden de las salidas, para que el archivo no cambie de un guardado a otro.
		QJsonArray destino;
		for (const Salida &salida : proyecto.salidas())
			if (entrada.destinoHabitual.contains(salida.id))
				destino.append(comoTexto(salida.id));
		const Reproduccion &r = entrada.reproduccion;
		QJsonObject objeto{{u"id"_s, comoTexto(entrada.id)},
						   {u"nombre"_s, entrada.nombre},
						   {u"destino"_s, destino},
						   {u"alTerminar"_s, finales[static_cast<int>(r.alTerminar)]},
						   {u"entradaSiguiente"_s,
							r.entradaSiguiente.isNull() ? QString() : comoTexto(r.entradaSiguiente)},
						   {u"empezarAlLanzar"_s, r.empezarAlLanzar},
						   {u"rebobinarAlSalir"_s, r.rebobinarAlSalir},
						   {u"piezas"_s, piezas}};
		escribirContenido(objeto, entrada.contenido, proyecto, carpeta);
		entradas.append(objeto);
	}
	QJsonArray salidas;
	for (const Salida &salida : proyecto.salidas())
		salidas.append(QJsonObject{{u"id"_s, comoTexto(salida.id)}, {u"nombre"_s, salida.nombre}});
	QJsonObject raiz{{u"version"_s, Almacen::version}, {u"salidas"_s, salidas}, {u"entradas"_s, entradas}};
	if (!proyecto.mesa().isNull())
		raiz[u"mesa"_s] = comoTexto(proyecto.mesa());
	if (!proyecto.ambiente().isNull())
		raiz[u"ambiente"_s] = comoTexto(proyecto.ambiente());
	if (!proyecto.camaraPtz().isNull())
		raiz[u"camaraPtz"_s] = comoTexto(proyecto.camaraPtz());
	if (!proyecto.camaraGeneral().isNull())
		raiz[u"camaraGeneral"_s] = comoTexto(proyecto.camaraGeneral());
	if (proyecto.volumenGeneral() != 1.0 || proyecto.generalSilenciado())
		raiz[u"general"_s] = QJsonObject{{u"volumen"_s, proyecto.volumenGeneral()},
										 {u"silenciado"_s, proyecto.generalSilenciado()}};
	if (!proyecto.culto().isEmpty())
		raiz[u"culto"_s] = proyecto.culto();
	return QJsonDocument(raiz).toJson();
}

std::optional<Filtro> leerFiltro(const QJsonObject &objeto)
{
	const QUuid id = QUuid::fromString(objeto[u"id"_s].toString());
	if (id.isNull() || !objeto[u"nombre"_s].isString() || !objeto[u"tipo"_s].isString() ||
		!objeto[u"activo"_s].isBool() || !objeto[u"ajustes"_s].isObject())
		return std::nullopt;

	return Filtro{id, objeto[u"nombre"_s].toString(), objeto[u"tipo"_s].toString(),
				  objeto[u"activo"_s].toBool(), objeto[u"ajustes"_s].toObject()};
}

std::optional<int> leerEntero(const QJsonValue &valor)
{
	// Con dos valores por defecto distintos se detecta lo que no es un entero.
	const qint64 numero = valor.toInteger(0);
	if (numero != valor.toInteger(1) || numero < std::numeric_limits<int>::min() ||
		numero > std::numeric_limits<int>::max())
		return std::nullopt;
	return static_cast<int>(numero);
}

// Si la ruta absoluta no existe se prueba la relativa; si tampoco, se recuerda.
QString recuperar(const QString &ruta, const QString &relativa, Proyecto &proyecto, const QDir &carpeta)
{
	if (relativa.isEmpty() || QFileInfo::exists(ruta))
		return ruta;
	const QString alternativa = QDir::cleanPath(carpeta.absoluteFilePath(relativa));
	if (QFileInfo::exists(alternativa))
		return alternativa;
	proyecto.recordarRelativa(ruta, relativa);
	return ruta;
}

std::optional<Contenido> leerContenido(const QJsonObject &objeto, Proyecto &proyecto, const QDir &carpeta)
{
	const int tipo = static_cast<int>(tipos.indexOf(objeto[u"tipo"_s].toString()));
	if (tipo < 0 || !objeto[u"dato"_s].isString() || !objeto[u"ajustes"_s].isObject() ||
		!objeto[u"filtros"_s].isArray() || !objeto[u"elementos"_s].isArray())
		return std::nullopt;

	Contenido contenido{static_cast<TipoContenido>(tipo), objeto[u"dato"_s].toString(),
						objeto[u"ajustes"_s].toObject(), {}};
	for (const QJsonValue &valor : objeto[u"filtros"_s].toArray()) {
		const auto filtro = leerFiltro(valor.toObject());
		if (!filtro)
			return std::nullopt;
		contenido.filtros.append(*filtro);
	}
	const auto retraso = leerEntero(objeto[u"retrasoAudioMs"_s]);
	const auto inicio = leerEntero(objeto[u"inicioMs"_s]);
	const auto fin = leerEntero(objeto[u"finMs"_s]);
	if (!retraso || !inicio || !fin || !objeto[u"audio"_s].isBool() ||
		!objeto[u"volumen"_s].isDouble() || !objeto[u"repetir"_s].isBool())
		return std::nullopt;
	// Los valores fuera de rango los rechaza agregar().
	contenido.audio = objeto[u"audio"_s].toBool();
	contenido.volumen = objeto[u"volumen"_s].toDouble();
	const QString recorrido = objeto[u"recorrido"_s].toString();
	contenido.recorrido = recorrido == u"mesa"_s    ? Recorrido::Mesa
						  : recorrido == u"ambos"_s ? Recorrido::Ambos
													: Recorrido::Transmision;
	contenido.mono = objeto[u"mono"_s].toBool();
	contenido.balance = std::clamp(objeto[u"balance"_s].toDouble(0.5), 0.0, 1.0);
	contenido.retrasoAudioMs = *retraso;
	contenido.inicioMs = *inicio;
	contenido.finMs = *fin;
	contenido.repetir = objeto[u"repetir"_s].toBool();
	if (esArchivo(contenido.tipo))
		contenido.dato =
			recuperar(contenido.dato, objeto[u"datoRelativo"_s].toString(), proyecto, carpeta);
	for (const QJsonValue &valor : objeto[u"elementos"_s].toArray()) {
		const QJsonObject uno = valor.toObject();
		if (!uno[u"ruta"_s].isString() || !uno[u"activo"_s].isBool())
			return std::nullopt;
		contenido.elementos.append({recuperar(uno[u"ruta"_s].toString(),
											  uno[u"rutaRelativa"_s].toString(), proyecto, carpeta),
									uno[u"activo"_s].toBool()});
	}
	QHash<QString, QString> movidas;
	for (const QJsonValue &valor : objeto[u"rutasDeAjustes"_s].toArray()) {
		const QString ruta = valor[u"ruta"_s].toString();
		movidas.insert(ruta, recuperar(ruta, valor[u"relativa"_s].toString(), proyecto, carpeta));
	}
	if (!movidas.isEmpty()) {
		const auto mover = [&movidas](const QString &texto) { return movidas.value(texto, texto); };
		contenido.ajustes = cambiandoTextos(contenido.ajustes, mover);
		for (Filtro &filtro : contenido.filtros)
			filtro.ajustes = cambiandoTextos(filtro.ajustes, mover);
	}
	return contenido;
}

std::optional<QMargins> leerRecorte(const QJsonObject &objeto)
{
	int lados[4];
	const QString claves[4]{u"izquierda"_s, u"arriba"_s, u"derecha"_s, u"abajo"_s};
	for (int i = 0; i < 4; ++i) {
		const auto lado = leerEntero(objeto[claves[i]]);
		if (!lado || *lado < 0)
			return std::nullopt;
		lados[i] = *lado;
	}
	return QMargins(lados[0], lados[1], lados[2], lados[3]);
}

std::optional<Pieza> leerPieza(const QJsonObject &objeto, Proyecto &proyecto, const QDir &carpeta)
{
	const auto contenido = leerContenido(objeto, proyecto, carpeta);
	const QUuid id = QUuid::fromString(objeto[u"id"_s].toString());
	const auto recorte = leerRecorte(objeto[u"recorte"_s].toObject());
	const auto x = leerEntero(objeto[u"x"_s]);
	const auto y = leerEntero(objeto[u"y"_s]);
	const auto ancho = leerEntero(objeto[u"ancho"_s]);
	const auto alto = leerEntero(objeto[u"alto"_s]);
	if (!contenido || !recorte || !x || !y || !ancho || !alto || id.isNull() || !objeto[u"nombre"_s].isString() ||
		!objeto[u"visible"_s].isBool())
		return std::nullopt;

	// Lo que no tenían los proyectos anteriores: puede faltar, pero no estar mal.
	const QJsonValue valorGiro = objeto[u"giro"_s];
	const auto giro = valorGiro.isUndefined() ? std::optional<int>(0) : leerEntero(valorGiro);
	if (!giro)
		return std::nullopt;
	Pieza pieza{id, objeto[u"nombre"_s].toString(), *contenido,
				QRect(*x, *y, *ancho, *alto),
				objeto[u"visible"_s].toBool(), *recorte};
	pieza.giro = *giro;
	const std::pair<QString, bool *> marcas[]{{u"volteoHorizontal"_s, &pieza.volteoHorizontal},
											  {u"volteoVertical"_s, &pieza.volteoVertical},
											  {u"bloqueada"_s, &pieza.bloqueada},
											  {u"estirar"_s, &pieza.estirar}};
	for (const auto &[clave, marca] : marcas) {
		const QJsonValue valor = objeto[clave];
		if (!valor.isUndefined() && !valor.isBool())
			return std::nullopt;
		*marca = valor.toBool();
	}
	return pieza;
}

std::optional<Reproduccion> leerReproduccion(const QJsonObject &objeto)
{
	const int alTerminar = static_cast<int>(finales.indexOf(objeto[u"alTerminar"_s].toString()));
	const QString siguiente = objeto[u"entradaSiguiente"_s].toString();
	const QUuid id = QUuid::fromString(siguiente);
	if (alTerminar < 0 || !objeto[u"entradaSiguiente"_s].isString() ||
		(!siguiente.isEmpty() && id.isNull()) || !objeto[u"empezarAlLanzar"_s].isBool() ||
		!objeto[u"rebobinarAlSalir"_s].isBool())
		return std::nullopt;

	return Reproduccion{static_cast<AlTerminar>(alTerminar), id,
						objeto[u"empezarAlLanzar"_s].toBool(),
						objeto[u"rebobinarAlSalir"_s].toBool()};
}

std::optional<Entrada> leerEntrada(const QJsonObject &objeto, Proyecto &proyecto, const QDir &carpeta)
{
	const auto contenido = leerContenido(objeto, proyecto, carpeta);
	const auto reproduccion = leerReproduccion(objeto);
	const QUuid id = QUuid::fromString(objeto[u"id"_s].toString());
	if (!contenido || !reproduccion || id.isNull() || !objeto[u"destino"_s].isArray() ||
		!objeto[u"nombre"_s].isString() || !objeto[u"piezas"_s].isArray())
		return std::nullopt;

	// Las salidas que no existen y el destino vacío los rechaza agregar().
	Destinos destino;
	for (const QJsonValue &valor : objeto[u"destino"_s].toArray())
		destino.insert(QUuid::fromString(valor.toString()));

	Entrada entrada{id,
					objeto[u"nombre"_s].toString(),
					*contenido,
					destino,
					*reproduccion,
					{}};
	for (const QJsonValue &valor : objeto[u"piezas"_s].toArray()) {
		const auto pieza = leerPieza(valor.toObject(), proyecto, carpeta);
		if (!pieza)
			return std::nullopt;
		entrada.piezas.append(*pieza);
	}
	return entrada;
}

// YouTube y Sala van primero; detrás, las extras.
bool leerSalidas(const QJsonArray &salidas, Proyecto &proyecto)
{
	const qsizetype fijas = proyecto.salidas().size();
	if (salidas.size() < fijas)
		return false;
	for (qsizetype i = 0; i < salidas.size(); ++i) {
		const QJsonObject objeto = salidas[i].toObject();
		const QUuid id = QUuid::fromString(objeto[u"id"_s].toString());
		if (id.isNull() || !objeto[u"nombre"_s].isString())
			return false;
		if (i < fijas) {
			if (id != proyecto.salidas()[i].id)
				return false;
		} else if (proyecto.agregarSalida(objeto[u"nombre"_s].toString(), id).isNull()) {
			return false;
		}
	}
	return true;
}

struct Lectura {
	enum Estado { Valida, Danada, MasNueva } estado = Danada;
	Proyecto proyecto;
};

// «carpeta» es la del proyecto, también al leer una copia: las rutas relativas parten de ella.
Lectura interpretar(const QByteArray &datos, const QDir &carpeta)
{
	if (datos.contains('\0'))
		return {};
	const QJsonObject raiz = QJsonDocument::fromJson(datos).object();
	const double version = raiz[u"version"_s].toDouble();
	if (version > Almacen::version)
		return {Lectura::MasNueva, {}};
	if (version != Almacen::version || !raiz[u"entradas"_s].isArray())
		return {};

	Lectura lectura;
	if (!leerSalidas(raiz[u"salidas"_s].toArray(), lectura.proyecto))
		return {};
	for (const QJsonValue &valor : raiz[u"entradas"_s].toArray()) {
		const auto entrada = leerEntrada(valor.toObject(), lectura.proyecto, carpeta);
		// agregar() rechaza ids repetidos, destinos no válidos y composiciones anidadas.
		if (!entrada || lectura.proyecto.agregar(*entrada).isNull())
			return {};
	}
	lectura.proyecto.ponerMesa(QUuid::fromString(raiz[u"mesa"_s].toString()));
	lectura.proyecto.ponerAmbiente(QUuid::fromString(raiz[u"ambiente"_s].toString()));
	lectura.proyecto.ponerCamaraPtz(QUuid::fromString(raiz[u"camaraPtz"_s].toString()));
	lectura.proyecto.ponerCamaraGeneral(QUuid::fromString(raiz[u"camaraGeneral"_s].toString()));
	const QJsonObject general = raiz[u"general"_s].toObject();
	lectura.proyecto.ponerGeneral(std::clamp(general[u"volumen"_s].toDouble(1.0), 0.0, 1.0),
								  general[u"silenciado"_s].toBool());
	lectura.proyecto.ponerCulto(raiz[u"culto"_s].toObject());
	lectura.estado = Lectura::Valida;
	return lectura;
}

std::optional<QByteArray> leerArchivo(const QString &ruta)
{
	QFile archivo(ruta);
	if (!archivo.open(QIODevice::ReadOnly))
		return std::nullopt;
	return archivo.readAll();
}

bool escribirArchivo(const QString &ruta, const QByteArray &datos)
{
	QSaveFile archivo(ruta);
	return archivo.open(QIODevice::WriteOnly) && archivo.write(datos) == datos.size() &&
		   archivo.commit();
}

// Copias de un proyecto, de la más antigua a la más reciente. El orden lo da un número
// correlativo y no la fecha, para que un cambio de hora del PC no borre las nuevas.
QMap<qulonglong, QString> listarCopias(const QFileInfo &proyecto)
{
	const QDir carpeta(proyecto.absoluteDir().filePath(u"copias"_s));
	const QRegularExpression patron(u"^%1\\.(\\d+)\\.\\d{8}-\\d{6}\\.json$"_s.arg(
										QRegularExpression::escape(proyecto.fileName())),
									QRegularExpression::CaseInsensitiveOption);
	QMap<qulonglong, QString> copias;
	for (const QString &nombre : carpeta.entryList(QDir::Files)) {
		const auto coincidencia = patron.match(nombre);
		if (coincidencia.hasMatch())
			copias.insert(coincidencia.captured(1).toULongLong(), carpeta.filePath(nombre));
	}
	return copias;
}

bool copiarAnterior(const QFileInfo &proyecto, const QByteArray &datos)
{
	const QDir carpeta = proyecto.absoluteDir();
	if (!carpeta.mkpath(u"copias"_s))
		return false;

	QMap<qulonglong, QString> copias = listarCopias(proyecto);
	const qulonglong numero = copias.isEmpty() ? 1 : copias.lastKey() + 1;
	const QString ruta = carpeta.filePath(
		u"copias/%1.%2.%3.json"_s.arg(proyecto.fileName())
			.arg(numero, 6, 10, QLatin1Char('0'))
			.arg(QDateTime::currentDateTime().toString(u"yyyyMMdd-HHmmss"_s)));
	if (!escribirArchivo(ruta, datos))
		return false;

	copias.insert(numero, ruta);
	while (copias.size() > Almacen::copiasConservadas) {
		QFile::remove(copias.first());
		copias.erase(copias.begin());
	}
	return true;
}

} // namespace

ResultadoGuardado Almacen::guardar(const Proyecto &proyecto, const QString &ruta)
{
	const QFileInfo destino(ruta);
	const QDir carpeta = destino.absoluteDir();
	if (!carpeta.mkpath(u"."_s))
		return {false, u"No se pudo crear la carpeta del proyecto."_s};

	if (destino.exists()) {
		const auto anterior = leerArchivo(ruta);
		if (!anterior)
			return {false, u"No se pudo leer el archivo anterior; no se ha modificado."_s};
		const Lectura lectura = interpretar(*anterior, carpeta);
		if (lectura.estado == Lectura::MasNueva)
			return {false, u"El archivo es de una versión más nueva del programa; no se ha modificado."_s};
		// Un archivo dañado no se copia: expulsaría copias buenas.
		if (lectura.estado == Lectura::Valida && !copiarAnterior(destino, *anterior))
			return {false, u"No se pudo hacer la copia del archivo anterior; no se ha modificado."_s};
	}

	if (!escribirArchivo(ruta, serializar(proyecto, carpeta)))
		return {false, u"No se pudo escribir el proyecto."_s};
	return {true, {}};
}

ResultadoCarga Almacen::cargar(const QString &ruta)
{
	const QFileInfo origen(ruta);
	const QDir carpeta = origen.absoluteDir();
	ResultadoCarga resultado;

	if (origen.exists()) {
		const auto datos = leerArchivo(ruta);
		if (!datos) {
			resultado.motivo = u"No se pudo abrir el proyecto."_s;
			return resultado;
		}
		Lectura lectura = interpretar(*datos, carpeta);
		if (lectura.estado == Lectura::MasNueva) {
			resultado.motivo = u"El proyecto es de una versión más nueva del programa."_s;
			return resultado;
		}
		if (lectura.estado == Lectura::Valida) {
			resultado.correcto = true;
			resultado.proyecto = lectura.proyecto;
			return resultado;
		}
	}

	const QStringList copias = listarCopias(origen).values();
	for (auto copia = copias.crbegin(); copia != copias.crend(); ++copia) {
		const auto datos = leerArchivo(*copia);
		if (!datos)
			continue;
		Lectura lectura = interpretar(*datos, carpeta);
		if (lectura.estado != Lectura::Valida)
			continue;
		resultado.correcto = true;
		resultado.proyecto = lectura.proyecto;
		resultado.copiaUsada = *copia;
		resultado.motivo = u"El proyecto %1. Se ha cargado la copia anterior más reciente."_s.arg(
			origen.exists() ? u"está dañado"_s : u"no está"_s);
		return resultado;
	}

	resultado.motivo = origen.exists() ? u"El proyecto está dañado y no hay ninguna copia válida."_s
									   : u"El proyecto no existe."_s;
	return resultado;
}

namespace {

bool copiarPorPartes(const QString &origen, const QString &destino, const std::function<bool()> &seguir,
					 bool *cancelado)
{
	QFile de(origen), a(destino);
	if (!de.open(QIODevice::ReadOnly) || !a.open(QIODevice::WriteOnly | QIODevice::NewOnly))
		return false;
	QByteArray parte(1 << 20, Qt::Uninitialized);
	for (;;) {
		if (seguir && !seguir()) {
			*cancelado = true;
			return false;
		}
		const qint64 leidos = de.read(parte.data(), parte.size());
		if (leidos < 0 || a.write(parte.constData(), leidos) != leidos)
			return false;
		if (!leidos)
			return a.flush();
	}
}

} // namespace

Almacen::ResultadoLlevar Almacen::llevar(const Proyecto &proyecto, const QString &destino, const QString &nombre,
										 qint64 libre, const std::function<bool()> &seguir)
{
	ResultadoLlevar r;
	// Los archivos que usa, cada uno una vez.
	QStringList rutas;
	const auto usar = [&rutas, &r](const QString &ruta) {
		if (ruta.isEmpty() || rutas.contains(ruta) || r.faltan.contains(ruta))
			return;
		if (!QFileInfo(ruta).isFile())
			r.faltan.append(ruta);
		else
			rutas.append(ruta);
	};
	const auto enAjustes = [&usar](const QString &texto) {
		// Un archivo, o una ruta con extensión que ya no está.
		if (QDir::isAbsolutePath(texto) && !QFileInfo(texto).isDir() &&
			(QFileInfo(texto).isFile() || !QFileInfo(texto).suffix().isEmpty()))
			usar(texto);
		return texto;
	};
	const auto deContenido = [&](const Contenido &c) {
		cambiandoTextos(c.ajustes, enAjustes);
		for (const Filtro &f : c.filtros)
			cambiandoTextos(f.ajustes, enAjustes);
		if (esArchivo(c.tipo))
			usar(c.dato);
		for (const Elemento &e : c.elementos)
			usar(e.ruta);
	};
	for (const Entrada &e : proyecto.entradas()) {
		deContenido(e.contenido);
		for (const Pieza &p : e.piezas)
			deContenido(p.contenido);
	}
	for (const QString &ruta : rutas)
		r.bytes += QFileInfo(ruta).size();
	// Un margen para el proyecto y para no llenar la unidad.
	if (r.bytes + 10 * 1024 * 1024 > libre) {
		r.motivo = u"No hay espacio: hacen falta %1 MB y quedan %2 MB."_s.arg(r.bytes / 1048576 + 10).arg(libre / 1048576);
		return r;
	}
	if (!QFileInfo(destino).isDir()) {
		r.motivo = u"La carpeta elegida no existe."_s;
		return r;
	}
	QString limpio = nombre;
	for (const QChar c : u"<>:\"/\\|?*"_s)
		limpio.replace(c, u'_');
	limpio = limpio.trimmed().isEmpty() ? u"Proyecto"_s : limpio.trimmed();
	QString carpeta = QDir(destino).filePath(limpio);
	for (int n = 2; QFileInfo::exists(carpeta); ++n)
		carpeta = QDir(destino).filePath(u"%1 (%2)"_s.arg(limpio).arg(n));
	const QDir nueva(carpeta);
	if (!nueva.mkpath(u"medios"_s)) {
		r.motivo = u"No se pudo crear la carpeta."_s;
		return r;
	}

	QHash<QString, QString> copiadas;
	QSet<QString> nombres;
	for (const QString &ruta : rutas) {
		const QFileInfo info(ruta);
		QString archivo = info.fileName();
		for (int n = 2; nombres.contains(archivo.toCaseFolded()); ++n)
			archivo = u"%1 (%2)%3"_s.arg(info.completeBaseName())
						  .arg(n)
						  .arg(info.suffix().isEmpty() ? QString() : u'.' + info.suffix());
		nombres.insert(archivo.toCaseFolded());
		const QString copia = nueva.filePath(u"medios/"_s + archivo);
		if (!copiarPorPartes(ruta, copia, seguir, &r.cancelado)) {
			r.motivo = r.cancelado ? u"Copia cancelada."_s : u"No se pudo copiar «%1»."_s.arg(info.fileName());
			// La carpeta la acaba de crear esta operación: no hay nada de antes.
			QDir(carpeta).removeRecursively();
			return r;
		}
		copiadas.insert(ruta, copia);
		++r.copiados;
	}

	Proyecto otro = proyecto;
	const auto cambiar = [&copiadas](Contenido &c) {
		const auto copiada = [&copiadas](const QString &texto) { return copiadas.value(texto, texto); };
		c.ajustes = cambiandoTextos(c.ajustes, copiada);
		for (Filtro &f : c.filtros)
			f.ajustes = cambiandoTextos(f.ajustes, copiada);
		if (esArchivo(c.tipo))
			c.dato = copiadas.value(c.dato, c.dato);
		for (Elemento &e : c.elementos)
			e.ruta = copiadas.value(e.ruta, e.ruta);
	};
	for (const Entrada &original : proyecto.entradas()) {
		Entrada e = original;
		cambiar(e.contenido);
		for (Pieza &p : e.piezas)
			cambiar(p.contenido);
		otro.actualizar(e);
	}
	r.archivo = nueva.filePath(limpio + u".json"_s);
	const ResultadoGuardado guardado = Almacen::guardar(otro, r.archivo);
	if (!guardado.correcto) {
		r.motivo = guardado.motivo;
		QDir(carpeta).removeRecursively();
		return r;
	}
	r.correcto = true;
	return r;
}

