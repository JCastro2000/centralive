// El módulo del navegador no dice si una página cargó: solo deja en blanco la que falla.
// Para avisar a quien opera se pide la dirección aparte cuando la entrada se pone en
// previo o al aire.

#include "ventana.h"

#include "boveda.h"

#include "sesion.h"
#include "web.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

using namespace Qt::StringLiterals;

void Ventana::vigilarWeb()
{
	// Las de entradas que ya no están no siguen avisando.
	for (const QUuid &id : paginasCaidas_.keys())
		if (!proyecto_->buscar(id)) {
			paginasCaidas_.remove(id);
			quitarAviso(u"caida:"_s + id.toString());
			marcarCaidas();
		}

	QList<QUuid> puestas{sesion_->previo()};
	for (const Salida &s : proyecto_->salidas())
		puestas.append(sesion_->alAire(s.id));

	QHash<QString, std::pair<QString, QString>> ahora; // clave: nombre y dirección
	for (const QUuid &id : std::as_const(puestas)) {
		const Entrada *e = proyecto_->buscar(id);
		if (!e)
			continue;
		if (e->contenido.tipo == TipoContenido::Web)
			ahora.insert(u"web:"_s + id.toString() + e->contenido.dato, {e->nombre, e->contenido.dato});
		for (const Pieza &p : e->piezas)
			if (p.visible && p.contenido.tipo == TipoContenido::Web)
				ahora.insert(u"web:"_s + p.id.toString() + p.contenido.dato, {e->nombre, p.contenido.dato});
	}
	for (auto it = webVistas_.begin(); it != webVistas_.end();) {
		if (ahora.contains(*it)) {
			++it;
		} else {
			quitarAviso(*it);
			it = webVistas_.erase(it);
		}
	}
	for (auto it = ahora.cbegin(); it != ahora.cend(); ++it)
		if (!webVistas_.contains(it.key())) {
			webVistas_.insert(it.key());
			comprobarWeb(it.key(), it->first, it->second);
		}
}

void Ventana::paginaCaida(const QString &nombre, const QUuid &id, bool recargada)
{
	bool alAire = false;
	for (const Salida &s : proyecto_->salidas())
		alAire |= sesion_->alAire(s.id) == id && !sesion_->enNegro(s.id);
	paginasCaidas_.insert(id, recargada);
	QString texto = recargada ? u"Se cerró sola y se ha vuelto a cargar."_s
							  : u"Ha vuelto a fallar: usa «Actualizar la página»."_s;
	if (alAire)
		texto += recargada ? u" Está al aire: comprueba que se vea bien."_s
						   : u" Está al aire y puede haberse quedado congelada."_s;
	fijarAviso({u"caida:"_s + id.toString(), u"La página «%1» se cerró"_s.arg(nombre), texto, alAire});
	marcarCaidas();
}

void Ventana::avisarCierreInesperado()
{
	fijarAviso({u"cierre"_s, u"Se cerró de forma inesperada"_s,
				u"El proyecto está como lo dejaste. Nada vuelve a transmitir solo."_s, false});
}

void Ventana::terminarSesion()
{
	guardarAhora();
	detenerTransmision();
	motor_.detenerGrabacion();
	motor_.detenerRepeticion();
	motor_.detenerCamaraVirtual();
	// Que la grabación termine de escribirse.
	QElapsedTimer t;
	t.start();
	while (motor_.ocupado() && t.elapsed() < 4000)
		QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 50);
	if (alFinDeSesion)
		alFinDeSesion();
}

void Ventana::actualizarPagina(const QUuid &id)
{
	motor_.recargarWeb(id);
	paginasCaidas_.remove(id);
	quitarAviso(u"caida:"_s + id.toString());
	marcarCaidas();
	// Se vuelve a comprobar que el sitio responda.
	webVistas_.clear();
	vigilarWeb();
}

void Ventana::marcarCaidas()
{
	QHash<QUuid, QString> marcas;
	for (auto it = paginasCaidas_.cbegin(); it != paginasCaidas_.cend(); ++it)
		marcas.insert(it.key(), it.value() ? u"Se recargó sola"_s : u"Página caída"_s);
	boveda_->marcar(marcas);
}

void Ventana::comprobarWeb(const QString &clave, const QString &nombre, const QString &direccion)
{
	const auto falla = [this, clave, nombre](const QString &motivo) {
		if (webVistas_.contains(clave))
			fijarAviso({clave, u"La página «%1» no carga"_s.arg(nombre),
						motivo + u" Puede que no se esté viendo."_s, false});
	};
	const std::optional<DireccionWeb> d = direccionWeb(direccion);
	if (!d)
		return falla(u"La dirección no vale o el archivo ya no está."_s);
	if (d->local)
		return quitarAviso(clave);
	if (!redWeb_)
		redWeb_ = new QNetworkAccessManager(this);
	QNetworkRequest pedido{QUrl(d->valor)};
	pedido.setHeader(QNetworkRequest::UserAgentHeader, u"Mozilla/5.0"_s);
	pedido.setTransferTimeout(10000);
	QNetworkReply *r = redWeb_->get(pedido);
	// Con las cabeceras basta: no se descarga la página.
	connect(r, &QNetworkReply::metaDataChanged, r, [r] {
		const int codigo = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		if (codigo >= 200 && codigo < 300)
			r->abort();
	});
	connect(r, &QNetworkReply::finished, this, [this, r, clave, falla] {
		r->deleteLater();
		const int codigo = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		// Algunos sitios rechazan a quien no es un navegador: eso no dice nada.
		if ((codigo >= 200 && codigo < 400) || codigo == 401 || codigo == 403 || codigo == 405 || codigo == 429)
			quitarAviso(clave);
		else if (codigo)
			falla(u"El sitio responde con el error %1."_s.arg(codigo));
		else if (r->error() == QNetworkReply::SslHandshakeFailedError)
			falla(u"El certificado del sitio no es válido."_s);
		else
			falla(u"No se llega al sitio: revisa la dirección e internet."_s);
	});
}
