#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif

#include <string.h>
#include <stdlib.h>
#include <poll.h>
#include <unistd.h>
#include "client.h"
#include "error.h"
#include "tools.h"

struct timespec globalTimer;

int initClientSockets(sa_family_t family, peerContext *ctx){
    if(family==AF_INET){
        ctx->sendSocket=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
        if(ctx->sendSocket < 0){
            fprintf(stderr,"Error: client UDP IPv4 socket init failed\n");
            return GENERAL_ERROR;
        }
    }
    else if(family==AF_INET6){
        ctx->sendSocket=socket(AF_INET6,SOCK_DGRAM,IPPROTO_UDP);
        if(ctx->sendSocket < 0){
            fprintf(stderr,"Error: client UDP IPv6 socket init failed\n");
            return GENERAL_ERROR;
        }
    }
    else{
        fprintf(stderr,"Error: client unsupported family type\n");
        return GENERAL_ERROR;
    }
    return STATUS_OK;
}

int handshake(peerContext *ctx){
    char sendPacket[MAX_PACKET_SIZE];
    //fill SYN packet
    int rc = fillPacket(ctx,sendPacket,RDT_SYN,0,0,NULL,0);
    if(rc!=STATUS_OK) return rc;
    
    clock_gettime(CLOCK_MONOTONIC,&globalTimer);
    //send SYN packet and wait for SYN_ACK
    rc = doHandshakeStep(sendPacket,ctx,RDT_SYN_ACK,0,&globalTimer);
    if(rc!=STATUS_OK) return rc;
    
    //send ACK 5 times to complete connection establishment
    //it is send 5 times, because client does not get answer
    memset(sendPacket,0,sizeof(sendPacket));
    rc = fillPacket(ctx,sendPacket,RDT_ACK,0,0,NULL,0);
    if(rc!=STATUS_OK) return rc;

    for(int i =0;i<5;i++){
        ssize_t sentLen = sendto(ctx->sendSocket, sendPacket, HEADER_LEN_BYTES,
                             0, (struct sockaddr*)&ctx->dstAddr,ctx->dstAddrLen);
        if(sentLen<0 || sentLen != HEADER_LEN_BYTES){
            fprintf(stderr,"Error: client sendto failed\n");
            return GENERAL_ERROR;
        }
        if(i!=2)usleep(20000);
    }
    
    return STATUS_OK;
}

int fillAndSendWindow(sendContext *sender, FILE* input, bool* eof,timer *t){
    while(sender->nextSeqNumber < sender->lastNotAckedPacket + WINDOW_CAPACITY && !*eof){
        char data[MAX_DATA_SIZE];
        //read data from file
        size_t readLen = fread(data,1,MAX_DATA_SIZE,input);
        if(readLen==0 && feof(input)){
            *eof = true;
            return STATUS_OK;
        }
        if(readLen==0 && ferror(input)){
            fprintf(stderr,"Error: client fread failed\n");
            return GENERAL_ERROR;
        }   

        int windowIndex = sender->nextSeqNumber % WINDOW_CAPACITY;
        windowPacket *packet =&sender->windowPackets[windowIndex];
        //fill RDT protocol packet
        int rc=fillPacket(sender->ctx,packet->packet,RDT_DATA,sender->nextSeqNumber,0,data,(uint16_t)readLen);
        if(rc!=STATUS_OK) return rc;
        packet->seqNumber=sender->nextSeqNumber;
        packet->packetLength = HEADER_LEN_BYTES+readLen;
        packet->hasValidData=true;
        //send packet
        ssize_t sentLen = sendto(sender->ctx->sendSocket,packet->packet,packet->packetLength,0,(struct sockaddr *)&sender->ctx->dstAddr,sender->ctx->dstAddrLen);
        if(sentLen<0 || sentLen!=(ssize_t)packet->packetLength){
            fprintf(stderr,"Error: client sendto failed\n");
            return GENERAL_ERROR;
        }
        //start timer for the first send packet of the window
        if(!t->isRunning){
            t->isRunning = true;
            clock_gettime(CLOCK_MONOTONIC,&t->start);
        }
        sender->nextSeqNumber+=1;
    }
    return STATUS_OK;
}

