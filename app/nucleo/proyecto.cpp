#include "proyecto.h"

#include "encajar.h"

#include <QDirIterator>
#include <QFileInfo>

#include <algorithm>
#include <optional>

using namespace Qt::StringLiterals;

namespace {

int indiceDePieza(const QList<Pieza> &piezas, const QUuid &id)
{
	for (int i = 0; i < piezas.size(); ++i)
		if (piezas[i].id == id)
			return i;
	return -1;
}

bool elementosValidos(const Contenido &contenido)
{
	if (!tieneElementos(contenido.tipo))
		return contenido.elementos.isEmpty();
	return std::none_of(contenido.elementos.begin(), contenido.elementos.end(),
						[](const Elemento &elemento) { return elemento.ruta.isEmpty(); });
}

bool opcionesValidas(const Contenido &c)
{
	// Escrito así para rechazar también lo que no es un número.
	return c.volumen >= 0 && c.volumen <= 1 && c.retrasoAudioMs >= 0 &&
		   c.retrasoAudioMs <= retrasoAudioMaximoMs && c.inicioMs >= 0 &&
		   (c.finMs == 0 || c.finMs > c.inicioMs);
}

bool piezasValidas(const Entrada &entrada)
{
	if (!elementosValidos(entrada.contenido) || !opcionesValidas(entrada.contenido))
		return false;
	if (entrada.contenido.tipo != TipoContenido::Composicion)
		return entrada.piezas.isEmpty();
	for (const Pieza &pieza : entrada.piezas) {
		const QMargins &r = pieza.recorte;
		if (pieza.contenido.tipo == TipoContenido::Composicion || !elementosValidos(pieza.contenido) ||
			!opcionesValidas(pieza.contenido) || pieza.giro < 0 || pieza.giro >= 360 ||
			std::min({r.left(), r.top(), r.right(), r.bottom()}) < 0)
			return false;
	}
	return true;
}

bool tieneFiltro(const Contenido &contenido, const QUuid &id)
{
	return std::any_of(contenido.filtros.begin(), contenido.filtros.end(),
					   [&id](const Filtro &filtro) { return filtro.id == id; });
}

// Según la extensión; nada si no se reconoce.
std::optional<TipoContenido> tipoDeArchivo(const QString &ruta)
{
	const QString extension = QFileInfo(ruta).suffix().toLower();
	for (const TipoContenido tipo : {TipoContenido::Imagen, TipoContenido::Video, TipoContenido::Audio,
									 TipoContenido::Presentacion})
		if (extensiones(tipo).contains(extension))
			return tipo;
	return std::nullopt;
}

// Entrada sin id para un archivo arrastrado; nada si no se reconoce el tipo.
std::optional<Entrada> entradaDeArchivo(const QString &ruta)
{
	const auto tipo = tipoDeArchivo(ruta);
	if (!tipo)
		return std::nullopt;
	const QFileInfo archivo(ruta);
	return nuevaEntrada(*tipo, archivo.completeBaseName(), archivo.absoluteFilePath());
}

// Cada ruta de archivo de la bóveda, para leerla o cambiarla.
template<typename Funcion> void porCadaRuta(QList<Entrada> &entradas, Funcion funcion)
{
	const auto enContenido = [&funcion](Contenido &contenido) {
		if (esArchivo(contenido.tipo) && !contenido.dato.isEmpty())
			funcion(contenido.dato);
		for (Elemento &elemento : contenido.elementos)
			funcion(elemento.ruta);
	};
	for (Entrada &entrada : entradas) {
		enContenido(entrada.contenido);
		for (Pieza &pieza : entrada.piezas)
			enContenido(pieza.contenido);
	}
}

QString motivoDeRechazo(const QString &ruta)
{
	return u"No se reconoce el tipo de archivo de «%1»."_s.arg(QFileInfo(ruta).fileName());
}

} // namespace

