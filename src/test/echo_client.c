//
// Created by Chengke on 2019/10/22.
// Modified by Chengke on 2021/08/26.
//

#include <netinet/in.h>
#include <string.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <zconf.h>
#include <transport/tcp_stack.h>
#include <transport/socket.h>


const char* message = "hello\n"
"world\n\n\n"
"Looooooooooooooooooooooooooooooooooooooooooooong\n"
"what\na\nt\ne\nr\nr\ni\nb\nl\ne\n"
"\n\n\n";

#define MSG_LEN 15000
char message_buf[MSG_LEN];


ssize_t
writen(int fd, const void* buff, size_t nbytes) {
    size_t nleft = nbytes;
    const char* ptr = (const char*)buff;
    int loop = 0;
    while (nleft > 0) {
        loop++;
        //printf("\n\nloop%d client wants to send: %s\n",loop, ptr);
        int nwritten = __wrap_write(fd, ptr, nleft);
        if (nwritten == 0 || (nwritten < 0 && errno != EINTR)) {
            return -1;
        }

        nleft -= nwritten;
        ptr += nwritten;
    }
    return nbytes;
}

ssize_t
readline(int fd, void* buff, size_t maxlen) {
    char c;
    ssize_t rc;
    char* ptr = (char*)buff;
    ssize_t n;
    for (n = 1; n < maxlen; n++) {
    again:
        rc = __wrap_read(fd, &c, 1);
        if (rc == 1) {
            *ptr++ = c;
            if (c == '\n') {
                break;
            }
        }
        else if (rc == 0) {
            *ptr = 0;
            return n - 1;
        }
        else {
            if (errno == EINTR) {
                goto again;
            }
            return -1;
        }
    }
    *ptr = 0;
    return n;
}


void populate_buf() {
  int i;
  int message_len = strlen(message);
  memcpy(message_buf, message, message_len);
  i = message_len;
  while (i + 1 < MSG_LEN) {
    message_buf[i] = 'a' + (i % 26);
    i += 1;
  }
  message_buf[i] = '\n';
}

void str_cli(FILE *fp, int sockfd, int sleep_) {
  char sendline[4096];
  char recvline[4096];
  while (fgets(sendline, 4096, fp) != NULL) {
    writen(sockfd, sendline, strlen(sendline));
    if (sleep_) sleep(1);

    if (readline(sockfd, recvline, 4096) == 0) {
      printf("str_cli: server terminated prematurely\n");
      exit(1);
    }

   //  fputs(recvline, stdout);
  }
}

void cli_client(const char* addr, int sleep_) {
  int sockfd;
  struct sockaddr_in servaddr;
  FILE* fp;

  sockfd = __wrap_socket(AF_INET, SOCK_STREAM, 0);
  bzero(&servaddr, sizeof(servaddr));
  servaddr.sin_family = AF_INET;
  servaddr.sin_port = htons(10086);
  inet_pton(AF_INET, addr, &servaddr.sin_addr);

  __wrap_connect(sockfd, (struct sockaddr *) &servaddr, sizeof(servaddr));
  
  populate_buf();
  
  fp = fmemopen(message_buf, MSG_LEN, "r");
  // fp = stdin;
  str_cli(fp, sockfd, sleep_);
  fclose(fp);
  
  __wrap_close(sockfd);
  //printf("DO WE REALLY CLOSED THE SOCKET?\n\n\n\n");
}

int main(int argc, char *argv[]) {
  int loop;
  
  if (argc != 2) {
    printf("usage: %s <IPaddress>\n", argv[0]);
    return -1;
  }
  
  for (loop = 0; loop < 3; loop++) {
    cli_client(argv[1], loop==0);
    printf("loop #%d ok.\n", loop + 1);
  }

  return 0;
}
