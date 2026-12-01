#include "tcp.h"

// Verifier certificate, loaded into the firmware at provisioning (see main/CMakeLists.txt)
extern const unsigned char verifier_cert_pem_start[] asm("_binary_verifier_cert_pem_start");
extern const unsigned char verifier_cert_pem_end[] asm("_binary_verifier_cert_pem_end");

// opens a TLS connection to the Verifier, accepting only the pre-loaded certificate
bool create_tls_client(esp_tls_t **connection) {
    esp_tls_cfg_t configuration = {
        .cacert_buf = verifier_cert_pem_start,
        .cacert_bytes = (unsigned int) (verifier_cert_pem_end - verifier_cert_pem_start),
        .common_name = VERIFIER_COMMON_NAME,
    };

    *connection = esp_tls_init();

    if (*connection == NULL) {
        ESP_LOGE(TCP_TAG, "Allocating the TLS connection failed");
        return false;
    }

    if (esp_tls_conn_new_sync(IP_ADDRESS, strlen(IP_ADDRESS), PORT, &configuration, *connection) != 1) {
        ESP_LOGE(TCP_TAG, "The TLS connection to the Verifier failed");
        esp_tls_conn_destroy(*connection);
        *connection = NULL;
        return false;
    }

    return true;
}

// closes the TLS connection and its socket
void close_tls_client(esp_tls_t *connection) {
    if (connection != NULL) {
        esp_tls_conn_destroy(connection);
    }
}

// reads until exactly total_length bytes have arrived
bool recv_all(esp_tls_t *connection, void *buffer, size_t total_length) {
    size_t total_received = 0;

    while (total_received < total_length) {
        ssize_t bytes_received = esp_tls_conn_read(connection, (uint8_t *) buffer + total_received, total_length - total_received);

        if (bytes_received == ESP_TLS_ERR_SSL_WANT_READ || bytes_received == ESP_TLS_ERR_SSL_WANT_WRITE) {
            continue;
        }

        if (bytes_received <= 0) {
            return false;
        }

        total_received += (size_t) bytes_received;
    }

    return true;
}

// writes until exactly total_length bytes have been sent
bool send_all(esp_tls_t *connection, const void *buffer, size_t total_length) {
    size_t total_sent = 0;

    while (total_sent < total_length) {
        ssize_t bytes_sent = esp_tls_conn_write(connection, (const uint8_t *) buffer + total_sent, total_length - total_sent);

        if (bytes_sent == ESP_TLS_ERR_SSL_WANT_READ || bytes_sent == ESP_TLS_ERR_SSL_WANT_WRITE) {
            continue;
        }

        if (bytes_sent <= 0) {
            return false;
        }

        total_sent += (size_t) bytes_sent;
    }

    return true;
}
