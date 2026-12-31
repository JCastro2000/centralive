#pragma once

#include <QProcess>
#include <QString>
#include <QStringList>

#include <atomic>

// Convierte en otro programa (convertir_pdf.exe) cada lámina de un PDF en una imagen
// que cabe en 1920x1080. Va aparte porque el lector de PDF de Windows puede tumbar al
// cerrarse al proceso que lo usa, y eso no puede pasarle a una transmisión. Un .ppt o
// .pptx pasa antes a PDF con convertir_oficina.exe (PowerPoint o LibreOffice).
class ConversionPdf {
public:
	// «carpeta» es donde se guardan las conversiones; cada archivo tiene la suya.
	ConversionPdf(const QString &pdf, const QString &carpeta);
	~ConversionPdf();

	// 0 mientras no se sepa.
	int laminas() const;
	// La imagen de esa lámina, desde 0. El archivo existe cuando ya está convertida.
	QString lamina(int indice) const;
	bool terminada() const { return !quedaPdf_ && proceso_.state() == QProcess::NotRunning; }
	// Vacío si no ha fallado.
	QString error() const;

	// El que pasa las presentaciones a PDF. Las pruebas ponen uno fingido: el de verdad
	// abre PowerPoint.
	static QString programaOficina;

	// Borra, de «carpeta», las conversiones que llevan más de 30 días sin usarse y no son
	// de ninguno de «enUso». Nunca toca nada fuera de ella.
	static void limpiar(const QString &carpeta, const QStringList &enUso, const std::atomic<bool> &parar);

private:
	static QString nombreDe(const QString &pdf);
	void leerPdf(const QString &pdf);
	// Se está pasando a PDF y falta convertir las láminas.
	bool quedaPdf_ = false;
	QString falta_;
	QString carpeta_;
	mutable int laminas_ = 0;
	QProcess proceso_;
};
