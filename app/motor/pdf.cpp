#include "pdf.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

using namespace Qt::StringLiterals;

namespace {

// La fecha de este archivo dice cuándo se usó la conversión por última vez.
void marcarUso(const QString &carpeta)
{
	QFile uso(carpeta + u"/uso"_s);
	if (uso.open(QIODevice::WriteOnly))
		uso.write("1");
}

// Un enlace o una unión llevan a otro sitio: no se entra.
bool esEnlace(const QString &ruta)
{
	const DWORD atributos = GetFileAttributesW(reinterpret_cast<const wchar_t *>(
		QDir::toNativeSeparators(ruta).utf16()));
	return atributos == INVALID_FILE_ATTRIBUTES || (atributos & FILE_ATTRIBUTE_REPARSE_POINT);
}

} // namespace

QString ConversionPdf::programaOficina;

QString ConversionPdf::nombreDe(const QString &pdf)
{
	const QFileInfo info(pdf);
	const QString huella =
		u"%1|%2|%3"_s.arg(info.absoluteFilePath()).arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());
	return QString::fromLatin1(QCryptographicHash::hash(huella.toUtf8(), QCryptographicHash::Sha1).toHex());
}

void ConversionPdf::limpiar(const QString &carpeta, const QStringList &enUso, const std::atomic<bool> &parar)
{
	if (esEnlace(carpeta))
		return;
	QStringList usados;
	for (const QString &pdf : enUso)
		usados.append(nombreDe(pdf));
	static const QRegularExpression huella(u"^[0-9a-f]{40}$"_s);
	static const QRegularExpression propio(
		u"^((total|error|uso|[0-9]{4}\\.png)(\\.parte)?|presentacion\\.pdf|parcial\\.pdf|copia\\.pptx?)$"_s);
	const QDateTime limite = QDateTime::currentDateTime().addDays(-30);
	const QDir raiz(carpeta);
	for (const QString &nombre : raiz.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden)) {
		if (parar)
			return;
		const QString suya = raiz.filePath(nombre);
		if (!huella.match(nombre).hasMatch() || esEnlace(suya))
			continue;
		if (usados.contains(nombre)) {
			marcarUso(suya);
			continue;
		}
		const QFileInfo uso(suya + u"/uso"_s);
		if ((uso.exists() ? uso : QFileInfo(suya)).lastModified() > limite)
			continue;
		// Solo los archivos que escribe la conversión, sin bajar a otras carpetas. Si hay
		// algo más, la carpeta se queda.
		const QDir dentro(suya);
		for (const QString &archivo : dentro.entryList(QDir::Files | QDir::Hidden | QDir::System))
			if (propio.match(archivo).hasMatch() && !esEnlace(dentro.filePath(archivo)))
				QFile::remove(dentro.filePath(archivo));
		raiz.rmdir(nombre);
	}
}

ConversionPdf::ConversionPdf(const QString &pdf, const QString &carpeta)
{
	const QString ruta = QFileInfo(pdf).absoluteFilePath();
	carpeta_ = carpeta + u'/' + nombreDe(pdf);
	QDir().mkpath(carpeta_);
	marcarUso(carpeta_);
	QFile::remove(carpeta_ + u"/error"_s);
	proceso_.setCreateProcessArgumentsModifier(
		[](QProcess::CreateProcessArguments *a) { a->flags |= CREATE_NO_WINDOW; });
	const QString convertida = carpeta_ + u"/presentacion.pdf"_s;
	if (!ruta.endsWith(u".ppt"_s, Qt::CaseInsensitive) && !ruta.endsWith(u".pptx"_s, Qt::CaseInsensitive)) {
		leerPdf(ruta);
	} else if (QFile::exists(convertida)) {
		leerPdf(convertida);
	} else {
		quedaPdf_ = true;
		falta_ = u"convertir_oficina.exe"_s;
		QObject::connect(&proceso_, &QProcess::finished, &proceso_,
						 [this, convertida](int codigo, QProcess::ExitStatus estado) {
							 if (!quedaPdf_)
								 return;
							 quedaPdf_ = false;
							 if (estado == QProcess::NormalExit && codigo == 0 && QFile::exists(convertida))
								 leerPdf(convertida);
						 });
		proceso_.start(programaOficina.isEmpty()
						   ? QCoreApplication::applicationDirPath() + u"/convertir_oficina.exe"_s
						   : programaOficina,
					   {QDir::toNativeSeparators(ruta), QDir::toNativeSeparators(carpeta_)});
	}
}

void ConversionPdf::leerPdf(const QString &pdf)
{
	falta_ = u"convertir_pdf.exe"_s;
	proceso_.start(QCoreApplication::applicationDirPath() + u"/convertir_pdf.exe"_s,
				   {QDir::toNativeSeparators(pdf), carpeta_});
}

ConversionPdf::~ConversionPdf()
{
	quedaPdf_ = false;
	proceso_.disconnect();
	// Solo se corta el proceso que se abrió aquí.
	if (!terminada()) {
		proceso_.kill();
		proceso_.waitForFinished(3000);
	}
}

int ConversionPdf::laminas() const
{
	if (!laminas_) {
		QFile total(carpeta_ + u"/total"_s);
		if (total.open(QIODevice::ReadOnly))
			laminas_ = total.readAll().toInt();
	}
	return laminas_;
}

QString ConversionPdf::lamina(int indice) const
{
	return u"%1/%2.png"_s.arg(carpeta_).arg(indice + 1, 4, 10, u'0');
}

QString ConversionPdf::error() const
{
	QFile archivo(carpeta_ + u"/error"_s);
	if (archivo.open(QIODevice::ReadOnly))
		return QString::fromUtf8(archivo.readAll());
	if (proceso_.error() == QProcess::FailedToStart)
		return u"falta %1"_s.arg(falta_);
	if (terminada() && !laminas())
		return u"no se pudo leer el archivo"_s;
	return {};
}
