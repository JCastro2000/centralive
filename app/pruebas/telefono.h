#pragma once

// Un teléfono de pruebas contra el servidor en 127.0.0.1. Necesita «programa.h» antes.

#include <QJsonDocument>
#include <QTcpSocket>

namespace {

struct Telefono {
	quint16 puerto = 0;
	QByteArray ficha;
	int estado = 0;
	int numero = 0;

	QJsonObject pedir(const QByteArray &metodo, const QByteArray &ruta, const QByteArray &cuerpo = {},
					  const QByteArray &otras = {})
	{
		estado = 0;
		const QByteArray host = "127.0.0.1:" + QByteArray::number(puerto);
		QByteArray p = metodo + ' ' + ruta + " HTTP/1.1\r\nHost: " + host + "\r\n";
		if (metodo == "POST")
			p += "Origin: http://" + host + "\r\nContent-Type: application/json\r\nContent-Length: " +
				 QByteArray::number(cuerpo.size()) + "\r\n";
		if (!ficha.isEmpty())
			p += "Cookie: sesion=" + ficha + "\r\n";
		QTcpSocket s;
		s.connectToHost(QHostAddress::LocalHost, puerto);
		if (!llega([&] { return s.state() == QAbstractSocket::ConnectedState; }))
			return {};
		s.write(p + otras + "\r\n" + cuerpo);
		// La ventana contesta mientras se espera: el servidor no la bloquea ni ella a él.
		QByteArray todo;
		llega([&] {
			todo += s.readAll();
			return s.state() == QAbstractSocket::UnconnectedState;
		}, 8000);
		todo += s.readAll();
		estado = todo.mid(9, 3).toInt();
		const int i = int(todo.indexOf("sesion="));
		if (ruta == "/api/entrar" && i >= 0)
			ficha = todo.mid(i + 7, 64);
		return QJsonDocument::fromJson(todo.mid(todo.indexOf("\r\n\r\n") + 4)).object();
	}
	bool entrar(const QString &clave, const char *nombre)
	{
		pedir("POST", "/api/entrar",
			  QJsonDocument(QJsonObject{{u"clave"_s, clave}, {u"nombre"_s, QString::fromUtf8(nombre)}}).toJson());
		return estado == 200;
	}
	QJsonObject orden(const char *nombre, const QJsonObject &datos = {})
	{
		return pedir("POST", "/api/orden",
					 QJsonDocument(QJsonObject{{u"id"_s, QString::number(++numero)},
											   {u"orden"_s, QString::fromLatin1(nombre)},
											   {u"datos"_s, datos}})
						 .toJson(QJsonDocument::Compact));
	}
};

} // namespace
