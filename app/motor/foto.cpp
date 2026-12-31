#include "foto.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QProcess>
#include <QTemporaryDir>
#include <QThread>
#include <QTransform>

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <vector>

using namespace Qt::StringLiterals;

namespace {

constexpr int ladoMaximo = 2600;
constexpr int ladoMinimo = 1200;

QJsonObject ayudante(QStringList argumentos, int msTope)
{
	QTemporaryDir carpeta;
	const QString salida = carpeta.filePath(u"salida.json"_s);
	argumentos.append(QDir::toNativeSeparators(salida));
	QProcess p;
	p.start(QCoreApplication::applicationDirPath() + u"/leer_foto.exe"_s, argumentos);
	if (!p.waitForFinished(msTope)) {
		p.kill();
		p.waitForFinished(2000);
		return {{u"error"_s, u"El lector de Windows no contestó."_s}};
	}
	QFile f(salida);
	if (!f.open(QIODevice::ReadOnly))
		return {{u"error"_s, u"No se pudo ejecutar el lector de fotos."_s}};
	return QJsonDocument::fromJson(f.readAll()).object();
}

// Cuánto se parece lo leído a un programa: para saber si la foto está de lado.
int puntos(const QList<LineaLeida> &lineas, int *hallados)
{
	int palabras = 0;
	*hallados = 0;
	for (const Propuesta &p : analizarPrograma(lineas)) {
		if (p.tipo != TipoPunto::Texto)
			++*hallados;
		for (const QString &w : p.leido.split(u' ', Qt::SkipEmptyParts))
			if (w.size() >= 3 && std::ranges::all_of(w, [](QChar c) { return c.isLetter(); }))
				++palabras;
	}
	return *hallados * 5 + palabras;
}

} // namespace

