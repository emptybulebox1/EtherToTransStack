#include <transport/tcp.h>
#include <network/ip.h>
#include <stdio.h>
#include <network/util.h>
#include <malloc.h>
#include <string.h>
#include <math.h>
#include <pthread.h>
#include <netinet/tcp.h>


struct buffer_list Blist[MAX_BUF_LIST_SZ];
struct Socket Sockets[MAX_SOCKET_SZ];
struct tcp_send_queue_entry tcp_send_queue[MAX_SOCKET_SZ][MAX_TCP_QUEUE_SZ];
int tcp_send_queue_front[MAX_SOCKET_SZ];
int tcp_send_queue_back[MAX_SOCKET_SZ];
struct timeval last_retrans[MAX_SOCKET_SZ];

pthread_mutex_t TCP_queue_lock[MAX_SOCKET_SZ];


#define MAX(a,b) ((a)>(b) ? (a) : (b))
#define MIN(a,b) ((a)<(b) ? (a) : (b))

void makeTCPPacket(const struct in_addr src_ip, const struct in_addr dst_ip,
	const unsigned short src_port, const unsigned short dst_port,
	const unsigned int seq, const unsigned int ack, unsigned char flags,
	unsigned short window, const int len, const void* buf, unsigned char* pkt) 
{
	struct tcphdr* tcp_hdr = (struct tcphdr* )pkt;
	tcp_hdr->source = htons(src_port);
	tcp_hdr->dest = htons(dst_port);
	tcp_hdr->seq = htonl(seq);
	tcp_hdr->ack_seq = htonl(ack);
	//I'm not sure if this line of code can run correctly...
	tcp_hdr->th_flags = flags;
	tcp_hdr->window = htons(window);
	//ignored...
	tcp_hdr->urg_ptr = 0;
	tcp_hdr->doff = 5;
	memcpy(pkt + sizeof(struct tcphdr), buf, len);
	tcp_hdr->check = tcp_checksum(src_ip, dst_ip, len, tcp_hdr, pkt + sizeof(struct tcphdr));
}

int sendTCPPacket(const int sockfd, const int len, const int seq,
	const unsigned char flags, const void* buf)
{
	pthread_mutex_lock(&TCP_queue_lock[sockfd]);

	int back = tcp_send_queue_back[sockfd];
	struct tcp_send_queue_entry* tsqe = &tcp_send_queue[sockfd][back];
	back = (back + 1) == MAX_TCP_QUEUE_SZ ? 0 : (back + 1);
	if (back == tcp_send_queue_front[sockfd]) {
		printf("queue is full\n");
		pthread_mutex_unlock(&TCP_queue_lock[sockfd]);
		return -1;
	}
	tsqe->len = len; tsqe->seq = seq; tsqe->flags = flags;
	memcpy(tsqe->payload, buf, len);
	tcp_send_queue_back[sockfd] = back;

	pthread_mutex_unlock(&TCP_queue_lock[sockfd]);

	int lst_sent = 0;
	if ((flags & TH_SYN) || (flags & TH_FIN)) {
		lst_sent = (len + seq);
		Sockets[sockfd].stream.last_sent = 
			MAX(Sockets[sockfd].stream.last_sent, lst_sent);
	}
	else {
		lst_sent = (len + seq - 1);
		Sockets[sockfd].stream.last_sent =
			MAX(Sockets[sockfd].stream.last_sent, lst_sent);
	}
	return 0;
}

int writeSendBuffer(const int sockfd, const int len, const int seq, const void* buf)
{
	//printf("writeSendBuffer\n");
	Sockets[sockfd].stream.last_written =
		MAX(Sockets[sockfd].stream.last_written, len + seq - 1);

	//print some message of what u want to send, check if the stream was transmitted into packet successfully
	//printf("I WANT TO SEND:%s\n", (char*)buf);
	struct tcp_buffer* tcp_buf = &Sockets[sockfd].stream.send_buffer;
	int old_back, new_back;
	old_back = tcp_buf->back;
	new_back = old_back + len;
	

	if (new_back < MAX_BUF_SZ) {
		memcpy(tcp_buf->buf + old_back, buf, len);
		tcp_buf->back = new_back;
	}
	else {
		int remain = MAX_BUF_SZ - old_back;
		memcpy(tcp_buf->buf + old_back, buf, remain);
		memcpy(tcp_buf->buf, buf + remain, len - remain);
		tcp_buf->back = new_back - MAX_BUF_SZ;
	}

	return 0;
}

