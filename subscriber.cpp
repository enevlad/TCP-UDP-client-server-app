#include <errno.h>
#include <cmath>
#include <iomanip>
#include <limits>

#include "common.h"

using namespace std;

#define MAX_TOPIC_SIZE 50

string format_message(const udp_to_tcp_t *packet, size_t packet_size) {
    stringstream ss;
    char ip_str[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &packet->udp_addr.sin_addr, ip_str, sizeof(ip_str));
    uint16_t udp_port = ntohs(packet->udp_addr.sin_port);

    char topic[sizeof(packet->topic) + 1];
    strncpy(topic, packet->topic, MAX_TOPIC_SIZE);
    topic[MAX_TOPIC_SIZE] = '\0';

    ss << ip_str << ":" << udp_port << " - " << topic << " - ";

    string type_str;
    string payload_str;

    size_t header_size = 1 + MAX_TOPIC_SIZE;
    //fprintf(fp, "Header size: %zu = type size %zu + topic size %zu\n", header_size, sizeof(packet->type), sizeof(packet->topic)); // Debugging line
    size_t payload_size = packet_size - header_size;
    const char *payload = packet->payload;

    switch (packet->type) {
        case INT:
            type_str = "INT";
            if (payload_size >= 1 + sizeof(uint32_t)) {
                uint8_t sign = payload[0];
                uint32_t value_net;
                memcpy(&value_net, payload + 1, sizeof(uint32_t));
                uint32_t value = ntohl(value_net);
                int32_t final_value = (value > INT32_MAX && sign == 1) ? INT32_MIN : (int32_t)value;
                if (sign == 1 && final_value != INT32_MIN) {
                    final_value = -final_value;
                } else if (sign == 0 && final_value == INT32_MIN) {
                    payload_str = "Invalid int";
                    break;
                }
                payload_str = to_string(final_value);
            } else {
                payload_str = "Invalid int data";
            }
            break;

        case SHORT_REAL:
            type_str = "SHORT_REAL";
            if (payload_size >= sizeof(uint16_t)) {
                uint16_t value_net;
                memcpy(&value_net, payload, sizeof(uint16_t));
                uint16_t value = ntohs(value_net);
                float final_value = value / 100.0f;
                stringstream val_ss;
                val_ss << fixed << setprecision(2) << final_value;
                payload_str = val_ss.str();    
            } else {
                payload_str = "Invalid short real data";
            }
            break;

        case FLOAT:
            type_str = "FLOAT";
            if (payload_size >= 1+ sizeof(uint32_t) + sizeof(uint8_t)) {
                uint8_t sign = payload[0];
                uint32_t modulus_net;
                memcpy(&modulus_net, payload + 1, sizeof(uint32_t));
                uint32_t modulus = ntohl(modulus_net);
                uint8_t exponent = payload[1 + sizeof(uint32_t)];

                double final_value = modulus;
                if (exponent > 0) {
                    double power = 1.0;
                    power = pow(10, exponent);
                    if (power > 0) {
                        final_value /= power;
                    } else {
                        payload_str = "Invalid float data";
                        break;
                    }
                }
                
                if (sign == 1)
                    final_value = -final_value;
                stringstream val_ss;
                val_ss << setprecision(numeric_limits<double>::max_digits10)<< final_value;
                payload_str = val_ss.str();
            } else {
                payload_str = "Invalid float data";
            }
            break;

        case STRING:
            type_str = "STRING";
            payload_str.assign(payload, payload_size);
            break;

        default:
            type_str = "UNKNOWN";
            payload_str = "Unknown data type";
            break;
    }

    ss << type_str << " - " << payload_str;
    return ss.str();
}