int recvDataAck(sendContext *sender, rdtPacket *packet, int timeout, bool *gotack){
    //init non-blocking receiver
    struct pollfd receiver;
    receiver.fd = sender->ctx->sendSocket;
    receiver.events=POLLIN;
    receiver.revents = 0;
    //receive
    int rc = poll(&receiver,1,timeout);
    if(rc<0){
        fprintf(stderr,"Error: client poll failed\n");
        return GENERAL_ERROR;
    }
    if(rc==0) return STATUS_OK;
    //eval received packet
    struct sockaddr_storage srcAddr;
    socklen_t srcAddrLen=sizeof(srcAddr);
    rc=evalPacket(sender->ctx->sendSocket,packet,&srcAddr,&srcAddrLen);
    //check if the received packet is expected ACK for sent data packet
    if(rc!=STATUS_OK) return rc;
    if(!packet->isValid) return STATUS_OK;
    if(packet->flag!=RDT_ACK) return STATUS_OK;
    if(packet->connectionID!=sender->ctx->connectionID) return STATUS_OK;
    if(!isSamePeer(&srcAddr,&sender->ctx->dstAddr)) return STATUS_OK;
    if(packet->ackNumber < sender->lastNotAckedPacket) return STATUS_OK;
    if(packet->ackNumber >= sender->nextSeqNumber) return STATUS_OK;
    //valid ACK
    *gotack = true;
    return STATUS_OK;
}

void updateWindowStructure(rdtPacket *ackPacket, sendContext *sender, timer *t){
    if(ackPacket->ackNumber >= sender->lastNotAckedPacket){
        uint32_t old = sender->lastNotAckedPacket;
        //update last not acked sequence number
        sender->lastNotAckedPacket = ackPacket->ackNumber+1;
        //remove acked packets from window
        while(old!=sender->lastNotAckedPacket){
            int index = old % WINDOW_CAPACITY;
            sender->windowPackets[index].hasValidData = false;
            old++;
        }
        //end timer if all packets in window are acked
        if(sender->lastNotAckedPacket==sender->nextSeqNumber) t->isRunning=false;
        //restart clock
        else{
            t->isRunning=true;
            clock_gettime(CLOCK_MONOTONIC,&t->start);
        }
    }
}

int resendWindow(sendContext *sender,timer *t){
    //init indexer in window array
    int windowIndex = sender->lastNotAckedPacket % WINDOW_CAPACITY;
    uint32_t expectedSeqNumber = sender->lastNotAckedPacket;

    while(expectedSeqNumber < sender->nextSeqNumber){
        windowPacket *packet = &sender->windowPackets[windowIndex];
        //check if window contains valid data 
        if(packet->hasValidData==false || packet->seqNumber != expectedSeqNumber){
            fprintf(stderr,"Error: client window contains invalid packet\n");
            return GENERAL_ERROR;
        }
        //resend packet
        ssize_t sentLen = sendto(sender->ctx->sendSocket,packet->packet,packet->packetLength,0,(struct sockaddr *)&sender->ctx->dstAddr,sender->ctx->dstAddrLen);
        if (sentLen < 0 || sentLen != (ssize_t)packet->packetLength) {
            fprintf(stderr, "Error: client sendto failed\n");
            return GENERAL_ERROR;
        }
        //next index in window
        windowIndex = (windowIndex+1) % WINDOW_CAPACITY;
        expectedSeqNumber++;
    }
    t->isRunning=true;
    clock_gettime(CLOCK_MONOTONIC,&t->start);
    return STATUS_OK;
}