const QStringList &extensiones(TipoContenido tipo)
{
	static const QStringList imagenes{u"png"_s, u"jpg"_s,  u"jpeg"_s, u"bmp"_s,
									  u"gif"_s, u"webp"_s, u"tif"_s,  u"tiff"_s};
	static const QStringList videos{u"mp4"_s, u"mov"_s,  u"mkv"_s,  u"avi"_s, u"webm"_s, u"wmv"_s, u"flv"_s,
									u"m4v"_s, u"mpg"_s,  u"mpeg"_s, u"ts"_s,  u"mts"_s,  u"m2ts"_s};
	static const QStringList audios{u"mp3"_s, u"wav"_s, u"m4a"_s,  u"aac"_s, u"flac"_s,
									u"ogg"_s, u"wma"_s, u"opus"_s, u"aif"_s, u"aiff"_s};
	static const QStringList presentaciones{u"pdf"_s, u"ppt"_s, u"pptx"_s};
	static const QStringList ninguna;

	switch (tipo) {
	case TipoContenido::Imagen: return imagenes;
	case TipoContenido::Video: return videos;
	case TipoContenido::Audio: return audios;
	case TipoContenido::Presentacion: return presentaciones;
	default: return ninguna;
	}
}

bool esArchivo(TipoContenido tipo)
{
	return tipo == TipoContenido::Video || tipo == TipoContenido::Imagen ||
		   tipo == TipoContenido::Audio || tipo == TipoContenido::Presentacion;
}

bool tieneElementos(TipoContenido tipo)
{
	return tipo == TipoContenido::Fotos || tipo == TipoContenido::Lista;
}

bool esReproducible(TipoContenido tipo)
{
	return tipo == TipoContenido::Video || tipo == TipoContenido::Audio ||
		   tipo == TipoContenido::CuentaRegresiva || tieneElementos(tipo);
}

namespace {

QJsonValue cambiandoValor(const QJsonValue &valor, const std::function<QString(const QString &)> &cambiar)
{
	if (valor.isString())
		return cambiar(valor.toString());
	if (valor.isObject())
		return cambiandoTextos(valor.toObject(), cambiar);
	if (!valor.isArray())
		return valor;
	QJsonArray lista;
	for (const QJsonValue &v : valor.toArray())
		lista.append(cambiandoValor(v, cambiar));
	return lista;
}

} // namespace

QJsonObject cambiandoTextos(const QJsonObject &ajustes, const std::function<QString(const QString &)> &cambiar)
{
	QJsonObject nuevo;
	for (auto it = ajustes.begin(); it != ajustes.end(); ++it)
		nuevo.insert(it.key(), cambiandoValor(it.value(), cambiar));
	return nuevo;
}

bool soloAudio(const Contenido &contenido)
{
	if (contenido.tipo == TipoContenido::Audio || contenido.tipo == TipoContenido::EntradaAudio)
		return true;
	return contenido.tipo == TipoContenido::Lista && !contenido.elementos.isEmpty() &&
		   std::all_of(contenido.elementos.begin(), contenido.elementos.end(), [](const Elemento &e) {
			   return tipoDeArchivo(e.ruta) == TipoContenido::Audio;
		   });
}

// Las copias de una entrada de audio tampoco nacen abiertas.
static void cerrarMicrofono(Contenido &contenido)
{
	if (contenido.tipo == TipoContenido::EntradaAudio)
		contenido.audio = false;
}

Entrada nuevaEntrada(TipoContenido tipo, const QString &nombre, const QString &dato)
{
	Entrada entrada;
	entrada.nombre = nombre;
	entrada.contenido.tipo = tipo;
	entrada.contenido.dato = dato;
	// Un micrófono empieza cerrado: lo abre quien opera.
	entrada.contenido.audio = tipo != TipoContenido::Camara && tipo != TipoContenido::CamaraRed &&
							  tipo != TipoContenido::EntradaAudio;
	return entrada;
}

const Entrada *Proyecto::buscar(const QUuid &id) const
{
	const int numero = posicion(id);
	return numero ? &entradas_[numero - 1] : nullptr;
}

int Proyecto::posicion(const QUuid &id) const
{
	for (int i = 0; i < entradas_.size(); ++i)
		if (entradas_[i].id == id)
			return i + 1;
	return 0;
}

Entrada *Proyecto::editable(const QUuid &id)
{
	const int numero = posicion(id);
	return numero ? &entradas_[numero - 1] : nullptr;
}

bool Proyecto::idEnUso(const QUuid &id) const
{
	for (const Entrada &entrada : entradas_) {
		if (entrada.id == id || tieneFiltro(entrada.contenido, id))
			return true;
		for (const Pieza &pieza : entrada.piezas)
			if (pieza.id == id || tieneFiltro(pieza.contenido, id))
				return true;
	}
	return false;
}

