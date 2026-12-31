#include "firma.h"

#include <QCryptographicHash>

#include <windows.h>
#include <bcrypt.h>

bool firmaValida(const QByteArray &datos, const QByteArray &firmaBase64, const QByteArray &claveBase64)
{
	const QByteArray clave = QByteArray::fromBase64(claveBase64.trimmed());
	QByteArray firma = QByteArray::fromBase64(firmaBase64.trimmed());
	if (clave.size() != 64 || firma.size() != 64)
		return false;
	const BCRYPT_ECCKEY_BLOB cabecera{BCRYPT_ECDSA_PUBLIC_P256_MAGIC, 32};
	QByteArray blob(reinterpret_cast<const char *>(&cabecera), sizeof(cabecera));
	blob += clave;
	QByteArray huella = QCryptographicHash::hash(datos, QCryptographicHash::Sha256);

	BCRYPT_ALG_HANDLE algoritmo = nullptr;
	BCRYPT_KEY_HANDLE llave = nullptr;
	const bool bien =
		BCryptOpenAlgorithmProvider(&algoritmo, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) >= 0 &&
		BCryptImportKeyPair(algoritmo, nullptr, BCRYPT_ECCPUBLIC_BLOB, &llave, reinterpret_cast<PUCHAR>(blob.data()),
							ULONG(blob.size()), 0) >= 0 &&
		BCryptVerifySignature(llave, nullptr, reinterpret_cast<PUCHAR>(huella.data()), ULONG(huella.size()),
							  reinterpret_cast<PUCHAR>(firma.data()), ULONG(firma.size()), 0) >= 0;
	if (llave)
		BCryptDestroyKey(llave);
	if (algoritmo)
		BCryptCloseAlgorithmProvider(algoritmo, 0);
	return bien;
}
