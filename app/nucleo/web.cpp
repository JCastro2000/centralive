#include "web.h"

#include <QFileInfo>
#include <QUrl>

using namespace Qt::StringLiterals;

std::optional<DireccionWeb> direccionWeb(const QString &texto, QString *motivo)
{
	const auto fallo = [motivo](const QString &que) {
		if (motivo)
			*motivo = que;
		return std::optional<DireccionWeb>();
	};
	const QString escrito = texto.trimmed();
	if (escrito.isEmpty())
		return fallo(u"Escribe una dirección o elige un archivo."_s);
	if (escrito.size() > 2000)
		return fallo(u"La dirección es demasiado larga."_s);
	const QUrl url(escrito);
	QString ruta = url.isLocalFile() ? url.toLocalFile() : escrito;
	// «C:\…» no es un esquema.
	if (url.isLocalFile() || (ruta.size() > 2 && ruta.at(1) == u':') || ruta.startsWith(u'/')) {
		const QFileInfo archivo(ruta);
		// Una ruta de red saldría del PC sin que se note.
		if (ruta.startsWith(u"//"_s) || ruta.startsWith(u"\\\\"_s) || (!url.host().isEmpty() && url.isLocalFile()))
			return fallo(u"Las páginas en carpetas de red no se admiten: copia el archivo a este PC."_s);
		if (!archivo.isFile())
			return fallo(u"No existe ese archivo."_s);
		return DireccionWeb{archivo.absoluteFilePath(), true};
	}
	const QUrl completa = QUrl::fromUserInput(escrito);
	if (!completa.isValid() || (completa.scheme() != u"http"_s && completa.scheme() != u"https"_s) ||
		completa.host().isEmpty())
		return fallo(u"Solo se admiten direcciones que empiecen por http:// o https://, o un archivo de este PC."_s);
	if (completa.host().compare(u"absolute"_s, Qt::CaseInsensitive) == 0)
		return fallo(u"Esa dirección no se admite."_s);
	return DireccionWeb{completa.toString(), false};
}

QString urlDeNavegador(const QString &valor)
{
	const std::optional<DireccionWeb> d = direccionWeb(valor);
	if (!d)
		return u"about:blank"_s;
	return d->local ? QString::fromLatin1(QUrl::fromLocalFile(d->valor).toEncoded()) : d->valor;
}
