#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif

#include <netdb.h>
#include <ifaddrs.h>
#include "error.h"
#include <stdio.h>
#include "tools.h"
#include <string.h>
#include <sys/time.h>
#include <time.h>

long computeTimeLeftMs(struct timespec start, long timeoutMs){
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC,&now);
    long timeLeft = timeoutMs - (long)((now.tv_sec - start.tv_sec)*1000 + (now.tv_nsec-start.tv_nsec)/1000000);
    if(timeLeft<0) timeLeft=0;
    return timeLeft;
}

int doHandshakeStep(char sendPacket[MAX_PACKET_SIZE],peerContext *ctx, int packetFlag1, int packetFlag2, struct timespec *progressTimer){
    rdtPacket packet;
    clock_gettime(CLOCK_MONOTONIC,progressTimer);
    int timeLeft= computeTimeLeftMs(*progressTimer,ctx->timeout*1000);
    bool gotSynAck = false;
    //send packet and wait for the answer 3 times in timeout time range
    while(timeLeft>0){
        //send SYN packet
        ssize_t sentLen = sendto(ctx->sendSocket, sendPacket, HEADER_LEN_BYTES,
                             0, (struct sockaddr*)&ctx->dstAddr,ctx->dstAddrLen);
        if(sentLen<0 || sentLen != HEADER_LEN_BYTES){
            fprintf(stderr,"Error: sendto failed\n");
            return GENERAL_ERROR;
        }

        //compute timeout-> -20 is a reserve for working everything alrigth
        int timeout = ctx->timeout*1000/7-20;
        if(timeout<100)timeout=100;
        //wait for SYN_ACK packet from server
        int rc=receiveResponse(ctx,&packet,packetFlag1,packetFlag2,timeout);
        if(rc==STATUS_OK) {gotSynAck=true; break;}
        if(rc!=STATUS_OK && rc!= NO_RESPONSE_ERROR) return rc;


        timeLeft=computeTimeLeftMs(*progressTimer,ctx->timeout*1000);
    }
    if(!gotSynAck){
        fprintf(stderr,"Error: no progress made, timed out");
        return NO_PROGRESS;
    }
    return STATUS_OK;
}

int dnsResolveAddress(char* hostName, struct addrinfo **hostAddresses, int port,int flag){
    char portString[6];
    snprintf(portString, sizeof(portString), "%d", port);
    //set default values in structure
    struct addrinfo hints;
    memset(&hints,0,sizeof(hints));
    //get IPv4s and IPv6s
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol=IPPROTO_UDP;
    hints.ai_flags=flag;

    //send DNS request
    if (getaddrinfo(hostName,portString, &hints, hostAddresses)) {
        fprintf(stderr, "Error: getaddrinfo faield\n");
        return GENERAL_ERROR;
    }
    return STATUS_OK;
}

void parseRcvdPacketHeader(char *data, rdtPacket *packet){
    uint16_t tmp16;
    uint32_t tmp32;
    memcpy(&tmp16, data, sizeof(tmp16));
    packet->protocolID = ntohs(tmp16);

    memcpy(&tmp16, data + 2, sizeof(tmp16));
    packet->flag = ntohs(tmp16);

    memcpy(&tmp16, data + 4, sizeof(tmp16));
    packet->connectionID = ntohs(tmp16);

    memcpy(&tmp32, data + 6, sizeof(tmp32));
    packet->packetNumber = ntohl(tmp32);

    memcpy(&tmp32, data + 10, sizeof(tmp32));
    packet->ackNumber = ntohl(tmp32);

    memcpy(&tmp16, data + 14, sizeof(tmp16));
    packet->dataLen = ntohs(tmp16);

    memcpy(&tmp16, data + 16, sizeof(tmp16));
    packet->checksum = ntohs(tmp16);
}

int fillPacket(peerContext *ctx, char* packetBuffer,uint16_t flagg,uint32_t seqNumber,uint32_t ackNum, const void* data, uint16_t dataLength){
    if(!ctx || !packetBuffer){
        fprintf(stderr,"Error: context or packetBuffer is NULL\n");
        return GENERAL_ERROR;
    }

    if(dataLength>MAX_DATA_SIZE){
        fprintf(stderr,"Error: max data size is %d B",MAX_DATA_SIZE);
        return MESSAGE_TOO_LONG_ERROR;
    }

    if(dataLength>0 && data==NULL){
        fprintf(stderr,"Error: unexpected data NULL pointer\n");
        return GENERAL_ERROR;
    }

    uint16_t protocolID = htons(RDT_PROTOCOL_ID);
    uint16_t flag = htons(flagg);
    uint16_t connectionID = htons(ctx->connectionID);
    uint32_t  packetNumber = htonl(seqNumber);
    uint32_t ackNumber = htonl(ackNum);
    uint16_t dataLen = htons(dataLength);
    uint16_t checksum=0;

    memcpy(packetBuffer, &protocolID, sizeof(protocolID));
    memcpy(packetBuffer + 2, &flag, sizeof(flag));
    memcpy(packetBuffer + 4, &connectionID, sizeof(connectionID));
    memcpy(packetBuffer + 6, &packetNumber, sizeof(packetNumber));
    memcpy(packetBuffer + 10, &ackNumber, sizeof(ackNumber));
    memcpy(packetBuffer + 14, &dataLen, sizeof(dataLen));
    memcpy(packetBuffer + 16, &checksum, sizeof(checksum));
    if(dataLength>0){
        memcpy(packetBuffer + HEADER_LEN_BYTES, data,dataLength);
    }

    checksum = calculateChecksum((uint16_t*)packetBuffer,HEADER_LEN_BYTES+dataLength);
    checksum = htons(checksum);
    memcpy(packetBuffer + 16, &checksum, sizeof(checksum));

    return STATUS_OK;
}

