#include "tcp.h"

// opens the listening socket the Prover connects to
bool create_tcp_server(int *listening_socket, int port) {
    struct sockaddr_in server_address;

    *listening_socket = socket(AF_INET, SOCK_STREAM, 0);

    if (*listening_socket < 0) {
        fprintf(stderr, "Creating the listening socket failed\n");
        return false;
    }

    int reuse_address = 1;
    setsockopt(*listening_socket, SOL_SOCKET, SO_REUSEADDR, &reuse_address, sizeof(reuse_address));

    memset(&server_address, 0, sizeof(server_address));

    server_address.sin_family = AF_INET;
    server_address.sin_addr.s_addr = INADDR_ANY;
    server_address.sin_port = htons(port);

    if (bind(*listening_socket, (struct sockaddr *) &server_address, sizeof(server_address)) < 0) {
        fprintf(stderr, "Binding the IP address and port to the listening socket failed\n");
        close(*listening_socket);
        return false;
    }

    if (listen(*listening_socket, BACKLOG) < 0) {
        fprintf(stderr, "Listening for incoming connections failed\n");
        close(*listening_socket);
        return false;
    }

    return true;
}

// TLS server context holding the Verifier's certificate and private key
SSL_CTX *create_tls_context(const char *certificate_file, const char *key_file) {
    SSL_CTX *context = SSL_CTX_new(TLS_server_method());

    if (context == NULL) {
        fprintf(stderr, "Creating the TLS context failed\n");
        return NULL;
    }

    if (SSL_CTX_set_min_proto_version(context, TLS1_2_VERSION) != 1
        || SSL_CTX_use_certificate_file(context, certificate_file, SSL_FILETYPE_PEM) != 1
        || SSL_CTX_use_PrivateKey_file(context, key_file, SSL_FILETYPE_PEM) != 1
        || SSL_CTX_check_private_key(context) != 1) {
        fprintf(stderr, "Loading the Verifier certificate '%s' or key '%s' failed\n", certificate_file, key_file);
        SSL_CTX_free(context);
        return NULL;
    }

    return context;
}

// runs the TLS handshake on an accepted socket
SSL *accept_tls_connection(SSL_CTX *context, int connection_socket) {
    SSL *connection = SSL_new(context);

    if (connection == NULL) {
        fprintf(stderr, "Creating the TLS connection failed\n");
        return NULL;
    }

    if (SSL_set_fd(connection, connection_socket) != 1 || SSL_accept(connection) != 1) {
        fprintf(stderr, "The TLS handshake with the prover failed\n");
        SSL_free(connection);
        return NULL;
    }

    return connection;
}

// shuts down the TLS connection and closes its socket
void close_tls_connection(SSL *connection, int connection_socket) {
    if (connection != NULL) {
        SSL_shutdown(connection);
        SSL_free(connection);
    }

    close(connection_socket);
}

// reads until exactly total_length bytes have arrived
bool recv_all(SSL *connection, void *buffer, size_t total_length) {
    size_t total_received = 0;

    while (total_received < total_length) {
        int bytes_received = SSL_read(connection, (uint8_t *) buffer + total_received, (int) (total_length - total_received));

        if (bytes_received <= 0) {
            return false;
        }

        total_received += (size_t) bytes_received;
    }

    return true;
}

// writes until exactly total_length bytes have been sent
bool send_all(SSL *connection, const void *buffer, size_t total_length) {
    size_t total_sent = 0;

    while (total_sent < total_length) {
        int bytes_sent = SSL_write(connection, (const uint8_t *) buffer + total_sent, (int) (total_length - total_sent));

        if (bytes_sent <= 0) {
            return false;
        }

        total_sent += (size_t) bytes_sent;
    }

    return true;
}
