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
