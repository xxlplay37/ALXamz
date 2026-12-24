#pragma once
// Sockets de Windows avec les noms utilisés par source/weblink.cpp.
#include <winsock2.h>
#include <ws2tcpip.h>
#define poll WSAPoll
#define close(s) closesocket(s)
#define SHUT_WR SD_SEND
#define setsockopt(s, l, o, v, n) (setsockopt)(s, l, o, (const char*)(v), n)
static void blocking(int s) { u_long off = 0; ioctlsocket(s, FIONBIO, &off); }
