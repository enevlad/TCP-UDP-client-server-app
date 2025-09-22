#include "common.h"

using namespace std;

vector<string> split(const string &s, char delimiter) {
    vector<string> tokens;
    string token;
    istringstream token_stream(s);

    // Handle leading delimiter
    if (!s.empty() && s[0] == delimiter) {
        tokens.push_back("");
    }

    while (getline(token_stream, token, delimiter))
        if (!token.empty() || (!tokens.empty() && tokens.back() != ""))
            tokens.push_back(token);

    // check for potential trailing delimiter
    if (!s.empty() && s.back() == delimiter  && !tokens.empty())
        if (tokens.back() != "")
            tokens.push_back("");

    // case if input is just a delimiter ("/")
    if (s == "/" && tokens.empty()) {
        tokens.push_back("");
        tokens.push_back("");
    }
    return tokens;
}

bool recursive_topic_match(const vector<string> &pattern_levels,
                           const vector<string> &topic_levels,
                           size_t pattern_index,
                           size_t topic_index) {
    while (pattern_index < pattern_levels.size()) {
        const string &pattern_level = pattern_levels[pattern_index];

        if (pattern_level == "*") {
            pattern_index++;

            // wild card is the last element, which means we can match anything
            if (pattern_index == pattern_levels.size()) {
                return true;
            }

            for (size_t i = topic_index; i < topic_levels.size(); ++i) {
                if (recursive_topic_match(pattern_levels, topic_levels, pattern_index, i)) {
                    return true;
                }
            }
            return false;
        } else {
            // topic ended, but the pattern is not finished
            if (topic_index == topic_levels.size()) {
                return false;
            }

            const string &topic_level = topic_levels[topic_index];
            if (pattern_level == "+") {
                pattern_index++;
                topic_index++;
            } else if (pattern_level == topic_level) {
                pattern_index++;
                topic_index++;
            } else {
                return false;
            }
        }
    }

    return topic_index == topic_levels.size();
}

bool topics_match(const char *pattern_cstr, const char *topic_cstr) {
    if (!pattern_cstr || !topic_cstr) {
        return false;
    }

    // base case of exact match
    if (strcmp(pattern_cstr, topic_cstr) == 0) {
        return true;
    }

    // turn into strings
    string pattern(pattern_cstr);
    string topic(topic_cstr);

    // check if wildcard exists
    if (pattern.find('*') == string::npos && pattern.find('+') == string::npos) {
        return false;
    }

    // split on levels
    vector<string> pattern_levels = split(pattern, '/');
    vector<string> topic_levels = split(topic, '/');

    return recursive_topic_match(pattern_levels, topic_levels, 0, 0);
}

typedef struct tcp_client {
    bool connected;
    int fd;
    char id[10];
    vector<char *> topics;
} tcp_client_t;

