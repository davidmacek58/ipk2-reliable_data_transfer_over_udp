#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ipk-rdt.h"
#include "server.h"
#include "client.h"

volatile sig_atomic_t interruption = 0;

void handleSignal(int signum){
    (void)signum;
    interruption = 1;
}

void initHandlers(void){
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handleSignal;
    sigemptyset(&sa.sa_mask);

    if (sigaction(SIGINT, &sa, NULL) != 0) {
        perror("sigaction(SIGINT)");
        exit(GENERAL_ERROR);
    }
    if (sigaction(SIGTERM, &sa, NULL) != 0) {
        perror("sigaction(SIGTERM)");
        exit(GENERAL_ERROR);
    }
}

int getPortNumber(int *port,char *portAsString){
    char *endPtr = 0;
    long val = strtol(portAsString, &endPtr,10);
    if(portAsString[0]=='\0' || *endPtr!='\0' || val<1 || val> MAX_PORT_NUMBER){
        fprintf(stderr,"Error: Invalid port number: %s\n",portAsString);
        return ARG_PARSER_ERR;
    }
    *port = (int)val;
    return STATUS_OK;
}

int parseTimeout(char *str, long *result){
    char *endPtr = NULL;
    long timeout = strtol(str,&endPtr,10);

    if(str[0]=='\0' || *endPtr !='\0' || timeout <= 0){
        RETURN_PARSER_ERROR(ARG_PARSER_ERR,"Error: invalid -w value, expected natural number\n");}
    
    *result = timeout;
    return STATUS_OK;
}

int parseInputSource(char *path, FILE** in){
    if(strcmp(path,"-")==0){
        *in = stdin;
        return STATUS_OK;
    }

    *in=fopen(path,"rb");
    if(*in==NULL){RETURN_PARSER_ERROR(ARG_PARSER_ERR,"Error: invalid path to input file\n");}
    return STATUS_OK;
}

int parseOutputDest(char *path, FILE** out){
    if(strcmp(path,"-")==0){
        *out = stdout;
        return STATUS_OK;
    }

    *out=fopen(path,"wb");
    if(*out==NULL){RETURN_PARSER_ERROR(ARG_PARSER_ERR,"Error: invalid path to output file\n");}
    return STATUS_OK;
}

int parseArgs(int argc, char* argv[],cliArgs * args){
    for(int i = 1;i <argc;i++){
        char *argument = argv[i];
        //parse print help
        if(strcmp(argument,"-h")==0 || strcmp(argument,"--help")==0){
            args->hasHelp=true;
            return STATUS_OK;
        }
        //parse server
        else if(strcmp(argument,"-s")==0){
            //-s or -c wa already assigned
            if(!args->csInfoMissing){ RETURN_PARSER_ERROR(ARG_PARSER_ERR,"Error: exactly one -c/-s must be specified\n");}
            else{
                args->isClient=false;
                args->csInfoMissing=false;
            }
        }
        //parse client
        else if(strcmp(argument,"-c")==0){
            //-s or -c wa already assigned
            if(!args->csInfoMissing){RETURN_PARSER_ERROR(ARG_PARSER_ERR,"Error: exactly one -c/-s must be specified\n");}
            else{
                args->isClient=true;
                args->csInfoMissing=false;
            }
        }
        //UDP port number
        else if(strcmp(argument,"-p")==0){
            if(i+1>=argc){RETURN_PARSER_ERROR(ARG_PARSER_ERR,"Error: -p port number has to be specified\n");}
            i++;
            int rc = getPortNumber(&args->portNumber,argv[i]);
            if(rc!=STATUS_OK){return rc;}
        }
        else if(strcmp(argument,"-a")==0){
            if(i+1>=argc){RETURN_PARSER_ERROR(ARG_PARSER_ERR,"Error: -a address has to be specified\n");}
            i++;
            args->address=argv[i];
        }
        else if(strcmp(argument,"-i")==0){
            if(i+1>=argc){RETURN_PARSER_ERROR(ARG_PARSER_ERR,"Error: -i input file has to be specified\n");}
            i++;
            int rc = parseInputSource(argv[i],&args->input);
            if(rc!=STATUS_OK) return rc;
        }
        else if(strcmp(argument,"-o")==0){
            if(i+1>=argc){RETURN_PARSER_ERROR(ARG_PARSER_ERR,"Error: -o output file has to be specified\n");}
            i++;
            int rc = parseOutputDest(argv[i],&args->output);
            if(rc!=STATUS_OK) return rc;
        }
        else if(strcmp(argument,"-w")==0){
            if(i+1>=argc){RETURN_PARSER_ERROR(ARG_PARSER_ERR,"Error: -w timeout has to be specified\n");}
            i++;
            int rc = parseTimeout(argv[i],&args->timeout);
            if(rc!=STATUS_OK) return rc;
        }
        else{
            RETURN_PARSER_ERROR(ARG_PARSER_ERR,"Error: unknown argument %s\n",argument);
        }
    }
    return STATUS_OK;
}

int validArgsCombinations(cliArgs* args){
    if(args->csInfoMissing) RETURN_PARSER_ERROR(ARG_PARSER_ERR,"Error: -s/-c argument is missing\n");
    
    if(args->portNumber<0){
        RETURN_PARSER_ERROR(ARG_PARSER_ERR,"Error: port number missing\n");}
    
    if(args->isClient && args->address==NULL){
        RETURN_PARSER_ERROR(ARG_PARSER_ERR,"Error: host address missing\n");}

    return STATUS_OK;
}

int main(int argc, char* argv[]){
    initHandlers();
    //set default values to args
    cliArgs args={.address=NULL,
                  .hasHelp=false,
                  .input=stdin,
                  .isClient=false,
                  .output=stdout,
                  .portNumber=-1,
                  .timeout=1,
                  .csInfoMissing=true};
    //parse args
    int rc = parseArgs(argc,argv,&args);
    if(rc!=STATUS_OK){return rc;}
    //print help option
    if(args.hasHelp){
        printf("-h or --help writes usage instructions to stdout and terminates with exit code 0.\n"
                "-s starts the receiving side of the application.\n"
                "-c starts the sending side of the application.\n"
                "Exactly one of -c or -s MUST be specified.\n"
                "-p PORT specifies the UDP port number.\n"
                "-a ADDRESS in server mode specifies the local bind address. If omitted, the server listens on all suitable local addresses.\n"
                "-a HOST in client mode specifies the destination hostname or IPv4/IPv6 address. If a hostname resolves to multiple addresses, the implementation MUST attempt at least one of them.\n"
                "-i INPUT specifies the input file to send. If omitted or if INPUT is -, the client reads from stdin.\n"
                "-o OUTPUT specifies the output file to create or overwrite. If omitted or if OUTPUT is -, the server writes the received data to stdout.\n"
                "-w TIMEOUT specifies a positive timeout in whole seconds. If omitted, the value 1 is used.\n"
                "All arguments can be given in any order.\n");
        return STATUS_OK;
    }
    //check required arguments
    rc = validArgsCombinations(&args);
    if(rc!=STATUS_OK) return rc;
    //client/server run
    if(args.isClient) rc=runClient(args.address,args.portNumber,args.timeout,args.input);
    else rc=runServer(args.address,args.portNumber,args.timeout,args.output);


    fclose(args.input);
    fclose(args.output);
    if(interruption && rc==STATUS_OK) return SIG_ERROR;
    return rc;
}