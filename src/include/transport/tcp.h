/**
* @file tcp.h
* @brief including definition of data structures that supporting tcp's buffer and socket
as well as definitions of functions supporting tcp protocol
*/

# include <sys/types.h>
# include <netdb.h>
# include <netinet/tcp.h>

//utility:
#define MAX(a,b) ((a)>(b) ? (a) : (b))
#define MIN(a,b) ((a)<(b) ? (a) : (b))

/*
* defination of tcp state
*/

#define ESTABLISHED 0x01	//The socket has an established connection with a remote endpoint and is ready to send and receive data.
#define SYN_SENT	0x02	//The socket has sent a SYN packet to initiate a connection with a remote endpoint and is waiting for a SYN|ACK packet in response.
#define SYN_RECV	0x03	//The socket has received a SYN packet from a remote endpoint and has sent a SYN|ACK packet in response. The socket is waiting for an ACK packet to establish the connection
#define FIN_WAIT1   0x04	//The socket has sent a FIN packet to initiate the connection termination process and is waiting for an ACK packet in response.
#define FIN_WAIT2	0x05	//The socket has received an ACK packet in response to the FIN packet and is waiting for a FIN packet from the remote endpoint to confirm that all data has been received.
#define TIME_WAIT	0x06	//The socket has sent a FIN packet and received an ACK packet in response. The socket is waiting for any delayed packets to arrive from the remote endpoint before closing the connection.
#define CLOSED		0x07	//The socket is closed and cannot be used for sending or receiving data
#define CLOSE_WAIT  0x08	//The socket has received a FIN packet from the remote endpoint and has sent an ACK packet in response to confirm that all data has been received. Once the ACK packet is received, the socket is closed.
#define LAST_ACK	0x09	//The socket has sent a FIN packet to initiate the connection termination process and is waiting for an ACK packet in response to confirm that all data has been received. Once the ACK packet is received, the socket is closed.
#define LISTEN		0x0a	//The socket is waiting for incoming connections from the remote endpoints
#define CLOSING		0x0b	//The socket has sent a FIN packet ans received a FIN packet from the remote endpoint. The socket is waiting for an ACK packet to conform that all data has been received before closing the connection.

/*
* definition of each structures' max size
*/
#define MAX_BUF_SZ			3500000 //for buf in tcp_buffer
#define MAX_BUF_LIST_SZ		165536	//for buffer list 
#define MAX_WIN_SZ			32768	//for slide window(in bytes)
#define MAX_LISTEN_QUEUE_SZ 65536	//I modified it form 128 to 65536, but it's OK.
#define MAX_TCP_QUEUE_SZ	128		//tcp send queue
#define MAX_SOCKET_SZ		16
#define MAX_TCP_PAYLOAD		1460	//default max tcp payload size
#define TCP_RETRANS_THER	4		//the thershold of retrans
#define TCP_MSL				2		//maxium segment lifetime 

/*
* Data structures:
* IMPORTANT:
* in part1 & part2 of this lab, I just stored ip address in an unsigned int, 
which has the same size and byte order as in_addr. and I only use memcpy to set
IP address, so there's no different between int and in_addr
* Also, I use milisecond as the unit of timestamp in lab2's arp protocol, but in
lab3, I use timeval to store timestamp
*/

//for tcp checksum calculation
struct tcp_pseudo_hdr {
	struct in_addr src_ip_addr;//I'm not sure if it is really suitable,
	struct in_addr dst_ip_addr;//I prefer to repersent IP addr in an int
	unsigned char zeros;
	unsigned char proto;
	unsigned short len;
};

struct buffer_list {
	int retrans;
	int seq;					//sequence number of the segment
	int len;					//length of the segment in bytes
	int sent;					//flag indicating whether the segment has been sent(for sender)
	int valid;					//flag indicating whether the buffer node is in use of free
	unsigned char flags;		//TCP flags associated with the segment, eg, SYN
	struct timeval ts;			//timestamp indicating when the segment was sent or received
	struct buffer_list* next;	
};
extern struct buffer_list Blist[MAX_BUF_LIST_SZ];

struct tcp_buffer {
	int front;	//the first byte in the buffer, 
	int back;	//front and back are used as pointers to keep track of the oldest and newest bytes in buffer
	//So, we cannot assume that front must be greater than back
	int offset;	//the sequence number of the first byte in the buffer
	struct buffer_list* list;
	unsigned char buf[MAX_BUF_SZ];//a ring buffer stores the data that has been received or is waiting to be sent
};