const Salida *Proyecto::buscarSalida(const QUuid &id) const
{
	for (const Salida &salida : salidas_)
		if (salida.id == id)
			return &salida;
	return nullptr;
}

bool Proyecto::destinoValido(const Destinos &destino) const
{
	return !destino.isEmpty() && std::all_of(destino.begin(), destino.end(), [this](const QUuid &id) {
		return buscarSalida(id) != nullptr;
	});
}

QUuid Proyecto::agregarSalida(const QString &nombre, QUuid id)
{
	if (id.isNull())
		id = QUuid::createUuid();
	if (buscarSalida(id) || id == Salidas::retorno)
		return {};
	salidas_.append({id, nombre});
	return id;
}

bool Proyecto::renombrarSalida(const QUuid &id, const QString &nombre)
{
	if (id == Salidas::youtube || id == Salidas::sala)
		return false;
	for (Salida &salida : salidas_) {
		if (salida.id == id) {
			salida.nombre = nombre;
			return true;
		}
	}
	return false;
}

bool Proyecto::quitarSalida(const QUuid &id)
{
	if (id == Salidas::youtube || id == Salidas::sala ||
		!salidas_.removeIf([&id](const Salida &salida) { return salida.id == id; }))
		return false;
	for (Entrada &entrada : entradas_)
		if (entrada.destinoHabitual.remove(id) && entrada.destinoHabitual.isEmpty())
			entrada.destinoHabitual = {Salidas::youtube, Salidas::sala};
	return true;
}

QUuid Proyecto::agregar(Entrada entrada)
{
	if (!piezasValidas(entrada) || !destinoValido(entrada.destinoHabitual))
		return {};

	// Genera los id que falten y rechaza los repetidos.
	QSet<QUuid> nuevos;
	const auto reservar = [this, &nuevos](QUuid &id) {
		if (id.isNull())
			id = QUuid::createUuid();
		if (idEnUso(id) || nuevos.contains(id))
			return false;
		nuevos.insert(id);
		return true;
	};
	const auto reservarFiltros = [&reservar](Contenido &contenido) {
		for (Filtro &filtro : contenido.filtros)
			if (!reservar(filtro.id))
				return false;
		return true;
	};

	if (!reservar(entrada.id) || !reservarFiltros(entrada.contenido))
		return {};
	for (Pieza &pieza : entrada.piezas)
		if (!reservar(pieza.id) || !reservarFiltros(pieza.contenido))
			return {};
	entradas_.append(entrada);
	return entrada.id;
}

ResultadoCreacion Proyecto::agregarArchivo(const QString &ruta)
{
	const auto entrada = entradaDeArchivo(ruta);
	if (!entrada)
		return {{}, motivoDeRechazo(ruta)};
	return {agregar(*entrada), {}};
}

ResultadoVarios Proyecto::agregarArchivos(const QStringList &rutas)
{
	ResultadoVarios resultado;
	for (const QString &ruta : rutas) {
		const ResultadoCreacion uno = agregarArchivo(ruta);
		if (uno.id.isNull())
			resultado.rechazados.append({ruta, uno.motivo});
		else
			resultado.creadas.append(uno.id);
	}
	return resultado;
}

bool Proyecto::actualizar(const Entrada &entrada)
{
	Entrada *actual = editable(entrada.id);
	if (!actual)
		return false;
	// Se prueba sobre una copia sin la entrada vieja para aplicar las mismas reglas que al agregar.
	Proyecto resto = *this;
	// No con quitar(): eso cambiaría a las que van a ella al terminar.
	resto.entradas_.removeAt(posicion(entrada.id) - 1);
	if (resto.agregar(entrada).isNull())
		return false;
	*actual = resto.entradas_.last();
	return true;
}

bool Proyecto::renombrar(const QUuid &id, const QString &nombre)
{
	Entrada *entrada = editable(id);
	if (!entrada)
		return false;
	entrada->nombre = nombre;
	return true;
}

