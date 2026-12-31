#include "clave.h"

#include <QFile>
#include <QSaveFile>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincrypt.h>

using namespace Qt::StringLiterals;

QString guardarClave(const QString &ruta, const QString &clave)
{
	if (clave.isEmpty()) {
		if (QFile::exists(ruta) && !QFile::remove(ruta))
			return u"No se pudo borrar la clave guardada."_s;
		return {};
	}
	QByteArray datos = clave.toUtf8();
	DATA_BLOB entra = {DWORD(datos.size()), reinterpret_cast<BYTE *>(datos.data())};
	DATA_BLOB sale = {};
	if (!CryptProtectData(&entra, L"Transmision", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &sale))
		return u"Windows no pudo cifrar la clave."_s;
	QSaveFile archivo(ruta);
	const bool bien = archivo.open(QIODevice::WriteOnly) &&
					  archivo.write(reinterpret_cast<const char *>(sale.pbData), sale.cbData) == sale.cbData &&
					  archivo.commit();
	LocalFree(sale.pbData);
	SecureZeroMemory(datos.data(), datos.size());
	return bien ? QString() : u"No se pudo guardar la clave."_s;
}

QString leerClave(const QString &ruta, bool *ilegible)
{
	if (ilegible)
		*ilegible = QFile::exists(ruta);
	QFile archivo(ruta);
	if (!archivo.open(QIODevice::ReadOnly))
		return {};
	QByteArray datos = archivo.readAll();
	DATA_BLOB entra = {DWORD(datos.size()), reinterpret_cast<BYTE *>(datos.data())};
	DATA_BLOB sale = {};
	if (!CryptUnprotectData(&entra, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &sale))
		return {};
	const QString clave = QString::fromUtf8(reinterpret_cast<const char *>(sale.pbData), qsizetype(sale.cbData));
	SecureZeroMemory(sale.pbData, sale.cbData);
	LocalFree(sale.pbData);
	if (ilegible)
		*ilegible = false;
	return clave;
}

QString cifrarTexto(const QString &texto)
{
	if (texto.isEmpty())
		return {};
	QByteArray datos = texto.toUtf8();
	DATA_BLOB entra = {DWORD(datos.size()), reinterpret_cast<BYTE *>(datos.data())};
	DATA_BLOB sale = {};
	if (!CryptProtectData(&entra, L"Transmision", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &sale))
		return {};
	const QByteArray cifrado(reinterpret_cast<const char *>(sale.pbData), qsizetype(sale.cbData));
	LocalFree(sale.pbData);
	SecureZeroMemory(datos.data(), datos.size());
	return QString::fromLatin1(cifrado.toBase64());
}

QString descifrarTexto(const QString &cifrado)
{
	QByteArray datos = QByteArray::fromBase64(cifrado.toLatin1());
	DATA_BLOB entra = {DWORD(datos.size()), reinterpret_cast<BYTE *>(datos.data())};
	DATA_BLOB sale = {};
	if (datos.isEmpty() ||
		!CryptUnprotectData(&entra, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &sale))
		return {};
	const QString texto = QString::fromUtf8(reinterpret_cast<const char *>(sale.pbData), qsizetype(sale.cbData));
	SecureZeroMemory(sale.pbData, sale.cbData);
	LocalFree(sale.pbData);
	return texto;
}
