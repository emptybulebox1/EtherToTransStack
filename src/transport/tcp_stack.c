//#include <transport/tcp.h>
#include <transport/socket.h>
#include <transport/tcp_stack.h>
#include <link/packetio.h>
#include <link/util.h>
#include <link/device.h>
#include <network/device.h>
#include <network/ip.h>
#include <network/arp.h>
#include <network/util.h>
#include <network/routing.h>

#include <netinet/tcp.h>
#include <netinet/in.h>
#include <sys/time.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <stdlib.h>


pthread_t TCPStackThread;
int device_id[MAX_DEVICES];
int num;
struct timeval timewait[MAX_SOCKET_SZ], finwait[MAX_SOCKET_SZ];

int storePacket(const void*, int);
void TCPThreadRoutine();
void* TCPMainThread(void* arg);

//run a mainthread or run two threads, one receive packets and 
//the other process them(which support socket)
__attribute__((constructor)) void initTCPStack() {
	initDevice();
	// add Device...(all devices with prefix veth)
	for (pcap_if_t* p = initdevs; p; p = p->next, num++) {
		if (strncmp("veth", p->name, 4) == 0) {
			//add all veth
			device_id[num] = addDevice(p->name);
			getDeviceIPAddress(num);
			//printf("device ID %d, MAC-IP:", num);
			//print_mac_address(add_dev_mac[num]);
			//print_ip_addr(&add_device_ipaddr[num]);
		}
	}
	arp_init();
	routing_init();
	IP_init();
	//no you should store packets, not process them immedieately!
	setIPPacketReceiveCallback(storePacket);

//#ifdef CP9_10
	printf("set up routing table, wait for 25 sec\n");
	sleep(25);
//#endif
	//so we need to create a new thread to support sockets
	pthread_create(&TCPStackThread, NULL, TCPMainThread, NULL);
}

int look_up[256];
int get_sock_hash(const struct in_addr* ip) {
	int rv = 0;
	for (int i = 0; i < 4; ++i) {
		rv += ((unsigned char*)ip)[i];
	}
	return rv;
}

int findSocket(const struct in_addr ip, const int port) {
	for (int i = 0; i < MAX_SOCKET_SZ; ++i) {
		if (Sockets[i].valid == 1 && Sockets[i].src_port == port) {
			if (Sockets[i].src_ip.s_addr = ip.s_addr) {
				look_up[get_sock_hash(&ip)] = i;
				return i;
			}
			if (Sockets[i].src_ip.s_addr == htonl(0x00000000)) {//INADDR_ANY
				//printf("Its a loop\n");
				for (int j = 0; j < add_dev_cnt; ++j) {
					//print_ip_addr(&add_device_ipaddr[j]);
					//print_ip_addr(&ip.s_addr);
					if (add_device_ipaddr[j] == ip.s_addr)
						return i;
				}
			}
		}
	}
	if (look_up[get_sock_hash(&ip)]) {
		return look_up[get_sock_hash(&ip)];
	}else
		return -1;//failed
}

/*
* for packet loss simulator
*/
void sleepms(int s_time) {
	int usec = s_time * 1000;
	usleep(usec);
	return;
}

int lose_packet(int percentage) {
	srand(time(NULL));
	int val = rand();
	val = val % 100;
	return percentage > val;
}