bool Proyecto::mover(const QUuid &id, int nuevaPosicion)
{
	const int actual = posicion(id);
	if (!actual || nuevaPosicion < 1 || nuevaPosicion > entradas_.size())
		return false;
	entradas_.move(actual - 1, nuevaPosicion - 1);
	return true;
}

bool Proyecto::quitar(const QUuid &id)
{
	const int numero = posicion(id);
	if (!numero)
		return false;
	entradas_.removeAt(numero - 1);
	for (Entrada &entrada : entradas_) {
		Reproduccion &r = entrada.reproduccion;
		if (r.entradaSiguiente != id)
			continue;
		r.entradaSiguiente = QUuid();
		if (r.alTerminar == AlTerminar::IrAEntrada)
			r.alTerminar = AlTerminar::UltimoCuadro;
	}
	return true;
}

QUuid Proyecto::duplicar(const QUuid &id)
{
	const int numero = posicion(id);
	if (!numero)
		return {};
	Entrada copia = entradas_[numero - 1];
	// Los id nulos los genera agregar().
	const auto sinIds = [](Contenido &contenido) {
		for (Filtro &filtro : contenido.filtros)
			filtro.id = QUuid();
	};
	copia.id = QUuid();
	copia.nombre += u" (copia)"_s;
	sinIds(copia.contenido);
	cerrarMicrofono(copia.contenido);
	for (Pieza &pieza : copia.piezas) {
		pieza.id = QUuid();
		sinIds(pieza.contenido);
		cerrarMicrofono(pieza.contenido);
	}
	const QUuid nueva = agregar(copia);
	mover(nueva, numero + 1);
	return nueva;
}

Contenido *Proyecto::contenidoDe(const QUuid &id)
{
	for (Entrada &entrada : entradas_) {
		if (entrada.id == id)
			return &entrada.contenido;
		for (Pieza &pieza : entrada.piezas)
			if (pieza.id == id)
				return &pieza.contenido;
	}
	return nullptr;
}

bool Proyecto::copiarFiltros(const QUuid &origen, const QUuid &destino)
{
	const Contenido *desde = contenidoDe(origen);
	if (!desde)
		return false;
	// Copia aparte: origen y destino pueden ser el mismo.
	QList<Filtro> filtros = desde->filtros;
	Contenido *hasta = contenidoDe(destino);
	if (!hasta)
		return false;
	for (Filtro &filtro : filtros)
		filtro.id = QUuid::createUuid();
	hasta->filtros += filtros;
	return true;
}

QString Proyecto::reemplazar(const QUuid &id, const QString &dato)
{
	Contenido *contenido = contenidoDe(id);
	if (!contenido)
		return u"Ya no está en la bóveda."_s;
	if (contenido->tipo == TipoContenido::Composicion || tieneElementos(contenido->tipo))
		return u"Las composiciones, listas y fotos no tienen un archivo único que cambiar."_s;
	if (dato.isEmpty())
		return u"Falta el archivo o dispositivo nuevo."_s;
	if (!esArchivo(contenido->tipo)) {
		contenido->dato = dato;
		return {};
	}
	const auto tipo = tipoDeArchivo(dato);
	if (!tipo)
		return motivoDeRechazo(dato);
	const auto visual = [](TipoContenido t) { return t == TipoContenido::Imagen || t == TipoContenido::Video; };
	if (*tipo != contenido->tipo && !(visual(*tipo) && visual(contenido->tipo)))
		return u"«%1» es de otro tipo; agrégalo como una entrada nueva."_s.arg(QFileInfo(dato).fileName());
	contenido->tipo = *tipo;
	contenido->dato = QFileInfo(dato).absoluteFilePath();
	return {};
}

QStringList Proyecto::archivosQueFaltan() const
{
	QList<Entrada> entradas = entradas_;
	QStringList faltan;
	porCadaRuta(entradas, [&faltan](const QString &ruta) {
		if (!faltan.contains(ruta) && !QFileInfo::exists(ruta))
			faltan.append(ruta);
	});
	return faltan;
}

