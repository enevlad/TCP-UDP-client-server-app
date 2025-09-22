#include "common.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/types.h>

// wrapper fucntion to send all data
int send_all(int socket, const void *buffer, size_t length) {
    size_t bytes_remaining = length;
    size_t bytes_sent = 0;

    while (bytes_remaining) {
        ssize_t bytes = send(socket, (const char *)buffer + bytes_sent, bytes_remaining, 0);
        if (bytes == -1) {
            perror("send");
            return -1;
        } else if (bytes == 0) {
            // Connection closed
            break;
        }
        bytes_sent += bytes;
        bytes_remaining -= bytes;
    }

    return bytes_sent == length ? 0 : -1;
}

// wrapper function to receive all data
// not used in the code but provided for completeness
int recv_all(int socket, void *buffer, size_t length) {
    size_t bytes_remaining = length;
    size_t bytes_received = 0;

    while (bytes_remaining) {
        ssize_t bytes = recv(socket, (char *)buffer + bytes_received, bytes_remaining, 0);
        if (bytes == -1) {
            perror("recv");
            return -1;
        } else if (bytes == 0) {
            break;
        }
        bytes_received += bytes;
        bytes_remaining -= bytes;
    }

    return bytes_received;
}

// wrapper function to add a file descriptor to epoll
int epoll_add(int epoll_fd, int fd, uint32_t events) {
    struct epoll_event event;
    event.events = events;
    event.data.fd = fd;

    if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD, fd, &event) == -1) {
        perror("epoll_ctl");
        return -1;
    }

    return 0;
}

// function to convert a buffer to a packet
// this function assumes that the buffer contains a valid packet
// and that the packet is not larger than the udp_to_tcp_t structure
void buffer_to_packet(char *buffer, size_t buffer_len, udp_to_tcp_t *packet) {
    memset(packet, 0, sizeof(udp_to_tcp_t));
    strncpy(packet->topic, buffer, MAX_TOPIC_SIZE);
    packet->topic[MAX_TOPIC_SIZE] = '\0';
    packet->type = (data_type_t)buffer[MAX_TOPIC_SIZE];
    size_t payload_size = buffer_len - (MAX_TOPIC_SIZE + 1);
    size_t copy_size = (payload_size < sizeof(packet->payload)) ? payload_size : sizeof(packet->payload);
    memcpy(packet->payload, buffer + MAX_TOPIC_SIZE + 1, copy_size);   
}