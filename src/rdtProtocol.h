/*
*This file is a rdt protocol manual
*
*Protocol is consisted of a header (18 Bytes) and data (1182 Bytes)
*
*HEADER[protocolID 2B, flag 2B, connectionID 2B, packetNumber 4B, ackNumber 4B, dataLen 2B, checksum 2B]
*protocolID - number to indetify this protocol
*flag - defines what kind of packet is the packet (SYN, SYN_ACK, ACK, FIN, FIN_ACK, DATA)
*connectionID - unique ID of one exact connection
*packetNumber - defines packet order
*ackNumber - ACK of received packet with given number
*dataLen - legnth of data payload
*checksum - packet protection
*/
#ifndef RDT_PROTOCOL_H
#define RDT_PROTOCOL_H

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <poll.h>


#define MAX_PACKET_SIZE 1200 //max 1200 bytes in one packer
#define HEADER_LEN_BYTES 18
#define MAX_DATA_SIZE 1182
#define RDT_PROTOCOL_ID 0xaaaa
#define RDT_SYN 0x0001
#define RDT_SYN_ACK 0x002
#define RDT_ACK 0x0003
#define RDT_FIN 0x0004
#define RDT_FIN_ACK 0x0005 
#define RDT_DATA 0x0006

typedef struct rdtPacket{
    bool isValid;
    uint16_t protocolID;
    uint16_t flag;
    uint16_t connectionID;
    uint32_t packetNumber;
    uint32_t ackNumber;
    uint16_t dataLen;
    uint16_t checksum;
    char data[MAX_DATA_SIZE];
}rdtPacket;

typedef struct peerContext{
    sa_family_t family;
    int sendSocket;
    struct sockaddr_storage dstAddr;
    socklen_t dstAddrLen;
    int timeout;
    uint16_t connectionID;
    uint32_t packetNumber;
}peerContext;


uint16_t calculateChecksum(uint16_t *data, int length);
#endif