QStringList Proyecto::reubicar(const QString &carpeta)
{
	const QStringList faltan = archivosQueFaltan();
	if (faltan.isEmpty() || carpeta.isEmpty())
		return faltan;

	// Con varios del mismo nombre gana el menos hondo y, a igualdad, el primero por orden.
	const auto antes = [](const QString &a, const QString &b) {
		const auto hondoA = a.count(u'/');
		const auto hondoB = b.count(u'/');
		return hondoA != hondoB ? hondoA < hondoB : a < b;
	};
	QHash<QString, QString> encontrados;
	QDirIterator recorrido(carpeta, QDir::Files, QDirIterator::Subdirectories);
	while (recorrido.hasNext()) {
		const QString ruta = QFileInfo(recorrido.next()).absoluteFilePath();
		QString &elegido = encontrados[recorrido.fileName().toLower()];
		if (elegido.isEmpty() || antes(ruta, elegido))
			elegido = ruta;
	}
	porCadaRuta(entradas_, [&](QString &ruta) {
		if (!faltan.contains(ruta))
			return;
		const QString nueva = encontrados.value(QFileInfo(ruta).fileName().toLower());
		if (!nueva.isEmpty())
			ruta = nueva;
	});
	return archivosQueFaltan();
}

QUuid Proyecto::agregarPieza(const QUuid &idComposicion, Pieza pieza)
{
	const Entrada *composicion = buscar(idComposicion);
	if (!composicion)
		return {};
	if (pieza.id.isNull())
		pieza.id = QUuid::createUuid();
	Entrada cambiada = *composicion;
	cambiada.piezas.append(pieza);
	// actualizar() aplica las reglas de las piezas y de los id.
	return actualizar(cambiada) ? pieza.id : QUuid();
}

QUuid Proyecto::agregarPiezaDesdeBoveda(const QUuid &idComposicion, const QUuid &idEntrada,
										const QRect &rectangulo)
{
	const Entrada *origen = buscar(idEntrada);
	if (!origen)
		return {};
	Pieza pieza{{}, origen->nombre, origen->contenido, rectangulo, true, {}};
	cerrarMicrofono(pieza.contenido);
	// La copia lleva filtros propios.
	for (Filtro &filtro : pieza.contenido.filtros)
		filtro.id = QUuid();
	return agregarPieza(idComposicion, pieza);
}

ResultadoCreacion Proyecto::agregarPiezaDesdeArchivo(const QUuid &idComposicion, const QString &ruta,
													 const QSize &tamano)
{
	const auto entrada = entradaDeArchivo(ruta);
	if (!entrada)
		return {{}, motivoDeRechazo(ruta)};
	Pieza pieza{{}, entrada->nombre, entrada->contenido};
	const QRect ajustado = encajar(tamano);
	if (!ajustado.isEmpty())
		pieza.rectangulo = ajustado;
	const QUuid id = agregarPieza(idComposicion, pieza);
	if (id.isNull())
		return {{}, u"Solo se pueden agregar piezas a una composición."_s};
	return {id, {}};
}

bool Proyecto::actualizarPieza(const QUuid &idComposicion, const Pieza &pieza)
{
	const Entrada *composicion = buscar(idComposicion);
	const int i = composicion ? indiceDePieza(composicion->piezas, pieza.id) : -1;
	if (i < 0)
		return false;
	Entrada cambiada = *composicion;
	cambiada.piezas[i] = pieza;
	return actualizar(cambiada);
}

bool Proyecto::renombrarPieza(const QUuid &idComposicion, const QUuid &idPieza, const QString &nombre)
{
	Entrada *entrada = editable(idComposicion);
	const int i = entrada ? indiceDePieza(entrada->piezas, idPieza) : -1;
	if (i < 0)
		return false;
	entrada->piezas[i].nombre = nombre;
	return true;
}

bool Proyecto::moverPieza(const QUuid &idComposicion, const QUuid &idPieza, int nuevaPosicion)
{
	Entrada *entrada = editable(idComposicion);
	const int i = entrada ? indiceDePieza(entrada->piezas, idPieza) : -1;
	if (i < 0 || nuevaPosicion < 1 || nuevaPosicion > entrada->piezas.size())
		return false;
	entrada->piezas.move(i, nuevaPosicion - 1);
	return true;
}

bool Proyecto::quitarPieza(const QUuid &idComposicion, const QUuid &idPieza)
{
	Entrada *entrada = editable(idComposicion);
	const int i = entrada ? indiceDePieza(entrada->piezas, idPieza) : -1;
	if (i < 0)
		return false;
	entrada->piezas.removeAt(i);
	return true;
}
