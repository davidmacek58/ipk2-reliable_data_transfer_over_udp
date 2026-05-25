#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif

#include <sys/types.h>
#include <string.h>
#include "error.h"
#include <sys/socket.h>
#include <unistd.h>
#include "tools.h"
#include "server.h"
#include <time.h>

struct timespec progressTimer;

int initAndBindSocket(struct addrinfo *address, int *sock, int *family){
    for(struct addrinfo *a=address;a!=NULL;a=a->ai_next){
        *sock=socket(a->ai_family,a->ai_socktype,a->ai_protocol);
        if(*sock<0)continue;
        *family=a->ai_family;

        if(bind(*sock,a->ai_addr,a->ai_addrlen)==0) return STATUS_OK;
        close(*sock);
        *sock=-1;
    }
    return GENERAL_ERROR;
}

int initServerSockets(char *address, int port, serverSockets * sockets){
    int rc = 0;
    struct addrinfo *addr;
    int sock=-1;
    int family=-1;
    //server address is specified in CLI
    if(address!=NULL){
        //resolve
        rc = dnsResolveAddress(address,&addr,port,AI_PASSIVE);
        if(rc!=STATUS_OK) return rc;

        //try to init and bind socket to resolved addr
        rc = initAndBindSocket(addr,&sock,&family);
        freeaddrinfo(addr);
        if(sock<0){
            fprintf(stderr,"Error: init or bind of a socket failed\n");
            return GENERAL_ERROR;
        }
        //assign socket to structure
        if(family==AF_INET) sockets->ipv4Socket=sock;
        else if(family==AF_INET6) sockets->ipv6Socket=sock;
        else{
            fprintf(stderr,"Error: expected IPv4 or IPv6 family\n");
            close(sock);
            return GENERAL_ERROR;
        }
        
        return STATUS_OK;
    }
    // adress is not specified in the CLI
    //get IPv4 socket
    rc = dnsResolveAddress("0.0.0.0",&addr,port,AI_PASSIVE);
    if(rc==STATUS_OK){
        if(initAndBindSocket(addr, &sock, &family) == STATUS_OK && family == AF_INET){
            sockets->ipv4Socket = sock;}
        freeaddrinfo(addr);
        addr = NULL;
    }
    //get IPv6 socket
    sock = -1;
    family = -1;
    rc = dnsResolveAddress("::",&addr,port,AI_PASSIVE);
    if(rc==STATUS_OK){
        if(initAndBindSocket(addr, &sock, &family) == STATUS_OK && family == AF_INET6){
            sockets->ipv6Socket = sock;}
        freeaddrinfo(addr);
        addr = NULL;
    }
    //no socket was created
    if(sockets->ipv4Socket<0 && sockets->ipv6Socket<0){
        fprintf(stderr,"Error: sockets init or bind failed\n");
        return GENERAL_ERROR;
    }

    return STATUS_OK;

}

int handleSynPacket(int socket, peerContext *ctx){
    rdtPacket packet;
    struct sockaddr_storage srcAddr;
    socklen_t srcAddrLen=sizeof(srcAddr);
    //evaluate if received packet is a RDT protocol packet meant for this program
    int rc = evalPacket(socket, &packet, &srcAddr, &srcAddrLen);
    if(rc != STATUS_OK) return rc;

    if(!packet.isValid) return NO_PACKET;
    if(packet.flag != RDT_SYN) return NO_PACKET;
    //init context on given socket, family, etc...
    ctx->sendSocket = socket;
    ctx->family = srcAddr.ss_family;
    ctx->dstAddrLen = srcAddrLen;
    memcpy(&ctx->dstAddr, &srcAddr, srcAddrLen);
    ctx->connectionID = packet.connectionID;
    ctx->packetNumber = 0;

    return STATUS_OK;
}

int waitForSYN(serverSockets *sockets, peerContext *ctx){
    while(true){
        if(interruption){
            fprintf(stderr,"Error: user interruption\n");
            return SIG_ERROR;
        }

        struct pollfd receivers[2];
        receivers[0].fd=sockets->ipv4Socket;
        if(receivers[0].fd<0)receivers[0].events=0;
        else receivers[0].events=POLLIN;
        receivers[0].revents=0;

        receivers[1].fd=sockets->ipv6Socket;
        if(receivers[1].fd<0)receivers[1].events=0;
        else receivers[1].events=POLLIN;
        receivers[1].revents=0;

        int rc = poll(receivers,2,-1);
        if(rc < 0){
            fprintf(stderr, "Error: poll failed\n");
            return GENERAL_ERROR;
        }

        if(receivers[0].revents & POLLIN){
            rc=handleSynPacket(receivers[0].fd,ctx);
            if(rc!=NO_PACKET) return rc;
        }
        if(receivers[1].revents & POLLIN){
            rc=handleSynPacket(receivers[1].fd,ctx);
            if(rc!=NO_PACKET) return rc;
        }
    }
}

