#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif

#ifndef SERVER_H
#define SERVER_H

#include <netdb.h>
#include <ifaddrs.h>
#include "rdtProtocol.h"
#include "ipk-rdt.h"

typedef struct serverSockets{
    int ipv4Socket;
    int ipv6Socket;
}serverSockets;

int initAndBindSocket(struct addrinfo *address, int *sock, int *family);

int initServerSockets(char *address, int port, serverSockets * sockets);

int handleSynPacket(int socket, peerContext *ctx);

int waitForSYN(serverSockets *sockets, peerContext *ctx);

int establisheConnection(serverSockets *sockets, peerContext *ctx);

int writeDataAndSendAck(peerContext *ctx,rdtPacket *packet,uint32_t *expectedSeqNumber,FILE* output);

int connectionTeardown(peerContext *ctx);

int receiveDataAndEndConnection(peerContext *ctx,FILE* output);

void serverCleanup(serverSockets *sockets);

int runServer(char* address,int port, int timeout, FILE* output);

#endif