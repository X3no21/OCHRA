#ifndef TCP_H
#define TCP_H

#include <stdbool.h>
#include <string.h>

#include "esp_log.h"
#include "esp_system.h"
#include "esp_tls.h"

#define IP_ADDRESS CONFIG_EXAMPLE_VERIFIER_IP_ADDRESS // see Kconfig.projbuild
#define PORT CONFIG_EXAMPLE_VERIFIER_PORT // see Kconfig.projbuild
#define VERIFIER_COMMON_NAME CONFIG_EXAMPLE_VERIFIER_COMMON_NAME // must match the CN of the Verifier's certificate
#define TCP_TAG "TCP"

bool create_tls_client(esp_tls_t **connection);
void close_tls_client(esp_tls_t *connection);
bool recv_all(esp_tls_t *connection, void *buffer, size_t total_length);
bool send_all(esp_tls_t *connection, const void *buffer, size_t total_length);

#endif
