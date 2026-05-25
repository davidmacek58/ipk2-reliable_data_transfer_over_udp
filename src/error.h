#define STATUS_OK 0
#define ARG_PARSER_ERR 1 //error during argument parsing
#define NO_RESPONSE_ERROR 2
#define MESSAGE_TOO_LONG_ERROR 3
#define FILE_ERROR 4
#define NO_PROGRESS 5
#define SIG_ERROR 6
#define NO_PACKET 22 //not error code, but signal, that received packet is not the expected one
#define GENERAL_ERROR 99 // errors like malloc failed, sendto failed, getaddrinfo failed...