# Project overview
This program represents a reliable data transfer over UDP protocol. Executable binary can be a server or a client. This depends on the -c/-s argument. Client sends data and server receives data from client. Client and server can work with IPv4 and IPv6 IP addresses. Data transfer uses custom made protocol. This program is an implementation of Go-Back-N described in a book COMPUTER NETWORKING a Top-Down Approach written by James F. Kurose and Keith W. Ross.

## Build and run
Compilation of program is done by using attached Makefile by typing 'Make'. Command-line interface subsection is a copy-paste from project assignment.

### Command-line interface

The assignment requires support for the following interface. Additional optional parameters are allowed, but the required interface must work exactly as specified.

#### Server

```sh
./ipk-rdt -s -p PORT [-a ADDRESS] [-o OUTPUT] [-w TIMEOUT] [-h | --help]
```

#### Client

```sh
./ipk-rdt -c -a HOST -p PORT [-i INPUT] [-w TIMEOUT] [-h | --help]
```

where:

* `-h` or `--help` writes usage instructions to `stdout` and terminates with exit code `0`.
* `-s` starts the receiving side of the application.
* `-c` starts the sending side of the application.
* Exactly one of `-c` or `-s` MUST be specified.
* `-p PORT` specifies the UDP port number.
* `-a ADDRESS` in server mode specifies the local bind address. If omitted, the server listens on all suitable local addresses.
* `-a HOST` in client mode specifies the destination hostname or IPv4/IPv6 address. If a hostname resolves to multiple addresses, the implementation MUST attempt at least one of them.
* `-i INPUT` specifies the input file to send. If omitted or if `INPUT` is `-`, the client reads from `stdin`.
* `-o OUTPUT` specifies the output file to create or overwrite. If omitted or if `OUTPUT` is `-`, the server writes the received data to `stdout`.
* `-w TIMEOUT` specifies a positive timeout in whole seconds. If omitted, the value `1` is used.
* All arguments can be given in any order.

## Implemented features and behaviour
Client initiates the connection with server by sending `SYN` packet. Then the client waits for the `SYN_ACK` and then he sends final `ACK` for the connection confirmation. Then client starts sending packets containing data. Data transmission is Go-Back-N implementation, which includes dynamic  windowing. Client ends connection by sending `FIN_ACK` packet and waits for the `ACK` packet, then is the connection correctly closed. Client has implemented retransmission feature. All sent packets are retransmitted after timeout/3 seconds, if ack doesn't come.

Server waits in an infinite loop while waiting for the `SYN` packet. After `SYN` arrives, server sends `SYN_ACK` packet and waits for the final `ACK`. Then server starts receiving data. After every received `DATA` packet it sends ack packet with given packet sequence number. When server receives `FIN` packet, then he sends five times `FIN_ACK` packet and terminates with exit code 0. Retransmission described above is here implemented only during handshake.

Client uses a DNS resolution of given host IP address. It can handle both IPv4 and IPv6 IP addresses.
### RDT protocol packet format
RDT protocol packet is consisted of a 18 Bytes long header and 1182 Bytes long data section. 
* HEADER[protocolID 2B, flag 2B, connectionID 2B, packetNumber 4B, ackNumber 4B, dataLen 2B, checksum 2B]
* `protocolID` - number to identify this protocol
* `flag` - defines what kind of packet is the packet (SYN, SYN_ACK, ACK, FIN, FIN_ACK, DATA)
* `connectionID` - unique ID of one exact connection
* `packetNumber` - defines packet order
* `ackNumber` - ACK of received packet with given number
* `dataLen` - length of data payload
* `checksum` - packet protection - Internet checksum RFC 1071

### Session establishment and teardown
Client initiates the connection by sending `SYN` packet to server. Server Responds with `SYN_ACK` and client confirms the connection by sending the final `ACK`. Connection is closed by client sending `FIN` packet and waiting for the `FIN_ACK` from server.

### Sequencing and acknowledgement strategy
All sent data packets have their unique sequence number. Client gives packets numbers starting always from 1. When server receives `DATA` packet, it checks the sequence number and compares it to the expected sequence number. If expected sequence number is equal to the received sequence number, then the server sends `ACK` packet with the given sequence number. If they are not equal, server sends `ACK` with the last received sequence number.

