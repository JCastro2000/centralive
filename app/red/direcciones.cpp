#include "direcciones.h"

#include <QNetworkInterface>
#include <QUrl>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

int puntos(const Red &r)
{
	const QString nombre = r.nombre.toLower();
	static const char *ficticias[] = {"vethernet", "virtual", "vmware",   "hyper-v", "wsl",      "docker",
									  "vpn",       "tailscale", "zerotier", "hamachi", "bluetooth", "loopback"};
	int p = 0;
	for (const char *f : ficticias)
		if (nombre.contains(QLatin1StringView(f)))
			p -= 1000;
	if (r.inalambrica)
		p += 100;
	else if (r.cable)
		p += 80;
	const QString ip = r.ip.toString();
	if (ip.startsWith(u"192.168."_s))
		p += 30;
	else if (ip.startsWith(u"10."_s))
		p += 20;
	else if (r.ip.isInSubnet(QHostAddress(u"172.16.0.0"_s), 12))
		p += 10;
	else
		p -= 50; // Sin dirección de casa (169.254 o pública).
	return p;
}

} // namespace

QList<Red> ordenarRedes(QList<Red> redes)
{
	std::ranges::stable_sort(redes, [](const Red &a, const Red &b) { return puntos(a) > puntos(b); });
	return redes;
}

QList<Red> redesDelEquipo()
{
	QList<Red> redes;
	for (const QNetworkInterface &i : QNetworkInterface::allInterfaces()) {
		const auto marcas = i.flags();
		if (!(marcas & QNetworkInterface::IsUp) || !(marcas & QNetworkInterface::IsRunning) ||
			(marcas & QNetworkInterface::IsLoopBack))
			continue;
		for (const QNetworkAddressEntry &e : i.addressEntries())
			if (e.ip().protocol() == QAbstractSocket::IPv4Protocol && !e.ip().isLinkLocal())
				redes.append({i.humanReadableName(), e.ip(), i.type() == QNetworkInterface::Wifi,
							  i.type() == QNetworkInterface::Ethernet});
	}
	return ordenarRedes(redes);
}

bool direccionPublica(const QHostAddress &ip)
{
	bool es4 = false;
	const quint32 v4 = ip.toIPv4Address(&es4);
	if (es4) {
		static const std::pair<quint32, int> reservadas[] = {
			{0x00000000, 8},  {0x0A000000, 8},  {0x64400000, 10}, {0x7F000000, 8},  {0xA9FE0000, 16},
			{0xAC100000, 12}, {0xC0000000, 24}, {0xC0000200, 24}, {0xC0A80000, 16}, {0xC6120000, 15},
			{0xC6336400, 24}, {0xCB007100, 24}, {0xE0000000, 3},
		};
		for (const auto &[red, bits] : reservadas)
			if ((v4 >> (32 - bits)) == (red >> (32 - bits)))
				return false;
		return true;
	}
	if (ip.protocol() != QAbstractSocket::IPv6Protocol)
		return false;
	// Solo las globales (2000::/3), menos las que esconden una IPv4 (6to4 y Teredo).
	return ip.isInSubnet(QHostAddress(u"2000::"_s), 3) && !ip.isInSubnet(QHostAddress(u"2002::"_s), 16) &&
		   !ip.isInSubnet(QHostAddress(u"2001::"_s), 32) && ip.scopeId().isEmpty();
}

QString motivoDeEnlace(const QString &enlace)
{
	const QString no = u"Ese enlace no vale: tiene que empezar por http:// o https://."_s;
	if (enlace.size() > 2000 || std::ranges::any_of(enlace, [](QChar c) { return c.unicode() <= 32; }))
		return no;
	const QUrl url(enlace, QUrl::StrictMode);
	if (!url.isValid() || (url.scheme() != u"http"_s && url.scheme() != u"https"_s) || url.host().isEmpty())
		return no;
	if (!url.userInfo().isEmpty())
		return u"Ese enlace lleva usuario o clave y no se admite."_s;
	const QString local = u"Ese enlace apunta a un equipo de la red local y no se admite."_s;
	QString host = url.host().toLower();
	while (host.endsWith(u'.'))
		host.chop(1);
	QHostAddress ip;
	if (ip.setAddress(host))
		return direccionPublica(ip) ? QString() : local;
	// Sin punto, o con terminaciones de la casa. Un número suelto («2130706433») también
	// cae aquí.
	if (!host.contains(u'.') || host.endsWith(u".local"_s) || host.endsWith(u".localhost"_s) ||
		host.endsWith(u".lan"_s) || host.endsWith(u".home.arpa"_s) || host.endsWith(u".internal"_s))
		return local;
	// «127.1» o «0x7f.0.0.1»: números que el sistema entendería como dirección.
	const QString ultima = host.section(u'.', -1);
	if (ultima.startsWith(u"0x"_s) || std::ranges::all_of(ultima, [](QChar c) { return c.isDigit(); }))
		return local;
	return {};
}