//writeReceiveBuffer(sockfd, len, seq, payload);
int writeReceiveBuffer(const int sockfd, const int len, const int seq, const void* buf) 
{
	int old_back, new_back;
	struct tcp_buffer* tcp_buf = &Sockets[sockfd].stream.receive_buffer;
	Sockets[sockfd].stream.last_received =
		MAX(Sockets[sockfd].stream.last_received, len + seq - 1);

	

	old_back = TCPBufferPos(tcp_buf, seq);
	new_back = old_back + len;
	if (new_back < MAX_BUF_SZ) {
		memcpy(tcp_buf->buf + old_back, buf, len);
	}
	else {
		int remain = MAX_BUF_SZ - old_back;
		memcpy(tcp_buf->buf + old_back, buf, remain);
		memcpy(tcp_buf->buf, buf + remain, len - remain);
		new_back -= MAX_BUF_SZ;
	}

	if (getSeq(tcp_buf, new_back) > getSeq(tcp_buf, tcp_buf->back)) {
		tcp_buf->back = new_back;
	}
	return 0;
}

int checkRetrans(int sockfd) {
	struct Socket* s_ptr = &Sockets[sockfd];
	struct buffer_list* cur, * list;
	struct timeval timestamp;
	int window = s_ptr->window;
	if (s_ptr->valid == 0 || s_ptr->state == CLOSED || s_ptr->dst_port == -1 || s_ptr->src_port == -1) {
		//printf("error at checkRetrans\n");
		return -1;
	}
	if ((list = s_ptr->stream.send_buffer.list) == NULL) {
		fprintf(stderr, "error at checkRetrans: got a NULL list ");
		fprintf(stderr, "sockfd is: %d\n", sockfd);
		return -1;
	}
	cur = list->next;
	gettimeofday(&timestamp, NULL);

	if (timestamp.tv_sec - last_retrans[sockfd].tv_sec >= (TCP_RETRANS_THER-1)) {
		gettimeofday(&last_retrans[sockfd], NULL);
	}
	else {
		return 0;
	}

	while (cur) {
		if (s_ptr->stream.last_acked < cur->seq) {
			//if (timestamp.tv_sec - cur->ts.tv_sec > (TCP_RETRANS_THER - 2)) {
				cur->retrans++;
				cur->ts = timestamp;
				int pos = TCPBufferPos(&s_ptr->stream.send_buffer, cur->seq);
				if (sendTCPPacket(sockfd, cur->len, cur->seq, cur->flags, s_ptr->stream.send_buffer.buf + pos) < 0) {
					return -1;
				}
				return 0;
			//}
		}
		cur = cur->next;
	}
	return 0;
}

int maintainSendBuffer(int sockfd) {
	struct tcp_buffer* tcp_buf = &Sockets[sockfd].stream.send_buffer;
	struct buffer_list* cur, * last, * list;
	if ((list = tcp_buf->list) == NULL) {
		fprintf(stderr, "maintainSendBuffer got a null list ");
		fprintf(stderr, "sockfd is : %d\n", sockfd);
		return -1;
	}

	last = list; cur = last->next;
	while (cur && (cur->seq <= Sockets[sockfd].stream.last_acked)) {
		tcp_buf->front += cur->len;
		if (tcp_buf->front >= MAX_BUF_SZ) {
			tcp_buf->front -= MAX_BUF_SZ;
		}
		tcp_buf->offset += cur->len;
		last = cur;
		cur = cur->next;
		deleteBufferList(list, last);
	}
	return 0;
}

int maintainReceiveBuffer(int sockfd) {
	struct Socket* s_ptr = &Sockets[sockfd];
	struct tcp_buffer* tcp_buf = &s_ptr->stream.receive_buffer;
	struct buffer_list* cur, * last;
	if (tcp_buf->list == NULL) {
		fprintf(stderr, "maintainReceiveBuffer got null list ");
		fprintf(stderr, "sockfd is : %d\n", sockfd);
		return -1;
	}
	last = tcp_buf->list;
	cur = last->next;

	while (cur && (cur->seq <= s_ptr->stream.next_expected)) {
		//printf("in maintainReceiveBuffer1, next_expected is:%d\n", s_ptr->stream.next_expected);
		//printf("\033[31m in maintainReceiveBuffer1, next_expected is:%d \n\033[0m", s_ptr->stream.next_expected);
		//printf("\033[31m seq is %d; len is %d \n\033[0m", cur->seq, cur->len);
		s_ptr->stream.next_expected = 
			MAX(s_ptr->stream.next_expected, (cur->seq + cur->len));
		//problem happens here
		//printf("in maintainReceiveBuffer, next_expected is:%d\n", s_ptr->stream.next_expected);
		//printf("\033[31m \n\033[0m");
		cur = cur->next;
	}
	return 0;
}