int main(int argc, char *argv[]) {
    // Disable buffering for stdout
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc != 4) {
        fprintf(stderr, "Usage: %s <ID_CLIENT> <IP_SERVER> <PORT_SERVER>\n", argv[0]);
        return EXIT_FAILURE;
    }

    char *id_client = argv[1];
    if (strlen(id_client) > 10) {
        fprintf(stderr, "Error: Client ID too long (max 10 chars).\n");
        return EXIT_FAILURE;
    }

    char *ip_server = argv[2];
    // Basic IP length check (not validation)
    if (strlen(ip_server) > 15) {
        fprintf(stderr, "Error: Server IP too long (max 15 chars).\n");
        return EXIT_FAILURE;
    }

    int port = atoi(argv[3]);
    if (port <= 0 || port > 65535) {
        fprintf(stderr, "Error: Invalid port number %d.\n", port);
        return EXIT_FAILURE;
    }

    int tcp_socketfd, rc;
    struct sockaddr_in server_addr;

    tcp_socketfd = socket(AF_INET, SOCK_STREAM, 0);
    if (tcp_socketfd < 0) {
        perror("TCP socket creation failed");
        return EXIT_FAILURE;
    }

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);
    rc = inet_pton(AF_INET, ip_server, &server_addr.sin_addr);
    if (rc <= 0) {
        perror("inet_pton failed"); // Keep perror
        close(tcp_socketfd);
        return EXIT_FAILURE;
    }

    rc = connect(tcp_socketfd, (struct sockaddr *)&server_addr, sizeof(server_addr));
    if (rc < 0) {
        perror("TCP connect failed");
        close(tcp_socketfd);
        return EXIT_FAILURE;
    }

    // Set TCP_NODELAY
    int flag = 1;
    int result = setsockopt(tcp_socketfd,
                            IPPROTO_TCP,
                            TCP_NODELAY,
                            (char *)&flag,
                            sizeof(int));
    if (result < 0) {
        perror("setsockopt(TCP_NODELAY) failed");
        close(tcp_socketfd);
        return EXIT_FAILURE;
    }

    // Send client ID
    rc = send_all(tcp_socketfd, id_client, strlen(id_client));
    if (rc < 0) {
        perror("send_all client ID failed");
        close(tcp_socketfd);
        return EXIT_FAILURE;
    }

    // Setup epoll
    int epoll_fd = epoll_create1(0);
    if (epoll_fd < 0) {
        perror("epoll_create1 failed");
        close(tcp_socketfd);
        return EXIT_FAILURE;
    }

    // Add server socket to epoll
    if (epoll_add(epoll_fd, tcp_socketfd, EPOLLIN) < 0) {
        perror("epoll_add server socket failed"); // Keep perror
        close(tcp_socketfd);
        close(epoll_fd);
        return EXIT_FAILURE;
    }

    // Add stdin to epoll
    if (epoll_add(epoll_fd, STDIN_FILENO, EPOLLIN) < 0) {
        perror("epoll_add stdin failed"); // Keep perror
        close(tcp_socketfd);
        close(epoll_fd);
        return EXIT_FAILURE;
    }

    struct epoll_event events[2]; // Max 2 events: stdin and socket
    vector<char> stream_buffer;
    char buffer[4096];
    char command_buffer[BUFFER_SIZE]; // Separate buffer for commands to send
    bool running = true;

    while (running) {
        // wait for events indefinitely
        int nfds = epoll_wait(epoll_fd, events, 2, -1);
        if (nfds < 0) {
            if (errno == EINTR) { 
                continue;
            }
            perror("epoll_wait failed");
            break;
        }

        for (int i = 0; i < nfds; i++) {
            if (events[i].data.fd == tcp_socketfd) {
                // Handle server socket events
                if (events[i].events & (EPOLLERR | EPOLLHUP)) {
                    // Server disconnected or error
                    fprintf(stderr, "Server disconnected or error on socket.\n"); // Keep stderr
                    running = false; // Stop the client
                    break;
                }

                if (events[i].events & EPOLLIN) {
                    // Data available from server
                    ssize_t bytes_received = recv(tcp_socketfd, buffer, sizeof(buffer) - 1, 0);
                    if (bytes_received < 0) {
                        perror("recv from server failed"); // Keep perror
                        running = false; // Stop on receive error
                        break;
                    } else if (bytes_received == 0) {
                        // Server closed connection
                        fprintf(stderr, "Server closed the connection.\n");
                        running = false; // Stop the client
                        break;
                    } else {
                        stream_buffer.insert(stream_buffer.end(), buffer, buffer + bytes_received);

                        while (1) {
                            // check if there is enough data in the buffer
                            if (stream_buffer.size() < sizeof(uint32_t))
                                break;
                            
                            uint32_t packet_size_net;
                            memcpy(&packet_size_net, stream_buffer.data(), sizeof(uint32_t));
                            uint32_t packet_size = ntohl(packet_size_net);

                            // sanity check
                            if (packet_size == 0 || packet_size > sizeof(udp_to_tcp_t) + 100) {
                                fprintf(stderr, "Invalid packet size: %u\n", packet_size);
                                running = false;
                                break; 
                            }

                            size_t total_size = packet_size + sizeof(uint32_t);
                            if (stream_buffer.size() < total_size)
                                break; // not enough data for a complete packet
                            
                            udp_to_tcp_t packet;
                            if (packet_size > sizeof(packet)) {
                                // Handle large packet
                                fprintf(stderr, "Received packet too large: %u bytes\n", packet_size); // Keep stderr
                                stream_buffer.erase(stream_buffer.begin(), stream_buffer.begin() + total_size);
                                continue;
                            }
                            memcpy(&packet, stream_buffer.data() + sizeof(uint32_t), packet_size);      
                            size_t payload_size = packet_size - sizeof(packet.udp_addr);
                            string formatted_message = format_message(&packet, payload_size);
                            printf("%s\n", formatted_message.c_str()); // print formatted message to stdout
                            stream_buffer.erase(stream_buffer.begin(), stream_buffer.begin() + total_size);
                        }

                        if (!running) {
                            break;
                        }
                    }
                }
            } else if (events[i].data.fd == STDIN_FILENO) {
                // Handle stdin input
                if (fgets(buffer, sizeof(buffer), stdin) != NULL) {
                    // remove trailing newline
                    buffer[strcspn(buffer, "\n")] = 0;

                    char command[20];
                    char topic[MAX_TOPIC_SIZE + 1];

                    // attempt to parse the command
                    int items_parsed = sscanf(buffer, "%19s %50s", command, topic);

                    if (items_parsed >= 1) {
                        if (strcmp(command, "exit") == 0) {
                            // closing the socket is enough to terminate the connection
                            // server will know that the client is disconnected
                            close(tcp_socketfd);
                            running = false;
                            break; 
                        } else if (strcmp(command, "subscribe") == 0) {
                            if (items_parsed == 2) { // check if topic was provided
                                // format command to send: "subscribe TOPIC\n"
                                snprintf(command_buffer, sizeof(command_buffer), "subscribe %s\n", topic);
                                rc = send(tcp_socketfd, command_buffer, strlen(command_buffer), 0);
                                if (rc < 0) {
                                    perror("send_all subscribe failed");
                                    running = false;
                                } else {
                                    printf("Subscribed to topic %s.\n", topic);
                                }
                            } else {
                                fprintf(stderr, "Usage: subscribe <TOPIC>\n"); // Keep stderr
                            }
                        } else if (strcmp(command, "unsubscribe") == 0) {
                             if (items_parsed == 2) { // check if topic was provided
                                // format command to send: "unsubscribe TOPIC\n"
                                snprintf(command_buffer, sizeof(command_buffer), "unsubscribe %s\n", topic);
                                rc = send(tcp_socketfd, command_buffer, strlen(command_buffer), 0);
                                if (rc < 0) {
                                    perror("send_all unsubscribe failed");
                                    running = false;
                                } else {
                                    printf("Unsubscribed from topic %s.\n", topic);
                                }
                            } else {
                                fprintf(stderr, "Usage: unsubscribe <TOPIC>\n");
                            }
                        } else {
                            fprintf(stderr, "Unknown command: %s\n", command);
                        }
                    } else {
                        // Empty input or parsing failed
                         fprintf(stderr, "Invalid command format.\n");
                    }
                } else {
                    // fgets failed (e.g., EOF on stdin)
                    fprintf(stderr, "Input error or EOF reached. Exiting.\n");
                    running = false;
                    break;
                }
            }
        }
    }
    // cleanup
    printf("Shutting down subscriber.\n"); // optional: message to stdout
    close(tcp_socketfd);
    close(epoll_fd);
    return EXIT_SUCCESS;
}