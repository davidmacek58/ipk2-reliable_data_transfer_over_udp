#ifndef CLIENT_H
#define CLIENT_H

#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/socket.h>
#include <netdb.h>
#include <ifaddrs.h>
#include "rdtProtocol.h"
#include <sys/types.h>
#include <sys/time.h>
#include <time.h>
#include "ipk-rdt.h"

#define WINDOW_CAPACITY 5



typedef struct{
    uint32_t seqNumber;
    size_t packetLength;
    char packet[MAX_PACKET_SIZE];
    bool hasValidData;
}windowPacket;

typedef struct{
    peerContext *ctx;
    
    uint32_t lastNotAckedPacket;
    uint32_t nextSeqNumber;
    uint32_t windowSize;
    windowPacket windowPackets[WINDOW_CAPACITY];
}sendContext;

typedef struct{
    bool isRunning;
    struct timespec start;
}timer;

int initClientSockets(sa_family_t family, peerContext *ctx);


int handshake(peerContext *ctx);

int fillAndSendWindow(sendContext *sender, FILE* input, bool* eof,timer *t);

int recvDataAck(sendContext *sender, rdtPacket *packet, int timeout, bool *gotack);

void updateWindowStructure(rdtPacket *ackPacket, sendContext *sender, timer *t);

int resendWindow(sendContext *sender,timer *t);

int sendData(peerContext *ctx, FILE* input);

int executeDataTransfer(peerContext *ctx, FILE *input);

void cleanup(int socket, struct addrinfo *info);

int runClient(char* address,int port, int timeout, FILE* input);

#endif