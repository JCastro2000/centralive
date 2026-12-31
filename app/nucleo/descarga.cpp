#include "descarga.h"

#include <QLocale>

using namespace Qt::StringLiterals;

namespace {

constexpr QLatin1StringView marcaAvance("AVANCE|");
constexpr QLatin1StringView marcaTitulo("TITULO|");
constexpr QLatin1StringView marcaArchivo("ARCHIVO|");

} // namespace

QStringList argumentosDeDescarga(const PedidoDescarga &p)
{
	const QString alto = QString::number(p.calidad);
	QStringList a{
		// Ni ajustes, ni complementos, ni código traído de fuera.
		u"--ignore-config"_s,
		u"--no-plugin-dirs"_s,
		u"--no-remote-components"_s,
		u"--no-cache-dir"_s,
		u"--no-playlist"_s,
		u"--no-exec"_s,
		u"--no-mtime"_s,
		u"--encoding"_s,
		u"utf-8"_s,
		u"--max-filesize"_s,
		u"4G"_s,
		// H.264 y AAC en MP4: lo que el motor reproduce sin esfuerzo y con la tarjeta.
		u"-f"_s,
		u"bv*[height<=?%1]+ba/b[height<=?%1]"_s.arg(alto),
		u"-S"_s,
		u"vcodec:h264,res,acodec:aac"_s,
		u"--merge-output-format"_s,
		u"mp4"_s,
		u"--newline"_s,
		u"--progress"_s,
		u"--progress-template"_s,
		u"download:AVANCE|%(progress.downloaded_bytes)s|%(progress.total_bytes)s|"
		u"%(progress.total_bytes_estimate)s|%(progress.speed)s"_s,
		u"--no-simulate"_s,
		u"--print"_s,
		u"before_dl:TITULO|%(title)s"_s,
		u"--print"_s,
		u"after_move:ARCHIVO|%(filepath)s"_s,
		u"-P"_s,
		p.carpeta,
		u"-o"_s,
		p.nombre + u".%(ext)s"_s,
	};
	if (!p.proxy.isEmpty())
		a << u"--proxy"_s << p.proxy;
	if (!p.deno.isEmpty())
		a << u"--js-runtimes"_s << u"deno:"_s + p.deno;
	if (!p.ffmpeg.isEmpty())
		a << u"--ffmpeg-location"_s << p.ffmpeg;
	a << u"--"_s << p.enlace;
	return a;
}

std::optional<Avance> leerAvance(const QString &linea)
{
	if (!linea.startsWith(marcaAvance))
		return std::nullopt;
	const QStringList partes = linea.mid(marcaAvance.size()).split(u'|');
	if (partes.size() != 4)
		return std::nullopt;
	// «NA» y lo que no sea un número se quedan en 0.
	const double bajado = partes[0].toDouble(), total = partes[1].toDouble(), estimado = partes[2].toDouble();
	const double velocidad = partes[3].toDouble();
	return Avance{qint64(bajado), qint64(total > 0 ? total : estimado), velocidad > 0 ? velocidad : 0};
}

std::optional<QString> leerTitulo(const QString &linea)
{
	if (!linea.startsWith(marcaTitulo))
		return std::nullopt;
	return linea.mid(marcaTitulo.size()).trimmed();
}

std::optional<QString> leerArchivo(const QString &linea)
{
	if (!linea.startsWith(marcaArchivo))
		return std::nullopt;
	return linea.mid(marcaArchivo.size()).trimmed();
}

QString explicarError(const QString &salida)
{
	static const std::pair<const char *, const char *> motivos[] = {
		{"private video", "El video es privado."},
		{"members-only", "El video es solo para miembros del canal."},
		{"join this channel", "El video es solo para miembros del canal."},
		{"confirm your age", "El video pide confirmar la edad con una cuenta; no se puede descargar."},
		{"not a bot", "YouTube está pidiendo iniciar sesión. Espera un rato o actualiza la herramienta."},
		{"video unavailable", "El video no está disponible."},
		{"removed", "El video ya no está."},
		{"not available in your country", "El video no está disponible en este país."},
		{"is live", "Es una transmisión en vivo que todavía no ha terminado."},
		{"unsupported url", "Ese enlace no es de un video que se pueda descargar."},
		{"http error 403", "El sitio rechazó la descarga. Actualiza la herramienta y vuelve a intentarlo."},
		{"http error 404", "Ese enlace no existe."},
		{"getaddrinfo", "No hay conexión a internet o el sitio no existe."},
		{"unable to connect", "No se pudo conectar. Revisa la conexión a internet."},
		{"proxy", "No se pudo conectar. Revisa la conexión a internet."},
		{"timed out", "La conexión tardó demasiado. Vuelve a intentarlo."},
		{"no space left", "No queda espacio en el disco."},
		{"file is larger than max-filesize", "El video pesa demasiado (más de 4 GB)."},
		{"requested format is not available", "No hay ninguna versión del video en esa calidad."},
		{"javascript runtime", "Falta Deno, que YouTube exige. Usa «Instalar o actualizar»."},
		{"ffmpeg", "Falló la unión de imagen y sonido."},
	};
	const QString texto = salida.toLower();
	for (const auto &[pista, motivo] : motivos)
		if (texto.contains(QLatin1StringView(pista)))
			return QString::fromUtf8(motivo);
	return u"No se pudo descargar. Prueba a actualizar la herramienta de descarga y vuelve a intentarlo."_s;
}

QString textoDeVelocidad(double porSegundo)
{
	if (porSegundo <= 0)
		return {};
	const QLocale es(QLocale::Spanish);
	return porSegundo >= 1e6 ? u"%1 MB/s"_s.arg(es.toString(porSegundo / 1e6, 'f', 1))
							 : u"%1 KB/s"_s.arg(qRound(porSegundo / 1e3));
}
