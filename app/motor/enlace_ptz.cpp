#include "camara.h"

#include <winsock2.h>
#include <mswsock.h>

void seguirEscuchando(qintptr socket)
{
	BOOL avisar = FALSE;
	DWORD nada = 0;
	WSAIoctl(SOCKET(socket), SIO_UDP_CONNRESET, &avisar, sizeof(avisar), nullptr, 0, &nada, nullptr, nullptr);
}