int establisheConnection(serverSockets *sockets, peerContext *ctx){
    //wait for initial SYN packet
    int rc=waitForSYN(sockets,ctx);
    if(rc!=STATUS_OK) return rc;

    //send SYN_ACK
    char synAckPacketBuffer[MAX_PACKET_SIZE];
    rc= fillPacket(ctx,synAckPacketBuffer,RDT_SYN_ACK,0,0,NULL,0);
    if(rc != STATUS_OK) return rc;
    clock_gettime(CLOCK_MONOTONIC,&progressTimer);
    return doHandshakeStep(synAckPacketBuffer,ctx,RDT_ACK,RDT_DATA,&progressTimer);

}

int writeDataAndSendAck(peerContext *ctx,rdtPacket *packet,uint32_t *expectedSeqNumber,FILE* output){
    uint32_t ackNumber;
    //write data if they are new
    if(packet->packetNumber == *expectedSeqNumber){
        size_t writenData = fwrite(packet->data,1,packet->dataLen,output);
        if(writenData!=packet->dataLen) return FILE_ERROR;
        (*expectedSeqNumber)++;
        clock_gettime(CLOCK_MONOTONIC,&progressTimer);
    }
    //send ACK
    ackNumber = *expectedSeqNumber-1;
    char ackPacket[MAX_PACKET_SIZE];
    int rc = fillPacket(ctx,ackPacket,RDT_ACK,0,ackNumber,NULL,0);
    if(rc!=STATUS_OK) return rc;

    ssize_t sentLen = sendto(ctx->sendSocket, ackPacket, HEADER_LEN_BYTES, 0, (struct sockaddr *)&ctx->dstAddr, ctx->dstAddrLen);

    if (sentLen < 0 || sentLen != HEADER_LEN_BYTES){
        fprintf(stderr,"Error: sendto failed\n");
        return GENERAL_ERROR;
    }
    return STATUS_OK;
}

int connectionTeardown(peerContext *ctx){
    char finAckPacketBuffer[MAX_PACKET_SIZE];
    int rc = fillPacket(ctx, finAckPacketBuffer, RDT_FIN_ACK, 0, 0, NULL, 0);
    if (rc != STATUS_OK) return rc;
    //send FIN_ACK five times
    for(int i =0;i<5;i++){
        ssize_t sentLen = sendto(ctx->sendSocket, finAckPacketBuffer, HEADER_LEN_BYTES, 0,(struct sockaddr *)&ctx->dstAddr, ctx->dstAddrLen);
        if (sentLen < 0 || sentLen != HEADER_LEN_BYTES){
            fprintf(stderr,"Error: sendto failed\n");
            return GENERAL_ERROR;
        }
    }
    return STATUS_OK;
}

int receiveDataAndEndConnection(peerContext *ctx,FILE* output){
    uint32_t expectedSeqNumber = 1;
    clock_gettime(CLOCK_MONOTONIC,&progressTimer);

    while(true){
        if(interruption){
            fprintf(stderr,"Error: user interruption\n");
            return SIG_ERROR;
        }
        //check if not timeout
        int timeLeft = computeTimeLeftMs(progressTimer,ctx->timeout * 1000);
        if(timeLeft<=0) return NO_PROGRESS;
        //init receiver
        struct pollfd receiver;
        receiver.fd=ctx->sendSocket;
        receiver.events= POLLIN;
        receiver.revents=0;
        
        int rc = poll(&receiver,1,timeLeft);
        if(rc<0){
            fprintf(stderr,"Error: poll failed\n");
            return GENERAL_ERROR;
        }
        if(rc==0) continue;

        rdtPacket packet;
        struct sockaddr_storage srcAddr;
        socklen_t srcAddrLen = sizeof(srcAddr);
        
        rc = evalPacket(ctx->sendSocket,&packet,&srcAddr,&srcAddrLen);
        if(rc!=STATUS_OK) return rc;


        if(!packet.isValid) continue;
        if(!isSamePeer(&srcAddr,&ctx->dstAddr)) continue;
        if(packet.connectionID!=ctx->connectionID) continue;

        if(packet.flag==RDT_DATA){
            rc = writeDataAndSendAck(ctx,&packet,&expectedSeqNumber,output);
            if(rc!=STATUS_OK) return rc;
        }
        else if(packet.flag==RDT_FIN) return connectionTeardown(ctx);
    }
}

void serverCleanup(serverSockets *sockets){
    if(sockets->ipv4Socket>0){
        close(sockets->ipv4Socket);
        sockets->ipv4Socket=-1;
    }
    if(sockets->ipv6Socket>0){
        close(sockets->ipv6Socket);
        sockets->ipv6Socket=-1;
    }
}

int runServer(char* address,int port, int timeout, FILE* output){
    //init sockets
    serverSockets sockets = {.ipv4Socket=-1,.ipv6Socket=-1};
    peerContext ctx={.connectionID=-1,.dstAddrLen=-1,
        .family=-1,.packetNumber=-1,.sendSocket=-1,.timeout=timeout};
    int rc = initServerSockets(address,port,&sockets);
    if(rc!=STATUS_OK) return rc;

    rc=establisheConnection(&sockets,&ctx);
    if(rc!=STATUS_OK) {serverCleanup(&sockets);return rc;}

    rc=receiveDataAndEndConnection(&ctx,output);

    serverCleanup(&sockets);
    return rc;
}