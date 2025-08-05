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

ssize_t
writen(int fd, const void* buff, size_t nbytes) {
    size_t nleft = nbytes;
    const char* ptr = (const char*)buff;
    int loop = 0;
    while (nleft > 0) {
        loop++;
        //printf("\n\nloop%d server wants to send: %s\n", loop, ptr);
        int nwritten = __wrap_write(fd, ptr, nleft);
        if (nwritten == 0 || (nwritten < 0 && errno != EINTR)) {
            return -1;
        }

        nleft -= nwritten;
        ptr += nwritten;
    }
    return nbytes;
}

void str_echo(int sockfd, int sleep_) {
  ssize_t n;
  char buf[4096];
  //char adding[] = "(echo)\n";
  size_t acc = 0;
  again:
  while ((n = __wrap_read(sockfd, buf, 4096)) > 0) {
      //memcpy(buf + n, adding, sizeof(adding));
      //writen(sockfd, buf, n + sizeof(adding));
      buf[n] = '\0';
      printf("I read %s\n", buf);
    writen(sockfd, buf, n);
    acc += n;
    printf("%zu ", acc);
    fflush(stdout);
    if (sleep_) {
      sleep(1);
    }
  }
  printf("all: %zu\n", acc);
  if (n < 0 && errno == EINTR) {
    goto again;
  } else if (n < 0) {
    printf("str_echo: read error\n");
  }
  __wrap_close(sockfd);
}

int main(int argc, char *argv[]) {
  struct sockaddr_in cliaddr, servaddr;
  int listenfd = __wrap_socket(AF_INET, SOCK_STREAM, 0);
  int optval;
  int rv;
  int connfd;
  int loop;
  
  bzero(&servaddr, sizeof(servaddr));
  servaddr.sin_family = AF_INET;
  servaddr.sin_addr.s_addr = htonl(INADDR_ANY);
  servaddr.sin_port = htons(10086);

  __wrap_bind(listenfd, (struct sockaddr *) &servaddr, sizeof(servaddr));
  optval = 1;
  rv = setsockopt(listenfd, SOL_SOCKET, SO_REUSEADDR,
                      (const void *) &optval, sizeof(int));
  if (rv < 0) {
    //printf("%s\n", strerror(errno));
  }
  //modified here (The maxium backlog in my socket is 256,so...)
  __wrap_listen(listenfd, 128);

  for (loop = 0; loop < 3; loop++) {
    socklen_t clilen = sizeof(cliaddr);
    connfd = __wrap_accept(listenfd, (struct sockaddr *) &cliaddr, &clilen);
    printf("new connection\n");
    str_echo(connfd, loop==1);
  }
  return 0;
}