int evalPacket(int socket, rdtPacket *packet, struct sockaddr_storage *srcAddr, socklen_t * srcAddrLen){
    char rawPacket[MAX_PACKET_SIZE];
    memset(packet, 0, sizeof(*packet));
    packet->isValid=false;
    //store received data to receivedPacket buffer
    ssize_t recvLen = recvfrom(socket,rawPacket,sizeof(rawPacket),
                                0,(struct sockaddr*)srcAddr,srcAddrLen);

    if(recvLen < 0){
        fprintf(stderr,"Error: recvdFrom failed\n");
        return GENERAL_ERROR;
    }
    
    //check if packet could be RDT protocol packet
    if(recvLen>=HEADER_LEN_BYTES){
        //check if packet is not malformed
        parseRcvdPacketHeader(rawPacket,packet);

        if(packet->dataLen>MAX_DATA_SIZE)return STATUS_OK;
        if(HEADER_LEN_BYTES + packet->dataLen!=recvLen) return STATUS_OK;

        uint16_t packetChecksum = packet->checksum;
        rawPacket[16]=0;
        rawPacket[17]=0;

        uint16_t checksum = calculateChecksum((uint16_t*)rawPacket,recvLen);

        if(checksum==packetChecksum){
            //check protocolID
            if(packet->protocolID== RDT_PROTOCOL_ID){
                if(packet->dataLen>0){
                    memcpy(packet->data, rawPacket + HEADER_LEN_BYTES, packet->dataLen);
                }
                packet->isValid=true;
                return STATUS_OK;
            }
        }
    }
    return STATUS_OK;
}

bool isSamePeer(const struct sockaddr_storage *a, const struct sockaddr_storage *b){
    if(a->ss_family != b->ss_family) return false;

    if(a->ss_family == AF_INET){
        const struct sockaddr_in *x = (const struct sockaddr_in *)a;
        const struct sockaddr_in *y = (const struct sockaddr_in *)b;
        return x->sin_port == y->sin_port && x->sin_addr.s_addr == y->sin_addr.s_addr;
    }

    if(a->ss_family == AF_INET6){
        const struct sockaddr_in6 *x = (const struct sockaddr_in6 *)a;
        const struct sockaddr_in6 *y = (const struct sockaddr_in6 *)b;
        return x->sin6_port == y->sin6_port &&
               memcmp(&x->sin6_addr, &y->sin6_addr, sizeof(struct in6_addr)) == 0;
    }

    return false;
}


int receiveResponse(peerContext *ctx, rdtPacket *packet, uint16_t expectedFlag1, uint16_t expectedFlag2, int timeLeft){
    if(!ctx || !packet){
        fprintf(stderr,"Error: uninitialized argument in function receiveRespons\n");
        return GENERAL_ERROR;
    }
    
    //get send time
    struct timeval sendTime;
    struct timeval currentTime;
    gettimeofday(&sendTime,NULL);
    int originalTimeLeft = timeLeft;

    while(timeLeft > 0){
        if(interruption){
            fprintf(stderr,"Error: user interruption\n");
            return SIG_ERROR;
        }
        //setup receiver to check given clientSocket for incoming data
        struct pollfd receiver;
        receiver.fd=ctx->sendSocket;
        receiver.events = POLLIN;
        receiver.revents=0;
        //non blocking receiver
        int rc = poll(&receiver,1,timeLeft);
        if(rc<0){
            fprintf(stderr,"Error: poll failed\n");
            return GENERAL_ERROR;
        }
        else if(rc == STATUS_OK)break;
        
        struct sockaddr_storage srcAddr;
        socklen_t srcAddrLen=sizeof(srcAddr);
        rc = evalPacket(ctx->sendSocket,packet,&srcAddr,&srcAddrLen);
        if(rc!=STATUS_OK) return rc;

        if(packet->isValid && (packet->flag==expectedFlag1 || packet->flag==expectedFlag2) &&
            packet->connectionID==ctx->connectionID && isSamePeer(&srcAddr,&ctx->dstAddr)) return STATUS_OK;

        //update time left
        gettimeofday(&currentTime,NULL);
        timeLeft = originalTimeLeft - ((currentTime.tv_sec-sendTime.tv_sec) * 1000 +(currentTime.tv_usec-sendTime.tv_usec)/1000);
    }
    return NO_RESPONSE_ERROR;
}
