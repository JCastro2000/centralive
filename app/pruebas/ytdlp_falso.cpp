// Un yt-dlp de mentira para las pruebas: no sale a internet. Según el enlace, baja
// «bien», falla o se queda a medias. Deja sus argumentos en «pedido.txt».

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QThread>

#include <cstdio>

using namespace Qt::StringLiterals;

namespace {

void decir(const QString &linea)
{
	std::fputs(linea.toUtf8().constData(), stdout);
	std::fputc('\n', stdout);
	std::fflush(stdout);
}

} // namespace

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	const QStringList a = app.arguments();
	const auto valor = [&a](const QString &opcion) {
		const int i = int(a.indexOf(opcion));
		return i >= 0 && i + 1 < a.size() ? a.at(i + 1) : QString();
	};
	const QString carpeta = valor(u"-P"_s);
	QString nombre = valor(u"-o"_s);
	nombre.replace(u"%(ext)s"_s, u"mp4"_s);
	const QString enlace = a.last();
	QFile pedido(carpeta + u"/pedido.txt"_s);
	if (pedido.open(QIODevice::WriteOnly))
		pedido.write(a.mid(1).join(u'\n').toUtf8());
	pedido.close();

	if (enlace.contains(u"falla"_s)) {
		decir(u"ERROR: [youtube] abc: Private video. Sign in if you have been granted access"_s);
		return 1;
	}
	decir(u"TITULO|Video de ensayo <b>niños</b>"_s);
	decir(u"AVANCE|250000|1000000|NA|500000"_s);
	QFile parte(carpeta + u'/' + nombre + u".part"_s);
	if (parte.open(QIODevice::WriteOnly))
		parte.write("a medias");
	parte.close();
	if (enlace.contains(u"lento"_s)) {
		// Se queda hasta que lo cierren.
		QThread::sleep(60);
		return 1;
	}
	QThread::msleep(150);
	decir(u"AVANCE|1000000|1000000|NA|500000"_s);
	parte.remove();
	const QString destino = carpeta + u'/' + nombre;
	const QString modelo = qEnvironmentVariable("YTDLP_FALSO_VIDEO");
	if (modelo.isEmpty() || !QFile::copy(modelo, destino)) {
		QFile f(destino);
		if (f.open(QIODevice::WriteOnly))
			f.write("video");
	}
	decir(u"ARCHIVO|"_s + QDir::toNativeSeparators(destino));
	return 0;
}
