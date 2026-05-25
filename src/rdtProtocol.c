#include "rdtProtocol.h"

uint16_t calculateChecksum(uint16_t *data, int length) {
    uint32_t sum;
    uint16_t *word = (uint16_t*)data;

    sum = 0;
    //sum after two bytes
    for(;length > 1;length -=2){
        sum +=*word++;
    }
    
    //if packet memory length is odd, add zero byte at the end to make even number of bytes
   if(length==1){
    sum += *(uint8_t*)word;
   }
    //folding - upper 16 bits + lower 16 bits -> reduction 32 bit -> 16 bit
    while (sum >> 16) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }
    return (uint16_t)~sum;
}