### Retransmission strategy and timeout handling 
Almost all packets are being retransmitted after timeout/7 seconds if no response is provided from the other side. Only data `ACK` packets sent by server are not retransmitted again. There is a global timer which handles if any progress was made in given timeout by argument `-w`.

### Duplicate and out-of-order packet handling
Server has expected sequence number variable, which determines, which packet should come next. If the right packet does not come, then server sends `ACK` with the sequence number of last correctly received packet. Duplicate and out-of-order packets are ignored.

### Connection identification strategy
RDT protocol packets contains connectionID and protocolID. When client sends `SYN` packet, it generates the connectionID for the session. ProtocolID is the same for all transmission.

### Chosen segment size and window behaviour
Window is set to length of 5, but it can be easily changes to different length. It is a sliding window. This means, when any `ACK` comes, then the window's boundaries are instantly recomputed.

### Measured behaviour in the student's test enviroment
Works

## Known limitations
* Packet size is limited to 1200 Bytes
* Potential space for error is final stage of handshake, because client sends final `ACK` five times and server does not send any confirmation, that final `ACK` came. The same goes for the `FIN_ACK` at connection teardown.

## UML diagram of data transfer of length 1200 Bytes
![Sequence diagram of data transfer of length 1200 Bytes](UML_diagram/uml.png)

## Testing
Tests are realized using Criterion framework. Tests are full chatGPT generated.

### Test enviroment
Enviroment specifications: OS - Ubuntu 24.04.2 LTS, kernel - 6.17.0-19-generic, HW architecture - x86_64, tools - gcc (GCC) 14.3.0.

### Test build and run
Automated test are built and run by typing make test. This compiles test file and executes it. For all test execution run tests as sudo. 

### What was tested
There is one test suite for program testing, which test cli parsing and RDT data transfer. Tests cover following areas:
1) CLI argument testing
   * short help option (`-h`)
   * long help option (`--help`)
   * missing mode selection (`-c` / `-s`)
   * invalid combination of client and server mode together
   * invalid timeout value
   * invalid port number
   * missing client host
   * non-existing input file

2) Basic transfer and integration testing
   * IPv4 file-to-file transfer with small text input
   * IPv4 empty input transfer
   * IPv4 one-character transfer
   * IPv4 multiline text transfer
   * IPv4 large transfer spanning multiple packets
   * transfer from standard input to file
   * transfer from file to standard output
   * transfer from standard input to standard output
   * verification that server stdout contains only transferred payload
   * verification that client stdout stays empty on successful transfer
   * transfer with explicitly set timeout parameter
   * IPv6 file-to-file transfer
   * IPv6 large transfer spanning multiple packets

3) Timeout and failure handling
   * client started without running server
   * client started with invalid hostname

4) Network impairment testing using `tc netem`
   * transfer under packet loss
   * transfer under packet duplication
   * transfer under packet reordering
   * transfer under network jitter / variable delay
   * transfer under combined packet loss and duplication
   * transfer under combined delay, loss, and reordering

### Why it was tested
These functionalities were tested to prove flawless functionality. The goal was to cover basic usage and test cases to prevent getting to unstable state. CLI tests check, that parsing information from command line is done correctly. Transfer tests test the reliability of data transfer.

### How it was tested
Testing was done by running attached tests by typing make test. Single test cases run both client and server as a separate processes. Edge case and invalid input test cases were checked by exit code and error message. Correct behaviour of data transfer was tested by comparing input and output text files and exit code. Simulation of unreliable transfer was done by using `tc netem` which can drop packets, reorder them etc.