//what about directly process packet we received? just like what ip does
int storePacket(const void* buf, int len) {
	struct iphdr* i_hdr = (struct iphdr*)buf;
	struct in_addr src_ip; src_ip.s_addr = i_hdr->saddr;
	struct in_addr dst_ip; dst_ip.s_addr = i_hdr->daddr;
	int tot_len = ntohs(i_hdr->tot_len) - sizeof(struct iphdr);
	void* i_payload = ((void*)buf) + (i_hdr->ihl << 2);

#ifdef CP_8
	// packet loss & packet delay
	sleepms(100);
	if (lose_packet(10)) {
		printf("\nloss acidently\n");
		return 0;
	}
#endif // CP_8

	if (i_hdr->protocol == IPPROTO_TCP) {
		//store these packets into a buffer.
#ifdef DEBUG
		struct tcphdr* tcp_hdr = (struct tcphdr*)i_payload;
		printf("\n\na TCP packet was received here, it's src/dst ip is:\n");
		printf("the packet has seq:%d and ack:%d\n", ntohl(tcp_hdr->seq), ntohl(tcp_hdr->ack_seq));
		printf("this tcp/ip packet len:%d\tit's tcp payload is:%s\n\n", tot_len-20, (char*)i_payload+20);
#endif //DEBUG
		pthread_mutex_lock(&rcvdQueueLock);
		if (TCPPacketFront + 1 == TCPPacketBack) {
			pthread_mutex_unlock(&rcvdQueueLock);
			return 0;
		}
		int tmp = TCPPacketFront;
		memset(rcvdTCPPackets[tmp].tcp_buf, 0, MAX_DATA_LEN + 10);
		memcpy(rcvdTCPPackets[tmp].tcp_buf, i_payload, tot_len);
		//rcvdTCPPackets[tmp].tcp_buf = i_payload;
		rcvdTCPPackets[tmp].tot_len = tot_len;
		rcvdTCPPackets[tmp].src_ip = src_ip;
		rcvdTCPPackets[tmp].dst_ip = dst_ip;
		TCPPacketFront++;
		if (TCPPacketFront == MAX_RCVD_TCP_PACKET) {
			TCPPacketFront = 0;
		}
	}
	pthread_mutex_unlock(&rcvdQueueLock);
	return 0;
}

