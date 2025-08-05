/**
* @file socket.c
* my own implementation of socket
*/
#include <transport/socket.h>
#include <transport/tcp.h>
#include <network/ip.h>
#include <sys/socket.h>
#include <stdio.h>
#include <sys/time.h>
#include <pthread.h>
#include <network/routing.h>
#include <network/device.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>


int socket_id = 0;
extern int add_dev_cnt;
struct sockaddr_in SockaddrIn;
struct addrinfo Addrinfo;

/**
* some helper functions (but they should not appear in socket.h)
*/
#define IS_MY_TCP_SOCK(sockfd) \
	(sockfd >= SOCK_OFFSET && (sockfd < MAX_SOCKET_SZ + SOCK_OFFSET))

#define ADDR_LENGTH_CHECK(address_len) \
	if (sizeof(struct sockaddr) != address_len) { \
		fprintf(stderr, "address_len is wrong!\n");	\
		return -1; \
	}

#define SOCK_VALID_CHECK(sockfd, func_name) \
	if(Sockets[sockfd].valid == 0){ \
		pthread_mutex_unlock(&socket_mutex[sockfd]); \
		printf("invalid socket in function: %s!\n", func_name); \
		return -1;\
	}


int find_free_socket_id() {
	//return -1 if there's no any free socket
	for (int i = 0; i < MAX_SOCKET_SZ; ++i) {
		if (Sockets[i].valid == 0) {
			return i;
		}
	}
	return -1;
}
void clean_socket(int sockfd) {
	// set all values to default...
	Sockets[sockfd].dst_ip.s_addr = 0;
	Sockets[sockfd].dst_ip.s_addr = 0;
	Sockets[sockfd].dst_port = -1;
	Sockets[sockfd].src_port = -1;
}


int __wrap_socket(int domain, int type, int protocol) {
	//printf("__wrap_socket\n");
	if (domain == AF_INET && type == SOCK_STREAM) {
		int sockfd = -1;
		if ((sockfd = find_free_socket_id()) < 0) {
			fprintf(stderr, "no enough socket in socket\n");
			return -1;
		}
		clean_socket(sockfd);
		Sockets[sockfd].state = CLOSED;
		Sockets[sockfd].valid = 1;
		Sockets[sockfd].window = MAX_WIN_SZ;

		gettimeofday(&last_retrans[sockfd], NULL);//setting timeout

		initStreamSend(&Sockets[sockfd], -1);
		initStreamReceive(&Sockets[sockfd], -1);
		initBufferList(&Sockets[sockfd].stream.receive_buffer.list);
		initBufferList(&Sockets[sockfd].stream.send_buffer.list);
		
		return sockfd + SOCK_OFFSET;
	}
	else {
		return socket(domain, type, protocol);
	}

}

int __wrap_bind(int socket, const struct sockaddr* address,
	socklen_t address_len)
{
	if (address->sa_family == AF_INET && IS_MY_TCP_SOCK(socket))
	{
		socket -= SOCK_OFFSET;

		ADDR_LENGTH_CHECK(address_len);

		pthread_mutex_lock(&socket_mutex[socket]);

		SOCK_VALID_CHECK(socket, "__wrap_bind");

		struct sockaddr_in* in_addr = (struct sockaddr_in*)address;
		if (Sockets[socket].state != CLOSED || Sockets[socket].src_port != -1) {
			pthread_mutex_unlock(&socket_mutex[socket]);
			fprintf(stderr, "wrong state/src_port socket in bind\n"); return -1;
		}

		Sockets[socket].src_port = ntohs(in_addr->sin_port);
		Sockets[socket].src_ip = in_addr->sin_addr;
		

		pthread_mutex_unlock(&socket_mutex[socket]);
		return 0;
	}
	else {
		return bind(socket, address, address_len);
	}
}

