/*
* @a bridge between transport layer and network/physical layer
*/
#include <transport/tcp.h>
#include <transport/socket.h>
//#include <transport/packetio.c>
#include <link/packetio.h>
#include <link/device.h>

#include <sys/time.h>
#include <pthread.h>


#define MAX_DATA_LEN 1518
#define MAX_RCVD_TCP_PACKET 1024

struct receivedTCPPacket {
	int tot_len;
	struct timeval ts;
	struct in_addr src_ip, dst_ip;
	unsigned char tcp_buf[MAX_DATA_LEN + 20];
}rcvdTCPPackets[MAX_RCVD_TCP_PACKET];
int TCPPacketFront, TCPPacketBack;
//pthread_mutex_t TCPQueLock[MAX_SOCKET_SZ];
extern pthread_mutex_t TCP_queue_lock[MAX_SOCKET_SZ];
pthread_mutex_t rcvdQueueLock;

void* TCPMainThread(void* arg);
void processTCPPacket(const void* tcp_pkt, const struct in_addr src_ip, const struct in_addr dst_ip, const int len);