void TCPThreadRoutine()
{
	//process packets received
	pthread_mutex_lock(&rcvdQueueLock);
	while (TCPPacketFront != TCPPacketBack) {
		//printf("I got a TCP packet and I'm ready to process it\n");
		int tmp = TCPPacketBack;

		int tcp_payload_len = rcvdTCPPackets[tmp].tot_len - sizeof(struct tcphdr);

		processTCPPacket(rcvdTCPPackets[tmp].tcp_buf, rcvdTCPPackets[tmp].src_ip, 
			rcvdTCPPackets[tmp].dst_ip, tcp_payload_len);
		TCPPacketBack++;
		if (TCPPacketBack == MAX_RCVD_TCP_PACKET)
			TCPPacketBack = 0;
	}
	pthread_mutex_unlock(&rcvdQueueLock);

	for (int i = 0; i < MAX_SOCKET_SZ; ++i) {
		pthread_mutex_lock(&socket_mutex[i]);
		if (Sockets[i].valid)
			checkSendBuffer(i);
		pthread_mutex_unlock(&socket_mutex[i]);
	}

	//send packets in sendqueue
	for (int i = 0; i < MAX_SOCKET_SZ; ++i) {
		unsigned char tcp_buf[MAX_DATA_LEN];
		if (Sockets[i].valid == -1) {
			continue;
		}
		pthread_mutex_lock(&TCP_queue_lock[i]);
		while (tcp_send_queue_front[i] != tcp_send_queue_back[i]) {
			//printf("prepare to send packet\n");
			pthread_mutex_lock(&socket_mutex[i]);
			int tmp = tcp_send_queue_front[i];
			struct Socket* sock = &Sockets[i];
			struct tcp_send_queue_entry* entry = &tcp_send_queue[i][tmp];
			struct timeval ts;
			
			//printf("sock->stream.next_expected:%d\n", sock->stream.next_expected);

			makeTCPPacket(sock->src_ip, sock->dst_ip, sock->src_port, sock->dst_port,
				entry->seq, sock->stream.next_expected, entry->flags,
				(MAX_WIN_SZ - (sock->stream.last_received - sock->stream.next_expected + 1)),
				entry->len, entry->payload, tcp_buf);
			int ip_payload_len = (((struct tcphdr*)tcp_buf)->doff << 2) + entry->len;
			
#ifdef DEBUG
			struct tcphdr* tcp_hdr = (struct tcphdr*)tcp_buf;
			int src_port = ntohs(tcp_hdr->source);
			int dst_port = ntohs(tcp_hdr->dest);
			int seq = ntohl(tcp_hdr->seq);
			int ack = ntohl(tcp_hdr->ack_seq);
			int flags = tcp_hdr->th_flags;
			int window = ntohs(tcp_hdr->window);
			unsigned char* payload = (unsigned char*)(tcp_buf + sizeof(struct tcphdr));
			printf("(send)basic info of this tcp packet:\n");
			printf("src_port:%d   dst_port:%d   ", src_port, dst_port);
			printf("seq:%d   ack:%d   SYN:%d   ACK:%d   window:%d   \n", seq, ack, !!(flags & TH_SYN), !!(flags & TH_ACK), window);		
			printf("%s\n", payload);
			printf("ip_payload_len is:%d\n", ip_payload_len);
#endif // DEBUG
			memset((tcp_buf + ip_payload_len), 0, MAX_DATA_LEN - ip_payload_len);

			gettimeofday(&ts, NULL);
			sendIPPacket(sock->src_ip, sock->dst_ip, IPPROTO_TCP, tcp_buf, ip_payload_len);
			//printf("IP packet sent successfully\n");
			pthread_mutex_unlock(&socket_mutex[i]);
			tcp_send_queue_front[i]++;
			if (tcp_send_queue_front[i] >= MAX_TCP_QUEUE_SZ) {
				tcp_send_queue_front[i] = 0;
			}
		}
		pthread_mutex_unlock(&TCP_queue_lock[i]);
	}

	//retrans
	for (int i = 0; i < MAX_SOCKET_SZ; ++i) {
		pthread_mutex_lock(&socket_mutex[i]);
		if (Sockets[i].valid) {
			checkRetrans(i);
		}
		pthread_mutex_unlock(&socket_mutex[i]);
	}
	//time_wait
	for (int i = 0; i < MAX_SOCKET_SZ; ++i) {
		if (Sockets[i].valid == 0) 
			continue;

		pthread_mutex_lock(&socket_mutex[i]);
		if (Sockets[i].state == TIME_WAIT) {
			struct timeval ts;
			gettimeofday(&ts, NULL);
			if (ts.tv_sec - timewait[i].tv_sec >= (TCP_MSL * 2)) {
				Sockets[i].state = CLOSED;
				Sockets[i].valid = 0;
			}
		}
		if (Sockets[i].state == FIN_WAIT2) {
			struct timeval ts;
			gettimeofday(&ts, NULL);
			if (ts.tv_sec - finwait[i].tv_sec >= (TCP_MSL * 2)) {
				Sockets[i].state = CLOSED;
				Sockets[i].valid = 0;
			}
		}
		pthread_mutex_unlock(&socket_mutex[i]);
	}
}