int __wrap_listen(int socket, int backlog) {
	//printf("__wrap_listen\n");
	if (IS_MY_TCP_SOCK(socket)) {
		socket -= SOCK_OFFSET;
		pthread_mutex_lock(&socket_mutex[socket]);
		SOCK_VALID_CHECK(socket, "__wrap_listen");
		if (Sockets[socket].state != CLOSED || Sockets[socket].src_port == -1 || Sockets[socket].dst_port != -1) {
			pthread_mutex_unlock(&socket_mutex[socket]);
			fprintf(stderr, "wrong state in function __wrap_listen\n"); return -1;
		}
		backlog = (backlog < 0) ? 0 : backlog;
		//printf("backlog number: %d\n", backlog);
		if (backlog >= MAX_LISTEN_QUEUE_SZ) {
			pthread_mutex_unlock(&socket_mutex[socket]);
			fprintf(stderr, "exceed max backlog size in function __wrap_listen\n"); return -1;
		}
		initListenQueue(socket, backlog);
		Sockets[socket].state = LISTEN;

		pthread_mutex_unlock(&socket_mutex[socket]);
		return 0;
	}
	else {
		return listen(socket, backlog);
	}
}

int __wrap_connect(int socket, const struct sockaddr* address,
	socklen_t address_len) 
{
	//printf("__wrap_connect\n");
	if (IS_MY_TCP_SOCK(socket)) {
		socket -= SOCK_OFFSET;
		pthread_mutex_lock(&socket_mutex[socket]);

		//check
		ADDR_LENGTH_CHECK(address_len);
		SOCK_VALID_CHECK(socket, "__wrap_connect");
		if (Sockets[socket].state != CLOSED || Sockets[socket].src_port != -1) {
			pthread_mutex_unlock(&socket_mutex[socket]);
			fprintf(stderr, "wrong state in function __wrap_connect\n"); return -1;
		}
		if (!add_dev_cnt) {
			pthread_mutex_unlock(&socket_mutex[socket]);
			fprintf(stderr, "no device in function __wrap_connect\n"); return -1;
		}

		//send tcp handshake packet
		struct sockaddr_in* in_addr = (struct sockaddr_in*)address;
		//should I check routing table?
		struct Socket* sockpt = &Sockets[socket];

		int rand = 0;

		sockpt->src_ip.s_addr = add_device_ipaddr[rand];

		sockpt->src_port = rand & 0xffff;
		sockpt->dst_ip = in_addr->sin_addr;
		sockpt->dst_port = htons(in_addr->sin_port);

		initStreamSend(sockpt, rand & 0xffff);

		// send SYN, change state to SYN_SENT
		
		insertBufferList(sockpt->stream.send_buffer.list, sockpt->stream.last_sent + 1, 0, TH_SYN);
		sockpt->state = SYN_SENT;

		unsigned char buf[2];
		sendTCPPacket(socket, 0, sockpt->stream.last_sent + 1, TH_SYN, buf);

		pthread_mutex_unlock(&socket_mutex[socket]);

		//WAIT UNTIL SYN|ACK, change the status into ESTAB, or CLOSED if timeout
		struct timeval cur, ts;
		gettimeofday(&ts, NULL);
		while (1) {
			gettimeofday(&cur, NULL);
			if (cur.tv_sec - ts.tv_sec > CONNECT_TIMEOUT + 1) {
				printf("timeout in SYN_SENT\n");
				goto connect_failed;
			}
			pthread_mutex_lock(&socket_mutex[socket]);
			if (sockpt->state == ESTABLISHED) {
				pthread_mutex_unlock(&socket_mutex[socket]);
				return 0;
				//success!
			}
			pthread_mutex_unlock(&socket_mutex[socket]);
		}
	connect_failed:
		pthread_mutex_lock(&socket_mutex[socket]);
		sockpt->state = CLOSED;
		sockpt->dst_ip.s_addr = 0;
		sockpt->dst_port = -1;
		pthread_mutex_unlock(&socket_mutex[socket]);
		return -1;
	}
	else {
		return connect(socket, address, address_len);
	}
}