int sendData(peerContext *ctx, FILE* input){
    //init context
    sendContext sender;
    memset(&sender,0,sizeof(sender));
    sender.ctx=ctx;
    sender.lastNotAckedPacket = 1;
    sender.nextSeqNumber = 1;
    sender.windowSize = WINDOW_CAPACITY;
    //helper variables
    bool reachedEndOfFile = false;
    timer resendTimer = {.isRunning=false};

    int resendTimeouMs = sender.ctx->timeout*1000/7-20;
    if(resendTimeouMs<100) resendTimeouMs=100;
    //progress timer start
    clock_gettime(CLOCK_MONOTONIC,&globalTimer);


    //send data while not end of file AND all packets arent acked 
    while(!(reachedEndOfFile && sender.lastNotAckedPacket==sender.nextSeqNumber)){
        if(interruption){
            fprintf(stderr,"Error: user interruption\n");
            return SIG_ERROR;
        }
        //fill and send window
        int rc = fillAndSendWindow(&sender,input,&reachedEndOfFile,&resendTimer);
        if(rc!=STATUS_OK) return rc;
        //empty input
        if (reachedEndOfFile && sender.lastNotAckedPacket == sender.nextSeqNumber)break;
        
        long resendTimeLeft = resendTimeouMs;
        if(resendTimer.isRunning) resendTimeLeft = computeTimeLeftMs(resendTimer.start, resendTimeouMs);
        //receive packet
        rdtPacket ackPacket;
        bool hasAck=false;
        rc = recvDataAck(&sender,&ackPacket,resendTimeLeft,&hasAck);
        if(rc!=STATUS_OK) return rc; 

        //if received packet is ack, then update window and timer
        if(hasAck){
            updateWindowStructure(&ackPacket,&sender,&resendTimer);
            //reset progress timer
            clock_gettime(CLOCK_MONOTONIC,&globalTimer);
            continue;
        }

        if(computeTimeLeftMs(globalTimer,sender.ctx->timeout*1000)<=0){
            fprintf(stderr,"Error: client no progress was made in %d seconds",sender.ctx->timeout);
            return NO_PROGRESS;

        }

        if(resendTimer.isRunning){
            resendTimeLeft = computeTimeLeftMs(resendTimer.start,resendTimeouMs);
            if(resendTimeLeft<=0){
                rc = resendWindow(&sender,&resendTimer);
                if(rc!=STATUS_OK) return rc;
            }
        }
    }
    return STATUS_OK;

}

int executeDataTransfer(peerContext *ctx,FILE* input){
    //make handshake -> send SYN and get ACK if successul
    int rc= handshake(ctx);
    if(rc!=STATUS_OK) return rc;

    //send all DATA packets
    rc = sendData(ctx,input);
    if(rc!=STATUS_OK) return rc;

    //send RDT_FIN and receive FIN_ACK
    char finPacketBuff[MAX_PACKET_SIZE];
    rc = fillPacket(ctx,finPacketBuff,RDT_FIN,0,0,NULL,0);
    if(rc!=STATUS_OK) return rc;

    return doHandshakeStep(finPacketBuff,ctx,RDT_FIN_ACK,0,&globalTimer);
    
}

void cleanup(int socket, struct addrinfo *info){
    if(socket>=0) close(socket);
    freeaddrinfo(info);
}

int runClient(char* address,int port, int timeout, FILE* input){
    //DNS resolution of host name
    struct addrinfo *hostAddr;
    int rc=dnsResolveAddress(address,&hostAddr,port,0);
    if(rc!=STATUS_OK) return rc;

    peerContext context={.family=hostAddr->ai_family,
                           .sendSocket=-1,
                           .timeout=timeout,
                           .dstAddrLen=hostAddr->ai_addrlen,
                           .connectionID=(uint16_t)rand(),
                           .packetNumber=0};

    memset(&context.dstAddr, 0, sizeof(context.dstAddr));
    memcpy(&context.dstAddr, hostAddr->ai_addr, hostAddr->ai_addrlen);

    rc=initClientSockets(hostAddr->ai_family,&context);
    if(rc!=STATUS_OK){cleanup(context.sendSocket,hostAddr);return rc;}
    
    rc= executeDataTransfer(&context,input);

    cleanup(context.sendSocket,hostAddr);
    return rc;
}