int main(int argc, char *argv[]) {
    // Disable buffering for stdout
    setvbuf(stdout, NULL, _IONBF, 0); 
    if (argc != 2) {
        return EXIT_FAILURE;
    }

    int port = atoi(argv[1]);
    if (port <= 0 || port > 65535) {
        return EXIT_FAILURE;
    }

    int tcp_socketfd, udp_socketfd, rc;
    struct sockaddr_in server_addr;

    tcp_socketfd = socket(AF_INET, SOCK_STREAM, 0);
    if (tcp_socketfd < 0) {
        perror("TCP socket creation failed");
        return EXIT_FAILURE;
    }

    udp_socketfd = socket(AF_INET, SOCK_DGRAM, 0);
    if (udp_socketfd < 0) {
        perror("UDP socket creation failed");
        close(tcp_socketfd);
        return EXIT_FAILURE;
    }

    int reuse = 1;
    if (setsockopt(tcp_socketfd, SOL_SOCKET, SO_REUSEADDR,
                   &reuse, sizeof(reuse)) < 0) {
        perror("setsockopt(SO_REUSEADDR) failed");
        close(tcp_socketfd);
        close(udp_socketfd);
        return EXIT_FAILURE;
    }

    if (setsockopt(udp_socketfd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
        perror("setsockopt(SO_REUSEADDR) failed");
        close(tcp_socketfd);
        close(udp_socketfd);
        return EXIT_FAILURE;
    }

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);
    server_addr.sin_addr.s_addr = htons(INADDR_ANY);

    if (bind(tcp_socketfd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("TCP bind failed");
        close(tcp_socketfd);
        close(udp_socketfd);
        return EXIT_FAILURE;
    }

    if (bind(udp_socketfd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("UDP bind failed");
        close(tcp_socketfd);
        close(udp_socketfd);
        return EXIT_FAILURE;
    }

    if(listen(tcp_socketfd, 5) < 0) {
        perror("TCP listen failed");
        close(tcp_socketfd);
        close(udp_socketfd);
        return EXIT_FAILURE;
    }

    int epoll_fd = epoll_create1(0);
    if (epoll_fd < 0) {
        perror("epoll_create1 failed");
        close(tcp_socketfd);
        close(udp_socketfd);
        return EXIT_FAILURE;
    }
    if (epoll_add(epoll_fd, tcp_socketfd, EPOLLIN) < 0) {
        perror("epoll_add failed");
        close(tcp_socketfd);
        close(udp_socketfd);
        return EXIT_FAILURE;
    }

    if (epoll_add(epoll_fd, udp_socketfd, EPOLLIN) < 0) {
        perror("epoll_add failed");
        close(tcp_socketfd);
        close(udp_socketfd);
        return EXIT_FAILURE;
    }

    if (epoll_add(epoll_fd, STDIN_FILENO, EPOLLIN) < 0) {
        perror("epoll_add failed");
        close(tcp_socketfd);
        close(udp_socketfd);
        return EXIT_FAILURE;
    }

    vector<tcp_client_t> clients;
    char buffer[BUFFER_SIZE];
    
    while (1) {
        // wait for an event indefinitely
        struct epoll_event event;
        int nfds = epoll_wait(epoll_fd, &event, 1, -1);

        if (nfds < 0) {
            perror("epoll_wait failed");
            break;
        }

        if (event.data.fd == tcp_socketfd && (event.events & EPOLLIN)) {
            // New TCP connection
            struct sockaddr_in client_addr;
            socklen_t addr_len = sizeof(client_addr);

            int client_fd = accept(tcp_socketfd, (struct sockaddr *)&client_addr, &addr_len);
            if (client_fd < 0) {
                perror("TCP accept failed");
                continue;
            }

            char id_client[10];
            rc = recv(client_fd, id_client, 10, 0);
            if (rc < 0) {
                perror("recv_all failed");
                close(client_fd);
                continue;
            }

            id_client[rc] = '\0';

            bool client_exists = false;
            for (auto &client : clients) {
                if (strcmp(client.id, id_client) == 0) {
                    client_exists = true;
                    if (client.connected) {
                        printf("Client %s already connected.\n", id_client);
                        close(client_fd);
                    } else {
                        client.connected = true;
                        client.fd = client_fd;
                        if (epoll_add(epoll_fd, client_fd, EPOLLIN) < 0) {
                            perror("epoll_add failed");
                            close(client_fd);
                            continue;
                        }

                        // disable TCP_NODELAY
                        int flag = 1;
                        int result = setsockopt(client_fd,
                                                IPPROTO_TCP,
                                                TCP_NODELAY,
                                                (char *)&flag,
                                                sizeof(int));

                        if (result < 0) {
                            perror("setsockopt(TCP_NODELAY) failed");
                        }

                        printf("New client %s connected from %s:%d\n",
                                id_client, inet_ntoa(client_addr.sin_addr),
                                ntohs(client_addr.sin_port));
                    }
                    break;
                }
            }
            if (!client_exists) {
                tcp_client_t new_client;
                new_client.connected = true;
                new_client.fd = client_fd;
                strncpy(new_client.id, id_client, sizeof(new_client.id));
                clients.push_back(new_client);
                if (epoll_add(epoll_fd, client_fd, EPOLLIN) < 0) {
                    perror("epoll_add failed");
                    close(client_fd);
                    continue;
                }
                // disable TCP_NODELAY
                int flag = 1;
                int result = setsockopt(client_fd,
                                        IPPROTO_TCP,
                                        TCP_NODELAY,
                                        (char *)&flag,
                                        sizeof(int));
                if (result < 0) {
                    perror("setsockopt(TCP_NODELAY) failed");
                }
                printf("New client %s connected from %s:%d\n",
                        id_client, inet_ntoa(client_addr.sin_addr),
                        ntohs(client_addr.sin_port));
            }
        } else if (event.data.fd == udp_socketfd && (event.events & EPOLLIN)) {
            // UDP data received
            struct sockaddr_in udp_addr;
            socklen_t addr_len = sizeof(udp_addr);

            rc = recvfrom(udp_socketfd, buffer, sizeof(buffer), 0,
                          (struct sockaddr *)&udp_addr, &addr_len);
            if (rc < 0) {
                perror("recvfrom failed");
                continue;
            } else {
                // need to make it into a packet to change the address
                udp_to_tcp_t packet;
                buffer_to_packet(buffer, rc, &packet);
                packet.udp_addr = udp_addr;

                for (auto &client : clients) {
                    if (!client.connected)
                        continue;
                    bool receive = false;
                    for (auto &topic : client.topics) {
                        if (topics_match(topic, packet.topic)) {
                            receive = true;
                            break;
                        } 
                    }
                    // first we send the size of the packet
                    // then the packet itself
                    if (receive) {
                        size_t payload_size = rc - (1 + MAX_TOPIC_SIZE);
                        size_t total_size = offsetof(udp_to_tcp_t, payload) + payload_size;
                        uint32_t net_packet_size = htonl(total_size);
                        int res1 = send_all(client.fd, &net_packet_size, sizeof(net_packet_size));
                        if (res1 == 0) {
                            int res2 = send_all(client.fd, &packet, total_size);
                            if (res2 < 0) {
                                perror("send2 failed");
                            }
                        } else {
                            perror("send1 failed");
                        }
                    }
                }
            }
        } else if (event.data.fd == STDIN_FILENO && (event.events & EPOLLIN)) {
            // user input from stdin
            char command[100];
            fgets(command, sizeof(command), stdin);
            if (strcmp(command, "exit\n") == 0) {
                break;
            }
        } else {
            // Handle tcp client
            rc = recv(event.data.fd, buffer, sizeof(buffer), 0);

            if (rc < 0) {
                perror("recv failed");
                close(event.data.fd);
            } else if (rc == 0) {
                for (auto it = clients.begin(); it != clients.end(); ++it) {
                    if (it->fd == event.data.fd) {
                        // only remove the client file descriptor from epoll and close it
                        // we need to keep the topics if the client decides to reconnect
                        it->connected = false;
                        epoll_ctl(epoll_fd, EPOLL_CTL_DEL, it->fd, NULL);
                        printf("Client %s disconnected.\n", it->id);
                        close(it->fd);
                        break;
                    }
                }
            } else {
                char command[20];
                char topic[MAX_TOPIC_SIZE + 1];
                int items_parsed = sscanf(buffer, "%19s %50s", command, topic);
                if (items_parsed >= 1) {
                    if(strcmp(command, "subscribe") == 0) {
                        if (items_parsed == 2) {
                            for (auto &client : clients) {
                                if (client.fd == event.data.fd && client.connected) {
                                    client.topics.push_back(strdup(topic));
                                    break;
                                }
                            }
                        } else {
                            fprintf(stderr, "Invalid subscribe command format\n");
                        }
                    } else if (strcmp(command, "unsubscribe") == 0) {
                        if (items_parsed == 2) {
                            bool found = false;
                            // find the topic for each client
                            // and remove it from the list
                            for (auto &client : clients) {
                                if (client.fd == event.data.fd && client.connected) {
                                    for (auto it = client.topics.begin(); it != client.topics.end();) {
                                        if (strcmp(*it, topic) == 0) {
                                            found = true;
                                            free(*it);
                                            it = client.topics.erase(it);
                                            break;
                                        } else {
                                            ++it;
                                        }
                                    }
                                    if (!found) {
                                        fprintf(stderr, "Client %s not subscribed to topic: %s\n",
                                                client.id, topic);
                                    }
                                    break;
                                }
                            }
                        } else {
                            fprintf(stderr, "Invalid unsubscribe command format\n");
                        }
                    } else {
                        fprintf(stderr, "Unknown command: %s\n", command);
                    }
                }
            }
        }
    }

    close(tcp_socketfd);
    close(udp_socketfd);
    close(epoll_fd);
    for (auto &client : clients) {
        if (client.connected) {
            close(client.fd);
        }
        for (auto &topic : client.topics) {
            free(topic);
        }
        client.topics.clear();
    }
    return EXIT_SUCCESS;
}