int checkSendBuffer(int sockfd) {
	if (Sockets[sockfd].valid == 0) {
		printf("invalid sockfd in checkSendBuffer\n");
		return -1;
	}
	int state = Sockets[sockfd].state;
	if (state == CLOSED || state == LISTEN || state == SYN_RECV || state == SYN_SENT) {
		return 0;
	}
	
	struct Socket* sock = &Sockets[sockfd];
	struct tcp_buffer* tcp_buf = &sock->stream.send_buffer;
	size_t start = sock->stream.last_sent + 1;
	size_t _end = MIN(sock->stream.last_written, sock->stream.last_acked + MAX_WIN_SZ);
	_end = MIN(_end, start + (MAX_WIN_SZ >> 1) - 1);
	if (sock->window >> 1 == 0) {
		printf("socket window is too small ...\n");
		return -1;
	}
	_end = MIN(_end, start + (sock->window >> 1) - 1);

	int winsz = MAX_WIN_SZ - (sock->stream.last_received - sock->stream.next_expected + 1);
	if (winsz < (MAX_WIN_SZ >> 2)) {
		return 0;
	}
	static struct timeval checkwin;
	gettimeofday(&checkwin, NULL);

	static unsigned char payload[MAX_TCP_PAYLOAD + 16];
	for (int i = start; i <= _end; i += MAX_TCP_PAYLOAD) {
		int seq = i;
		int len;
		if (seq + MAX_TCP_PAYLOAD - 1 <= _end) {
			len = MAX_TCP_PAYLOAD;
		}
		else {
			len = _end - seq + 1;
		}
		if (len > 0) {
			insertBufferList(tcp_buf->list, seq, len, TH_ACK);
			int l = TCPBufferPos(tcp_buf, seq);
			int r = l + len;
			if (r < MAX_BUF_SZ) {
				memcpy(payload, tcp_buf->buf + l, len);
			}
			else {
				int remain = MAX_BUF_SZ - l;
				memcpy(payload, tcp_buf->buf + l, remain);
				memcpy(payload + remain, tcp_buf->buf, len - remain);
			}
			sendTCPPacket(sockfd, len, seq, TH_ACK, payload);
			//printf("send:%s\t", payload);
			sock->window -= len;
		}
	}
	return 0;
}



/**
* functions to get checksum of a tcp packet
*/
unsigned short tcp_checksum(struct in_addr src_ip, struct in_addr dst_ip,//little endian ip
	int len, struct tcphdr* tcp_hdr, void* tcp_payload)
{
	//we assume that tcp header do not have option section, and we get pseudo header based on this assumption
	//printf("there must be a lot of error!\n");
	struct tcp_pseudo_hdr* p_hdr = malloc(sizeof(struct tcp_pseudo_hdr));
	unsigned long long int check_sum = 0;
	int i = 0;
	unsigned short* pt = (unsigned short*)p_hdr;

	p_hdr->len = htons(len);
	p_hdr->proto = IPPROTO_TCP;  
	p_hdr->zeros = 0;
	p_hdr->src_ip_addr = src_ip;
	p_hdr->dst_ip_addr = dst_ip;
	//print_ip_addr((void*) ( & (p_hdr->src_ip_addr)));
	
	for (i = 0; i < (sizeof(struct tcp_pseudo_hdr)/sizeof(short)); ++i, ++pt) {
		check_sum += *pt;
	}

	pt = (unsigned short*)tcp_hdr;
	for (i = 0; i < (sizeof(struct tcphdr) / sizeof(short)); ++i, ++pt) {
		check_sum += *pt;
	}

	//I am not sure at all
	pt = (unsigned short*)tcp_payload;
	for (i = 0; i < (len >> 1); ++i, ++pt) {
		check_sum += *pt;
	}
	if (len & 1) {
		check_sum += *((unsigned char*)(pt));
	}

	for (; check_sum >> 16; check_sum = check_sum >> 16) {
		check_sum = (check_sum & 0xffff) + (check_sum >> 16);
	}
	check_sum = ~check_sum;
	free(p_hdr);
	return ((unsigned short)check_sum);
}
/**
* functions for Socket
*/
void initStreamSend(struct Socket* sock, int num) {
	sock->stream.last_acked = num;
	sock->stream.last_written = num;
	sock->stream.last_sent = num;
}

void initStreamReceive(struct Socket* sock, int num) {
	sock->stream.last_read = num;
	sock->stream.last_received = num;
	sock->stream.next_expected = num + 1;
}

/*
* functions for bufferlist
*/
int findFreeBufferListID() {
	for (int i = 0; i < MAX_BUF_LIST_SZ; ++i) {
		if (Blist[i].valid == 0) {
			return i;
		}
	}
	return -1;
}

int initBufferList(struct buffer_list** list) {
	int id = findFreeBufferListID();
	if (id == -1) {
		fprintf(stderr, "no enough space for buffer list\n");
		return -1;
	}
	Blist[id].seq = -1; Blist[id].len = 0;
	Blist[id].sent = -1; Blist[id].valid = 1;
	Blist[id].ts.tv_sec = 1 << 29;
	Blist[id].next = NULL;
	*list = &Blist[id];
	return 0;
}

