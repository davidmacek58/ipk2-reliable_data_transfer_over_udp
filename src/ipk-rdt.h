#ifndef IPK_RDT_H
#define IPK_RDT_H

#include <stdbool.h>
#include <stdio.h>
#include "error.h"
#include <signal.h>

extern volatile sig_atomic_t interruption;

//macro was implemented with help of chatGPT
#define RETURN_PARSER_ERROR(code, ...) \
    do { \
        fprintf(stderr, __VA_ARGS__); \
        return (code); \
    } while (0)

#define MAX_PORT_NUMBER 65535

typedef struct{
    bool isClient;
    bool csInfoMissing;
    bool hasHelp;
    int portNumber;
    char* address;
    FILE* input;
    FILE* output;
    long timeout;
}cliArgs;

void handleSignal(int signum);

void initHandlers(void);

//convert string port to int port number
//includes value check
int getPortNumber(int *port,char *portAsString);

//convert string timeout to int timetou
//check if the value is a valid value
int parseTimeout(char *str, long *result);

//initialize input FILE* from string argument
int parseInputSource(char *path, FILE** in);

//initialize output FILE* from string argument
int parseOutputDest(char *path, FILE** out);

//function parses given CLI arguments and validates them
int parseArgs(int argc, char* argv[],cliArgs * args);

//function checks, if required arguments are set
int validArgsCombinations(cliArgs* args);

#endif
