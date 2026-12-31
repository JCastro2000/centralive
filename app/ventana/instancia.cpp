#include "instancia.h"

#include <QCryptographicHash>
#include <QDir>
#include <QLocalSocket>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

using namespace Qt::StringLiterals;

Instancia::Instancia(const QString &configuracion)
{
	const QString carpeta = QDir(configuracion).absolutePath();
	QDir().mkpath(carpeta);
	const QString nombre =
		u"Transmision-"_s +
		QString::fromLatin1(QCryptographicHash::hash(carpeta.toLower().toUtf8(), QCryptographicHash::Sha1).toHex());

	cerrojo_ = std::make_unique<QLockFile>(carpeta + u"/en uso.bloqueo"_s);
	// Solo está anticuado si su proceso ya no existe.
	cerrojo_->setStaleLockTime(0);
	principal_ = cerrojo_->tryLock(100);
	if (!principal_) {
		// Solo quien tiene el primer plano puede cederlo.
		AllowSetForegroundWindow(ASFW_ANY);
		QLocalSocket aviso;
		aviso.connectToServer(nombre);
		if (aviso.waitForConnected(2000)) {
			aviso.write("frente");
			aviso.waitForBytesWritten(1000);
			aviso.disconnectFromServer();
		}
		return;
	}
	QObject::connect(&servidor_, &QLocalServer::newConnection, &servidor_, [this] {
		while (QLocalSocket *otra = servidor_.nextPendingConnection()) {
			otra->deleteLater();
			if (alLlamar)
				alLlamar();
		}
	});
	servidor_.listen(nombre);
}