int insertBufferList(struct buffer_list* head, int seq, int len, const unsigned char flags)
{
	//printf("IN INSERTBUFFERLIST, length of this packet is :%d\n", len);
	struct buffer_list* list, * last, * cur;
	int id;
	if ((list = head) == NULL) {
		fprintf(stderr, "head in insertBufferList is null\n");
		return -1;
	}
	last = list;
	cur = last->next;
	while (cur) {
		if (cur->seq == seq) {
			//printf("repeated buffer\n");
			return 1;
		}
		else if (last->seq <= seq && seq <= cur->seq) {
			break;
		}	
		last = last->next;
		cur = cur->next;
	}
	if ((id = findFreeBufferListID()) < 0) {
		fprintf(stderr, "no enough bufferlist in insertBufferList\n");
		return -1;
	}
	Blist[id].seq = seq; Blist[id].len = len;
	Blist[id].valid = 1; Blist[id].sent = 0;
	Blist[id].flags = flags;
	Blist[id].next = cur;
	last->next = &Blist[id];
	gettimeofday(&Blist[id].ts, NULL);

	return 0;
}

int deleteBufferList(struct buffer_list* last, struct buffer_list* cur)
{
	if (cur == NULL || last == NULL || last->next != cur || cur->seq == -1) {
		fprintf(stderr, "error in deleteBufferList\n");
		return -1;
	}
	struct buffer_list* next = cur->next;
	last->next = next; cur->valid = 0; cur->next = NULL; cur->sent = 0;

	return 0;
}

/*
* functions for buffer
*/
void initTCPBuffer(struct tcp_buffer* tcp_buf, int offset) {
	tcp_buf->front = 0;
	tcp_buf->back = 0;
	tcp_buf->offset = offset;
}

int TCPBufferLen(struct tcp_buffer* tcp_buf) {
	if (!tcp_buf) {
		printf("NULL ptr in TCPBufferLen\n");
		return -1;
	}
	int front = tcp_buf->front, back = tcp_buf->back;
	if (back >= front) {
		return MAX_BUF_SZ - (back - front) - 1;
	}
	return (front - back - 1);
}

//return tcp_buffer pos with a given seq
int TCPBufferPos(struct tcp_buffer* tcp_buf, int seq) {
	int pos = tcp_buf->front - tcp_buf->offset + seq;
	if (pos >= (MAX_BUF_SZ << 1) || pos < 0) {
		//printf("invalid buffer pos\n");
		return -1;
	}
	if (pos >= MAX_BUF_SZ) {
		return pos - MAX_BUF_SZ;
	}
	return pos;
}

int getSeq(struct tcp_buffer* tcp_buf, int pos) {
	int seq = pos - tcp_buf->front + tcp_buf->offset;
	int ret = (pos >= tcp_buf->front) ? seq : seq + MAX_BUF_SZ;

	return ret;
}

/**
* functions for listen queue
*/
int listenQueueLen(int sockfd) {
	int front = Sockets[sockfd].l_queue.front;
	int back = Sockets[sockfd].l_queue.back;
	if (front <= back) {
		return back - front;
	}
	return MAX_LISTEN_QUEUE_SZ - (front - back);
}

void initListenQueue(int sockfd, int backlog) {
	Sockets[sockfd].l_queue.back = 0;
	Sockets[sockfd].l_queue.front = 0;
	Sockets[sockfd].l_queue.backlog = backlog;
}

int pushListenQueue(int sockfd, int seq, struct in_addr src_ip, struct in_addr dst_ip, int port)
{
	struct listen_queue* lq = &Sockets[sockfd].l_queue;
	int back = lq->back;
	if (listenQueueLen(sockfd) > lq->backlog) {
		return -1;//throw the connection packet away.
	}
	lq->queue[back].src_ip = src_ip;
	lq->queue[back].dst_ip = dst_ip;
	lq->queue[back].seq = seq;
	lq->queue[back].port = port;
	back = ((back + 1) == MAX_LISTEN_QUEUE_SZ) ? 0 : (back + 1);
	lq->back = back;
	return 0;
}

int popListenQueue(int sockfd, struct in_addr* src_ip, struct in_addr* dst_ip, int* port, int* seq)
{
	struct listen_queue* lq = &Sockets[sockfd].l_queue;
	int front = lq->front;
	int back = lq->back;
	if (front == back) {
		// you cannot have any out put here, otherwise the terminal will be blown up
		return -1;
	}
	*seq = lq->queue[front].seq;
	*port = lq->queue[front].port;
	*src_ip = lq->queue[front].src_ip;
	*dst_ip = lq->queue[front].dst_ip;
	
	front = ((front + 1) == MAX_LISTEN_QUEUE_SZ) ? 0 : (front + 1);
	lq->front = front;
	//printf("success!!!!!\n");
	return 0;
}