int __wrap_accept(int socket, struct sockaddr* address, socklen_t* address_len)
{
	if (IS_MY_TCP_SOCK(socket)) {
		socket -= SOCK_OFFSET;
		pthread_mutex_lock(&socket_mutex[socket]);
		SOCK_VALID_CHECK(socket, "__wrap_accept");
		struct Socket* old_sock = &Sockets[socket];
		if (old_sock->state != LISTEN || old_sock->dst_port != -1) {
			pthread_mutex_unlock(&socket_mutex[socket]);
			return -1;
		}
		int newsockfd;
		if ((newsockfd = find_free_socket_id()) < 0) {
			pthread_mutex_unlock(&socket_mutex[socket]);
			return -1;
		}
		struct Socket* new_sock = &Sockets[newsockfd];
		int dst_port, seq;
		struct in_addr src_ip, dst_ip;
		struct timeval ts, cur;
		pthread_mutex_unlock(&socket_mutex[socket]);
		gettimeofday(&ts, NULL);// this function is thread unsafe

		int rv = 0;
		while (1) {
			pthread_mutex_lock(&socket_mutex[socket]);
			rv = popListenQueue(socket, &dst_ip, &src_ip, &dst_port, &seq);
			pthread_mutex_unlock(&socket_mutex[socket]);
			if (rv != -1) break;

			gettimeofday(&cur, NULL);
			if (cur.tv_sec - ts.tv_sec > ACCEPT_TIMEOUT) {
				printf("accept timeout.\n");
				return -1;
			}
		}
		pthread_mutex_lock(&socket_mutex[socket]);
		pthread_mutex_lock(&socket_mutex[newsockfd]);

		//printf("We try to find newsocket\n");
		struct sockaddr_in* inaddr = (struct sockaddr_in*)address;
		inaddr->sin_port = dst_port;
		inaddr->sin_addr.s_addr = dst_ip.s_addr;
		*address_len = sizeof(struct sockaddr_in);

		new_sock->src_ip = src_ip;
		char buf[2];
		int tmp;
		srand(time(NULL));
		while ((tmp = rand() & 0xffff) == old_sock->src_port);

		//initialize new_sock
		new_sock->state = SYN_RECV; 
		old_sock->state = LISTEN;

		new_sock->window = MAX_WIN_SZ; new_sock->valid = 1;

		new_sock->src_port = tmp;	new_sock->dst_ip = dst_ip;	new_sock->dst_port = dst_port;

		initStreamReceive(new_sock, seq); initStreamSend(new_sock, rand() & 0xfff);
		initBufferList(&new_sock->stream.receive_buffer.list);
		initBufferList(&new_sock->stream.send_buffer.list);
		
		//change the state of old sock
		old_sock->dst_ip.s_addr = 0; 
		old_sock->dst_port = -1;

		//printf("send SYN|ACK to establish client\n");
		insertBufferList(new_sock->stream.send_buffer.list, new_sock->stream.last_sent + 1, 0, TH_SYN | TH_ACK);
		sendTCPPacket(newsockfd, 0, new_sock->stream.last_sent + 1, TH_SYN | TH_ACK, buf);
		gettimeofday(&last_retrans[newsockfd], NULL);

		pthread_mutex_unlock(&socket_mutex[socket]);
		pthread_mutex_unlock(&socket_mutex[newsockfd]);
		
		gettimeofday(&ts, NULL);
		while (1) {
			gettimeofday(&cur, NULL);
			if (cur.tv_sec - ts.tv_sec >= CONNECT_TIMEOUT) {
				printf("connection timeout \n");
				return -1;
			}
			pthread_mutex_lock(&socket_mutex[newsockfd]);
			if (new_sock->state == ESTABLISHED) {
				pthread_mutex_unlock(&socket_mutex[newsockfd]);
				//printf("accept succeed! we use socket%d as newsocket\n", newsockfd);
				return newsockfd + SOCK_OFFSET;
			}
			pthread_mutex_unlock(&socket_mutex[newsockfd]);
		}
		return -1;
	}
	else {
		return accept(socket, address, address_len);
	}
}

