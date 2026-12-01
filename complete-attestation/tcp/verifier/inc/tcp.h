#ifndef TCP_H
#define TCP_H

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <arpa/inet.h>
#include <openssl/ssl.h>
#include <sys/socket.h>
#include <unistd.h>

#define DEFAULT_PORT 8080 // overridable from the command line
#define BACKLOG 5 // maximum number of queued connections

bool create_tcp_server(int *server_socket, int port);
SSL_CTX *create_tls_context(const char *certificate_file, const char *key_file);
SSL *accept_tls_connection(SSL_CTX *context, int connection_socket);
void close_tls_connection(SSL *connection, int connection_socket);
bool recv_all(SSL *connection, void *buffer, size_t total_length);
bool send_all(SSL *connection, const void *buffer, size_t total_length);

#endif