### Test table
| Test case | What was tested | Input | Expected result |
|---|---|---|---|
| `help_short_exits_zero` | short help option | `-h` | return code `0`, help/usage printed to stdout |
| `help_long_exits_zero` | long help option | `--help` | return code `0` |
| `missing_mode_is_error` | missing mode selection | `-p 9000` | non-zero exit code |
| `both_client_and_server_is_error` | invalid combination of client and server mode | `-c -s -p 9000 -a 127.0.0.1` | non-zero exit code |
| `invalid_timeout_is_error` | invalid timeout value | `-s -p 9000 -w 0` | non-zero exit code |
| `invalid_port_is_error` | invalid port value | `-s -p 99999` | non-zero exit code |
| `client_missing_host_is_error` | missing client host/address | `-c -p 9000` | non-zero exit code |
| `client_nonexistent_input_is_error` | non-existing input file | `-c -a 127.0.0.1 -p 9000 -i does-not-exist.txt` | non-zero exit code |
| `ipv4_file_to_file_small_text` | basic IPv4 file-to-file transfer | small text: `Hello over UDP\n` | successful transfer, output identical to input |
| `ipv4_empty_file_to_file` | transfer of empty input | empty file | successful transfer, empty output |
| `ipv4_one_char_file_to_file` | transfer of one-byte input | `X` | successful transfer, output identical to input |
| `ipv4_multiline_text_file_to_file` | transfer of multiline text | `line1\nline2\nline3\nline4\n` | successful transfer, output identical to input |
| `ipv4_large_text_multiple_packets` | large IPv4 transfer split into multiple packets | repeated line `abcdefghijklmnopqrstuvwxyz0123456789\n` 4000 times | successful transfer, output identical to input |
| `stdin_to_file_ipv4` | reading input from stdin and writing to file | `stdin transfer\nsecond line\n` | successful transfer, output identical to input |
| `file_to_stdout_ipv4` | writing received data to stdout | `server stdout content\n` | successful transfer, server stdout identical to payload, client stdout empty |
| `stdin_to_stdout_ipv4` | stdin-to-stdout transfer | `stdin to stdout path\n` | successful transfer, output identical to input |
| `stdout_contains_only_payload` | server stdout contains only transferred payload | `payload only\n` | stdout contains only payload bytes, no extra text |
| `client_stdout_is_empty_on_success` | client does not print payload to stdout | `quiet client\n` | client stdout empty on success |
| `ipv4_timeout_parameter_two_still_succeeds` | successful transfer with explicit timeout parameter | `custom timeout\n`, `-w 2` | successful transfer, output identical to input |
| `ipv6_file_to_file_small_text` | basic IPv6 file-to-file transfer | `IPv6 path\n` | successful transfer, output identical to input |
| `ipv6_large_text_multiple_packets` | large IPv6 transfer split into multiple packets | repeated line `ipv6-data-line\n` 3000 times | successful transfer, output identical to input |
| `client_without_server_fails` | client behavior when no server is running | valid input file, no listening server, `-w 1` | non-zero exit code |
| `client_bad_hostname_fails` | client behavior with invalid hostname | hostname `nonexistent.invalid`, valid input file, `-w 1` | non-zero exit code |
| `ipv4_transfer_survives_packet_loss` | transfer under packet loss | netem: `loss 10% delay 30ms 5ms`, repeated line `loss-case-line\n` 2500 times | successful transfer, output identical to input |
| `ipv4_transfer_survives_duplication` | transfer under packet duplication | netem: `duplicate 12% delay 20ms 5ms`, repeated line `duplicate-case-line\n` 2500 times | successful transfer, output identical to input |
| `ipv4_transfer_survives_reordering` | transfer under packet reordering | netem: `delay 60ms 10ms reorder 25% 50%`, repeated line `reorder-case-line\n` 2500 times | successful transfer, output identical to input |
| `ipv4_transfer_survives_jitter` | transfer under variable delay / jitter | netem: `delay 120ms 40ms`, repeated line `jitter-case-line\n` 2500 times | successful transfer, output identical to input |
| `ipv4_transfer_survives_loss_and_duplication` | transfer under combined loss and duplication | netem: `loss 8% duplicate 8% delay 40ms 10ms`, repeated line `mixed-loss-dup-case\n` 2500 times | successful transfer, output identical to input |
| `ipv4_transfer_survives_delay_loss_reorder_combo` | transfer under combined delay, loss, and reordering | netem: `delay 70ms 20ms loss 5% reorder 20% 50%`, repeated line `combined-netem-case\n` 2500 times | successful transfer, output identical to input |

## AI usage
AI was used only for general questions about general principles and help with C language syntax. Tests are full AI generated. Test table in README is AI generated.

## Refrences
* RFC 1071 Internet checksum: https://datatracker.ietf.org/doc/html/rfc1071
* IPK project 1 (Mine) David Macek
* GBN - COMPUTER NETWORKING a Top-Down Approach, James F. Kurose and Keith W. Ross.