ssize_t __wrap_read(int fildes, void* buf, size_t nbyte) {
	//printf("__wrap_read\n");
	if (IS_MY_TCP_SOCK(fildes)) {
		fildes -= SOCK_OFFSET;
		pthread_mutex_lock(&socket_mutex[fildes]);
		SOCK_VALID_CHECK(fildes, "__wrap_read");
		struct Socket* sock = &Sockets[fildes];
		int state = sock->state;
		if (state != ESTABLISHED && state != FIN_WAIT1 && state != FIN_WAIT2 && 
			state != TIME_WAIT && state != CLOSE_WAIT) {
			pthread_mutex_unlock(&socket_mutex[fildes]);
			return 0;
		}
		nbyte = MIN(nbyte, (MAX_WIN_SZ >> 1));
		
		int front_seq, front;
		struct tcp_buffer* rcv_buf = &sock->stream.receive_buffer;
		struct buffer_list* list = rcv_buf->list, * cur = NULL;
		int remain = nbyte;
		struct timeval ts, cur_ts;


		pthread_mutex_unlock(&socket_mutex[fildes]);
		gettimeofday(&ts, NULL);
		int i = 0;
		while (remain > 0) {
			pthread_mutex_lock(&socket_mutex[fildes]);
			front_seq = getSeq(rcv_buf, rcv_buf->front);
			cur = list->next;
			if (cur == NULL || !(cur->seq <= front_seq && front_seq < cur->seq + cur->len)) {
				pthread_mutex_unlock(&socket_mutex[fildes]);
				gettimeofday(&cur_ts, NULL);
				if (((cur_ts.tv_sec - ts.tv_sec) * 1000000 + (cur_ts.tv_usec - ts.tv_usec)) >= 10000000) {
					break;
				}
					
				
				continue;
			}

			while (remain > 0) {
				front_seq = getSeq(rcv_buf, rcv_buf->front);
				cur = list->next;
				if (cur == NULL || !(cur->seq <= front_seq && front_seq < cur->seq + cur->len) || (cur->flags & TH_FIN))
					break;
				front = rcv_buf->front;
				remain--;
				rcv_buf->front++;
				rcv_buf->offset++;
				if (rcv_buf->front == MAX_BUF_SZ) {
					rcv_buf->front = 0;
				}
				((unsigned char*)buf)[i++] = rcv_buf->buf[front];
				if (cur->seq + cur->len == front_seq + 1) {
					deleteBufferList(list, cur);
				}
			}
			gettimeofday(&ts, NULL);
			pthread_mutex_unlock(&socket_mutex[fildes]);
			break;
		}
		pthread_mutex_lock(&socket_mutex[fildes]);
		//printf("\033[32msock->stream.last_read:%d\n\033[0m", sock->stream.last_read);
		sock->stream.last_read = MAX(sock->stream.last_read, getSeq(rcv_buf, rcv_buf->front) - 1);
		//printf("\033[32msock->stream.last_read:%d\n\033[0m", sock->stream.last_read);
		pthread_mutex_unlock(&socket_mutex[fildes]);
		return nbyte - remain;
	}
	else {
		return read(fildes, buf, nbyte);
	}
}

static char prev_buf[15008];

ssize_t __wrap_write(int fildes, const void* buf, size_t nbyte) {
	//printf("__wrap_write\n");
	if (IS_MY_TCP_SOCK(fildes)) {
		fildes -= SOCK_OFFSET;
		pthread_mutex_lock(&socket_mutex[fildes]);
		SOCK_VALID_CHECK(fildes, "__wrap_write");
		struct Socket* sock = &Sockets[fildes];
		if (sock->state != ESTABLISHED) {
			pthread_mutex_unlock(&socket_mutex[fildes]);
			return -1;
		}
		
		nbyte = MIN(nbyte, (MAX_WIN_SZ >> 1));

		int len = MIN(TCPBufferLen(&sock->stream.send_buffer), nbyte);
		int seq = getSeq(&sock->stream.send_buffer, sock->stream.send_buffer.back);
		
		// 有时会将一行内容重复写
		//printf("\033[31min write, nbyte:%d, seq:%d, content:%s\n\033[0m", nbyte, seq, buf);
		if (len<100 && (strncmp(prev_buf, buf, len) == 0) && len>4) {
			//printf("\033[31mduplicated\n\033[0m");
			return 0;
		}

		memcpy(prev_buf, buf, len);
		
		writeSendBuffer(fildes, len, seq, buf);

		//printf("\033[31min write, len:%d, seq:%d, content:%s\n\033[0m", len, seq, buf);

		//在这里可能就会等很久
		
		while (1) {
			pthread_mutex_unlock(&socket_mutex[fildes]);
			if (sock->stream.last_acked == sock->stream.last_written) {
				pthread_mutex_lock(&socket_mutex[fildes]);
				break;
			}
			pthread_mutex_lock(&socket_mutex[fildes]);
		}
		pthread_mutex_unlock(&socket_mutex[fildes]);
		return len;
		
		return   sock->stream.last_written - sock->stream.last_acked;
	}
	else {
		return write(fildes, buf, nbyte);
	}
}