QImage mejorarFoto(const QImage &foto)
{
	QImage gris = foto.convertToFormat(QImage::Format_Grayscale8);
	if (gris.isNull())
		return gris;
	// Letra clara sobre fondo oscuro: se invierte.
	const QImage muestra = gris.scaled(64, 64);
	std::vector<uchar> valores;
	for (int y = 0; y < muestra.height(); ++y)
		valores.insert(valores.end(), muestra.constScanLine(y), muestra.constScanLine(y) + muestra.width());
	std::ranges::nth_element(valores, valores.begin() + valores.size() / 2);
	if (valores[valores.size() / 2] < 90)
		gris.invertPixels();
	// El papel de cada zona es lo más claro que tiene: dividir por él quita las sombras.
	constexpr int celda = 24;
	QImage fondo((gris.width() + celda - 1) / celda, (gris.height() + celda - 1) / celda, QImage::Format_Grayscale8);
	for (int fy = 0; fy < fondo.height(); ++fy)
		for (int fx = 0; fx < fondo.width(); ++fx) {
			int cuenta[256] = {};
			int total = 0;
			for (int y = fy * celda; y < std::min(gris.height(), (fy + 1) * celda); ++y)
				for (int x = fx * celda; x < std::min(gris.width(), (fx + 1) * celda); ++x, ++total)
					++cuenta[gris.constScanLine(y)[x]];
			// No el máximo: un punto de ruido lo falsearía.
			int v = 255;
			for (int sobran = total / 10; v > 0 && sobran >= cuenta[v]; --v)
				sobran -= cuenta[v];
			fondo.scanLine(fy)[fx] = uchar(std::max(v, 40));
		}
	const QImage grande = fondo.scaled(gris.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
							  .convertToFormat(QImage::Format_Grayscale8);
	for (int y = 0; y < gris.height(); ++y) {
		uchar *p = gris.scanLine(y);
		const uchar *f = grande.constScanLine(y);
		for (int x = 0; x < gris.width(); ++x) {
			const int v = std::min(255, p[x] * 255 / std::max<int>(f[x], 1));
			p[x] = uchar(std::clamp((v - 60) * 255 / 160, 0, 255));
		}
	}
	return gris;
}

double inclinacionDe(const QImage &mejorada)
{
	const QImage chica = mejorada.width() > 800 ? mejorada.scaledToWidth(800, Qt::SmoothTransformation)
														: mejorada;
	const QImage g = chica.convertToFormat(QImage::Format_Grayscale8);
	std::vector<QPoint> oscuros;
	for (int y = 0; y < g.height(); ++y)
		for (int x = 0; x < g.width(); ++x)
			if (g.constScanLine(y)[x] < 128)
				oscuros.push_back({x, y});
	if (oscuros.size() < 50 || oscuros.size() > size_t(g.width()) * g.height() / 2)
		return 0;
	double mejor = 0, puntaje = 0;
	std::vector<double> filas(size_t(g.height() * 2 + g.width()));
	for (double grados = -15; grados <= 15; grados += 0.5) {
		const double pendiente = std::tan(grados * std::numbers::pi / 180);
		std::ranges::fill(filas, 0.0);
		for (const QPoint &p : oscuros) {
			const long fila = std::lround(p.y() - p.x() * pendiente) + g.width() / 2 + g.height() / 2;
			if (fila >= 0 && fila < long(filas.size()))
				++filas[size_t(fila)];
		}
		// Con las líneas derechas, los puntos se juntan en pocas filas.
		double suma = 0;
		for (const double n : filas)
			suma += n * n;
		if (suma > puntaje) {
			puntaje = suma;
			mejor = grados;
		}
	}
	return mejor;
}

QList<IdiomaLectura> idiomasDeLectura()
{
	QList<IdiomaLectura> lista;
	for (const QJsonValue &v : ayudante({u"idiomas"_s}, 15000)[u"idiomas"_s].toArray()) {
		const QJsonObject o = v.toObject();
		lista.append({o[u"etiqueta"_s].toString(), o[u"nombre"_s].toString()});
	}
	return lista;
}

QString idiomaEspanol(const QList<IdiomaLectura> &idiomas)
{
	for (const IdiomaLectura &i : idiomas)
		if (i.etiqueta.startsWith(u"es"_s, Qt::CaseInsensitive))
			return i.etiqueta;
	return {};
}

QString ayudaDeIdioma()
{
	return u"Windows no tiene instalado el lector en español. Para agregarlo: Configuración de Windows, «Hora e "
		   "idioma», «Idioma y región», «Agregar un idioma», elige «Español» y deja instalarse sus funciones (incluye "
		   "el reconocimiento de texto). Después vuelve a intentarlo."_s;
}

LecturaFoto leerFoto(const QString &ruta, const QString &idioma)
{
	LecturaFoto r;
	QString conQue = idioma;
	if (conQue.isEmpty()) {
		r.otros = idiomasDeLectura();
		conQue = idiomaEspanol(r.otros);
		if (conQue.isEmpty()) {
			r.faltaEspanol = true;
			r.error = ayudaDeIdioma();
			return r;
		}
	}
	QImageReader lector(ruta);
	// La foto de un teléfono viene de lado y lo dice aparte.
	lector.setAutoTransform(true);
	QSize tamano = lector.size();
	if (tamano.isValid() && std::max(tamano.width(), tamano.height()) > ladoMaximo)
		lector.setScaledSize(tamano.scaled(ladoMaximo, ladoMaximo, Qt::KeepAspectRatio));
	QImage foto = lector.read();
	if (foto.isNull()) {
		r.error = u"No se pudo abrir la foto: %1."_s.arg(lector.errorString());
		return r;
	}
	if (std::max(foto.width(), foto.height()) < ladoMinimo)
		foto = foto.scaled(ladoMinimo, ladoMinimo, Qt::KeepAspectRatio, Qt::SmoothTransformation);
	foto = foto.convertToFormat(QImage::Format_RGB32);

	QTemporaryDir carpeta;
	const QString preparada = carpeta.filePath(u"foto.png"_s);
	int mejor = -1;
	// Derecha primero; los cuartos de vuelta solo si así no se entiende nada.
	for (const int giro : {0, 90, 270, 180}) {
		QImage girada = giro ? foto.transformed(QTransform().rotate(giro)) : foto;
		if (const double grados = inclinacionDe(mejorarFoto(girada)); std::abs(grados) >= 0.5) {
			const QImage vuelta = girada.transformed(QTransform().rotate(-grados), Qt::SmoothTransformation)
									  .convertToFormat(QImage::Format_ARGB32_Premultiplied);
			QImage lienzo(vuelta.size(), QImage::Format_RGB32);
			lienzo.fill(Qt::white);
			QPainter(&lienzo).drawImage(0, 0, vuelta);
			girada = lienzo;
		}
		if (!mejorarFoto(girada).save(preparada)) {
			r.error = u"No se pudo preparar la foto en el disco."_s;
			return r;
		}
		const QJsonObject o = ayudante({u"leer"_s, QDir::toNativeSeparators(preparada), conQue}, 45000);
		if (const QString error = o[u"error"_s].toString(); !error.isEmpty()) {
			r.error = error;
			return r;
		}
		QList<LineaLeida> lineas;
		for (const QJsonValue &v : o[u"lineas"_s].toArray()) {
			const QJsonObject l = v.toObject();
			lineas.append({l[u"texto"_s].toString(),
						   QRectF(l[u"x"_s].toDouble(), l[u"y"_s].toDouble(), l[u"ancho"_s].toDouble(),
								  l[u"alto"_s].toDouble())});
		}
		int hallados = 0;
		const int n = puntos(lineas, &hallados);
		if (n > mejor) {
			mejor = n;
			r.imagen = girada;
			r.lineas = lineas;
		}
		if (hallados > 0)
			break;
	}
	if (r.lineas.isEmpty())
		r.error = u"No se encontró texto en la foto."_s;
	return r;
}

LectorFoto::~LectorFoto()
{
	if (hilo_) {
		hilo_->wait();
		delete hilo_;
	}
}

void LectorFoto::leer(const QString &ruta, const QString &idioma, std::function<void(const LecturaFoto &)> listo)
{
	if (hilo_)
		return;
	auto resultado = std::make_shared<LecturaFoto>();
	hilo_ = QThread::create([resultado, ruta, idioma] { *resultado = leerFoto(ruta, idioma); });
	connect(hilo_, &QThread::finished, this, [this, resultado, listo = std::move(listo)] {
		hilo_->wait();
		hilo_->deleteLater();
		hilo_ = nullptr;
		listo(*resultado);
	});
	hilo_->start();
}
