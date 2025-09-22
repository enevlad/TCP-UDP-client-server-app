#include <bits/stdc++.h>
#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/epoll.h>
#include <unistd.h>
#include <vector>
#include <string.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sstream>

#define BUFFER_SIZE 1600
#define MAX_TOPIC_SIZE 50

typedef enum {
    INT,
    SHORT_REAL,
    FLOAT,
    STRING
} data_type_t;

typedef struct udp_to_tcp {
    struct sockaddr_in udp_addr;
    char topic[MAX_TOPIC_SIZE + 1];
    data_type_t type;
    char payload[1500];
} udp_to_tcp_t;

int send_all(int socket, const void *buffer, size_t length);
int recv_all(int socket, void *buffer, size_t length);
int epoll_add(int epoll_fd, int fd, uint32_t events);
void buffer_to_packet(char *buffer, size_t buffer_len, udp_to_tcp_t *packet);