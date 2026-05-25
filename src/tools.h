#ifndef TOOLS_H
#define TOOLS_H

#include <netdb.h>
#include "rdtProtocol.h"
#include "ipk-rdt.h"

long computeTimeLeftMs(struct timespec start, long timeoutMs);

int doHandshakeStep(char sendPacket[MAX_PACKET_SIZE],peerContext *ctx, int packetFlag1, int packetFlag2, struct timespec *progressTimer);

int dnsResolveAddress(char* hostName, struct addrinfo **hostAddresses, int port,int flag);

void parseRcvdPacketHeader(char *data, rdtPacket *packet);

int fillPacket(peerContext *ctx, char* packetBuffer,uint16_t flagg,uint32_t seqNumber,uint32_t ackNum, const void* data, uint16_t dataLength);

int evalPacket(int socket, rdtPacket *packet, struct sockaddr_storage *srcAddr, socklen_t * srcAddrLen);

bool isSamePeer(const struct sockaddr_storage *a, const struct sockaddr_storage *b);

int receiveResponse(peerContext *ctx, rdtPacket *packet, uint16_t expectedFlag1, uint16_t expectedFlag2, int timeLeft);

#endif