int __wrap_close(int fildes) {
	if (IS_MY_TCP_SOCK(fildes)) {
		fildes -= SOCK_OFFSET;
		//printf("\n\n\nSOCKET CLOSE\n\n\n");
		pthread_mutex_lock(&socket_mutex[fildes]);
		SOCK_VALID_CHECK(fildes, "__wrap_close");

		struct Socket* sock = &Sockets[fildes];
		struct timeval ts, cur;
		unsigned char buf[2];

		switch (Sockets[fildes].state) {
		case CLOSED: 
			pthread_mutex_unlock(&socket_mutex[fildes]);
			return 0;


		case LISTEN: 
		case SYN_SENT: 
			sock->state = CLOSED;
			sock->valid = 0;
			pthread_mutex_unlock(&socket_mutex[fildes]);
			return 0;


		case SYN_RECV:
		case ESTABLISHED: 
			pthread_mutex_unlock(&socket_mutex[fildes]);
			while (1) {
				pthread_mutex_lock(&socket_mutex[fildes]);
				if (sock->stream.last_acked == sock->stream.last_written) {
					break;
				}
				pthread_mutex_unlock(&socket_mutex[fildes]);
			}
			sock->state = FIN_WAIT1;
			insertBufferList(sock->stream.send_buffer.list, sock->stream.last_sent + 1, 1, TH_FIN);
			sendTCPPacket(fildes, 0, sock->stream.last_sent + 1, TH_FIN, buf);
			pthread_mutex_unlock(&socket_mutex[fildes]);
			goto wait_for_close;


		case CLOSE_WAIT:
			pthread_mutex_unlock(&socket_mutex[fildes]);
			while (1) {
				pthread_mutex_lock(&socket_mutex[fildes]);
				if (sock->stream.last_sent == sock->stream.last_written) break;
				pthread_mutex_unlock(&socket_mutex[fildes]);
			}
			sock->state = LAST_ACK;
			insertBufferList(sock->stream.send_buffer.list, sock->stream.last_sent + 1, 1, TH_FIN | TH_ACK);
			sendTCPPacket(fildes, 0, sock->stream.last_sent + 1, TH_FIN | TH_ACK, buf);
			pthread_mutex_unlock(&socket_mutex[fildes]);

		wait_for_close:
			
			gettimeofday(&ts, NULL);
			while (1) {
				pthread_mutex_lock(&socket_mutex[fildes]);
				if (sock->state == CLOSED) {
					sock->valid = 0;
					pthread_mutex_unlock(&socket_mutex[fildes]);
					return 0;
				}
				gettimeofday(&cur, NULL);
				if (cur.tv_sec - ts.tv_sec >= 5) {//wating for 5 sec
					sock->state = CLOSED;
					sock->valid = 0;
					pthread_mutex_unlock(&socket_mutex[fildes]);
					return 0;
				}
				pthread_mutex_unlock(&socket_mutex[fildes]);
			}
			//control should never reach here

		default:
			fprintf(stderr, "unknown state in __wrap_close\n");
			return -1;
		}
		return 0;
	}
	else {
		return close(fildes);
	}
}

int __wrap_getaddrinfo(const char* node, const char* service,
	const struct addrinfo* hints, struct addrinfo** res)
{
	Addrinfo.ai_next = NULL;
	Addrinfo.ai_family = AF_INET;
	Addrinfo.ai_socktype = IPPROTO_TCP;
	Addrinfo.ai_flags = 0;
	if (node) {
		inet_aton(node, &SockaddrIn.sin_addr);
	}
	if (service) {
		SockaddrIn.sin_port = atoi(service);
	}
	return 0;//not implete yet
}