//what we need is only TCP header and tcp_payload
void processTCPPacket(const void* tcp_pkt, const struct in_addr src_ip, const struct in_addr dst_ip, const int len) 
{
	//get all infomation we need from tcphdr
	struct tcphdr* tcp_hdr = (struct tcphdr*)tcp_pkt;
	int src_port = ntohs(tcp_hdr->source);
	int dst_port = ntohs(tcp_hdr->dest);
	int seq = ntohl(tcp_hdr->seq);
	int ack = ntohl(tcp_hdr->ack_seq);
	int flags = tcp_hdr->th_flags;
	int window = ntohs(tcp_hdr->window);
	int sockfd;
	char buf[2];
	unsigned char* payload = (unsigned char*)(tcp_pkt + sizeof(struct tcphdr));
	//啥b别这么写
	//最后一天必须要把所有sizeof（tcphdr）和sizeof（iphdr）全部替换掉，不然你死定了
	
	
	int pay_len = len + sizeof(struct tcphdr);

#ifdef DEBUG
	printf("processTCPPacket\n");
	printf("(receive)basic info of this tcp packet:\n");
	printf("src_port:%d   dst_port:%d   ", src_port, dst_port);
	printf("seq:%d   ack:%d   SYN:%d   ACK:%d   window:%d   payload len:%d\n", seq, ack, !!(flags & TH_SYN), !!(flags & TH_ACK), window, pay_len);
	printf("%s", payload);
#endif // DEBUG
	

	if ((sockfd = findSocket(dst_ip, dst_port)) < 0) {
		//printf("no such socket in processTCPPacket\n");
		return;
	}
	struct Socket* sock = &Sockets[sockfd];

	//In this stage should we lock socket's mutex lock
	pthread_mutex_lock(&socket_mutex[sockfd]);
	if (seq + len >= sock->stream.next_expected + MAX_WIN_SZ) {
		pthread_mutex_unlock(&socket_mutex[sockfd]);
		return;
	}
	
	//differrent actions depends on the value of state
	switch (sock->state) {
	case CLOSED:
	case CLOSING:// not implemented
		//printf("state:CLOSED/CLOSING\n");
		goto normal_return;

	case SYN_RECV: //a connection request has been received, waiting for ACK
		//printf("state:SYN_RECV\n");
		if (flags == TH_ACK && seq == sock->stream.next_expected 
			&& ack > sock->stream.last_written) //it ack the receipt of data that the local endpoint has sent
		{
			//check it is not a malicious packet
			initTCPBuffer(&sock->stream.send_buffer, ack);
			initTCPBuffer(&sock->stream.receive_buffer, seq);

			sock->state = ESTABLISHED;

			sock->stream.last_acked = MAX(sock->stream.last_acked, ack - 1);
			sock->stream.next_expected = MAX(sock->stream.next_expected, seq);

			sock->stream.last_sent = MAX(sock->stream.last_sent, ack - 1);
			sock->stream.last_read = MAX(sock->stream.last_read, seq - 1);

			sock->stream.last_written = MAX(sock->stream.last_written, ack - 1);
			sock->stream.last_received = MAX(sock->stream.last_received, seq - 1);

			//printf("in processTCPPacket, next_expected is:%d\n", sock->stream.next_expected);
		}
		else {
			sock->state = CLOSED;
		}
		goto normal_return;

	case SYN_SENT:
		//printf("state:SYN_SENT\n");
		if (flags == (TH_SYN | TH_ACK) && ack > sock->stream.last_sent)
		{
			sock->dst_port = src_port;
			initStreamReceive(sock, seq);
			
			sock->stream.last_written = MAX(sock->stream.last_written, ack - 1);
			sock->stream.last_acked = MAX(sock->stream.last_acked, ack - 1);

			initTCPBuffer(&sock->stream.send_buffer, ack);
			initTCPBuffer(&sock->stream.receive_buffer, seq + 1);
			sendTCPPacket(sockfd, 0, sock->stream.last_sent + 1, TH_ACK, buf);
			//printf("I SENT ACK PACKET TO CONNECT\n");
			sock->state = ESTABLISHED;
		}
		goto normal_return;
	
	case LISTEN:
		//printf("state:LISTEN\n");
		if (flags == TH_SYN) {
			pushListenQueue(sockfd, seq, src_ip, dst_ip, src_port);
			//printf("socket%d is pushed into listen_queue\n", sockfd);
		}
		goto normal_return;

	case ESTABLISHED:
		//printf("state:ESTABLISHED\n");
		if (flags == TH_FIN) {
			sock->state = CLOSE_WAIT;
			sock->stream.last_received = MAX(sock->stream.last_received, seq);
			sock->stream.last_acked = MAX(sock->stream.last_acked, ack - 1);
			insertBufferList(sock->stream.receive_buffer.list, seq, 1, TH_FIN);
			insertBufferList(sock->stream.send_buffer.list, sock->stream.last_sent + 1, 0, TH_ACK);
			maintainReceiveBuffer(sockfd);
			sendTCPPacket(sockfd, 0, sock->stream.last_sent + 1, TH_ACK, buf);
		}
		else if (flags == (TH_SYN | TH_ACK) && seq <= sock->stream.last_acked) {
			sendTCPPacket(sockfd, 0, ack, TH_ACK, buf);
		}
		else if (flags == TH_ACK) {
			goto normal_reply;
		}
		goto normal_return;


	case FIN_WAIT1:
		//printf("state:FIN_WAIT1\n");
		if (flags == TH_ACK) {
			if (sock->stream.last_sent == ack - 1) {
				sock->state = FIN_WAIT2;
				gettimeofday(&finwait[sockfd], NULL);
				sock->stream.last_received = MAX(sock->stream.last_received, seq + len - 1);
				sock->stream.last_acked = MAX(sock->stream.last_acked, ack - 1);
				maintainReceiveBuffer(sockfd);
				maintainSendBuffer(sockfd);
			}
			else {
				goto normal_reply;
			}
		}
		goto normal_return;

	case FIN_WAIT2:
		//printf("FIN_WAIT2\n");
		if (flags == TH_ACK) {
			goto normal_reply;
		}
		else if (flags == TH_FIN | TH_ACK) {
			// from FIN_WAIT1
			sock->state = TIME_WAIT;
			sock->stream.last_received = MAX(sock->stream.last_received, seq);
			sock->stream.last_acked = MAX(sock->stream.last_acked, ack - 1);
			insertBufferList(sock->stream.receive_buffer.list, seq, 1, TH_FIN);
			insertBufferList(sock->stream.send_buffer.list, sock->stream.last_sent + 1, 0, TH_ACK);
			maintainReceiveBuffer(sockfd);
			sendTCPPacket(sockfd, 0, sock->stream.last_sent + 1, TH_ACK, buf);
			gettimeofday(&timewait[sockfd], NULL);
		}
		goto normal_return;

	case TIME_WAIT:
	case CLOSE_WAIT:
		//printf("state:TIME_WAIT/CLOSE_WAIT\n");
		goto normal_reply;

	case LAST_ACK:
		//printf("state:LAST_ACK\n");
		if (flags == TH_ACK) {
			if (ack == sock->stream.last_sent + 1) {
				sock->valid = 0;
				sock->state = CLOSED;
				goto normal_return;
			}
			goto normal_reply;
		}
		goto normal_return;

	default:
		fprintf(stderr, "invalid state in processTCPPacket");
		goto normal_return;
	}
	pthread_mutex_unlock(&socket_mutex[sockfd]);
	return;

normal_reply:
	//printf("normal_reply\n");
	sock->window = window;
	sock->stream.last_acked = MAX(sock->stream.last_acked, ack - 1);
	sock->stream.last_received = MAX(sock->stream.last_received, seq + len - 1);
	
	if (seq == sock->stream.next_expected) {
		if (len) {
#ifdef DEBUG
			printf("IN NORMAL REPLY, len is:%d\n", len);
			printf("\033[31m seq is:%d \n\033[0m", seq);
			printf("\033[31m ack is:%d \n\033[0m", ack);
#endif // DEBUG
			//printf("and the content:%s\n", payload);
			if (insertBufferList(sock->stream.receive_buffer.list, seq, len, TH_ACK) == 0) {
				writeReceiveBuffer(sockfd, len, seq, payload);
			}
		}
		
		maintainReceiveBuffer(sockfd);
		
		maintainSendBuffer(sockfd);
	}
	if (len) {
		sendTCPPacket(sockfd, 0, sock->stream.last_sent + 1, TH_ACK, buf);
	}

normal_return:
	pthread_mutex_unlock(&socket_mutex[sockfd]);
	return;
}

void* TCPMainThread(void* arg) {
	while (1) {
		//only for debugging, I will remove it later
		// sleep(1);
		TCPThreadRoutine();
	}
	return NULL;
}