struct listen_queue {
	int front;
	int back;
	int backlog;	// listen(int sockfd, int backlog)
	struct {
		int seq;
		int port;
		struct in_addr src_ip;
		struct in_addr dst_ip;
	}queue[MAX_LISTEN_QUEUE_SZ];
};

struct Socket {
	struct in_addr src_ip;
	struct in_addr dst_ip;
	int src_port;
	int dst_port;
	int state;
	int valid;
	int window;//represent the size of the receive window
	//window == MAX_WIN_SZ - (last_received - last_read)
	struct listen_queue l_queue;

	//for TCP stream
	struct {
		//for send buffer
		int last_written;
		int last_acked;
		int last_sent;

		//for recv buffer
		int last_read;
		int next_expected;
		int last_received;

		struct tcp_buffer send_buffer;
		struct tcp_buffer receive_buffer;
	}stream;
};
extern struct Socket Sockets[MAX_SOCKET_SZ];

struct tcp_send_queue_entry {
	int seq;
	int len;
	struct timeval ts;
	unsigned char flags;
	unsigned char payload[MAX_TCP_PAYLOAD];
};

extern struct tcp_send_queue_entry tcp_send_queue[MAX_SOCKET_SZ][MAX_TCP_QUEUE_SZ];
extern int tcp_send_queue_front[MAX_SOCKET_SZ];
extern int tcp_send_queue_back[MAX_SOCKET_SZ];
extern struct timeval last_retrans[MAX_SOCKET_SZ];



/**
* @brief make a tcp packet and store it in pkt
* @param buf is the tcp payload
* @param len is the length of buf
* @gossip so many arguments...
*/
void makeTCPPacket(const struct in_addr src_ip, const struct in_addr dst_ip, 
	const unsigned short src_port, const unsigned short dst_port, 
	const unsigned int seq, const unsigned int ack, unsigned char flags, 
	unsigned short window, const int len, const void* buf, unsigned char* pkt);

/**
* @brief push a tcp packet into tcp_send_queue, then update last_byte_sent
wont change bufferlist & buffer, later, we need to send packets in the queue by IP interface
need tcp_queue_mutex and socket_mutex
*/
int sendTCPPacket(const int sockfd, const int len, const int seq, 
	const unsigned char flags, const void* buf);

/**
* @brief write send_buffer and update last_byte_written 
wont check if payload exceeds the buffer or operate bufferlist
* @param len length of the data to be written to the send buffer
*/
int writeSendBuffer(const int sockfd, const int len, const int seq, const void* buf);

/**
* @brief almost the same as above
*/
int writeReceiveBuffer(const int sockfd, const int len, const int seq, const void* buf);

/**
* @brief check timestamp in bufferlist for retransmission
* make sure that last_byte_acked is correct!
*/
int checkRetrans(int sockfd);

/**
* @brief pop the packets that already acked in the list(according to last_byte_acked)
* modify bufferlist & buffer
* call this function after a packet arrived and last_byte_acked was updated
*/
int maintainSendBuffer(int sockfd);

/**
* @brief DO NOT POP PACKETS IN THE LIST, THEY SHOULD BE POPED IN READ
*/
int maintainReceiveBuffer(int sockfd);

/**
* @brief check the buffer list and cut them into pieces within the range of send/receive window
*/
int checkSendBuffer(int sockfd);


/**
* function for tcp checksum
*/
unsigned short tcp_checksum(struct in_addr src_ip, struct in_addr dst_ip, 
	int len, struct tcphdr* tcp_hdr, void* tcp_payload);


/**
* functions for Socket initialization
*/
void initStreamSend(struct Socket* sock, int num);
void initStreamReceive(struct Socket* sock, int num);

/*
* functions for bufferlist
*/
int findFreeBufferListID();
int initBufferList(struct buffer_list** list);
int insertBufferList(struct buffer_list* head, int seq, int len, const unsigned char flags);
int deleteBufferList(struct buffer_list* last, struct buffer_list* cur);

/*
* functions for buffer
*/
void initTCPBuffer(struct tcp_buffer* tcp_buf, int offset);
int TCPBufferLen(struct tcp_buffer* tcp_buf);
int TCPBufferPos(struct tcp_buffer* tcp_buf, int seq);
int getSeq(struct tcp_buffer* tcp_buf, int pos);

/**
* functions for listen queue
*/
int listenQueueLen(int sockfd);
void initListenQueue(int sockfd, int backlog);
int pushListenQueue(int sockfd, int seq, struct in_addr src_ip, struct in_addr dst_ip, int port);
int popListenQueue(int sockfd, struct in_addr* src_ip, struct in_addr* dst_ip, int* port, int* seq);