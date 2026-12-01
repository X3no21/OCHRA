#include "attestation.h"
#include <libgen.h>
#include "memory.h"
#include "puf.h"
#include "resource.h"
#include <sys/time.h>
#include "tcp.h"
#include "utility.h"

// reads the enrollment data dumped by the Prover from a local file
static bool load_enrollment_data(const char *enrollment_file_path,
                                  uint32_t response_region[PUF_RESPONSE_REGION_WORDS],
                                  uint32_t response_mask[PUF_RESPONSE_REGION_WORDS]) {
    FILE *enrollment_file = fopen(enrollment_file_path, "rb");

    if (enrollment_file == NULL) {
        fprintf(stderr, "Opening the enrollment file '%s' failed\n", enrollment_file_path);
        return false;
    }

    bool enrollment_ok = fread(response_region, sizeof(uint32_t), PUF_RESPONSE_REGION_WORDS, enrollment_file) == PUF_RESPONSE_REGION_WORDS
                          && fread(response_mask, sizeof(uint32_t), PUF_RESPONSE_REGION_WORDS, enrollment_file) == PUF_RESPONSE_REGION_WORDS;

    fclose(enrollment_file);

    return enrollment_ok;
}

// loads the enrollment data, then serves attestation rounds over TLS
int main(int argc, char *argv[]) {
    puf_type puf;
    memory_type memory;
    SSL_CTX *tls_context = NULL;
    int listening_socket = -1;
    int port = DEFAULT_PORT;

    if (argc < 2 || argc == 4) {
        fprintf(stderr, "Usage: %s <enrollment_file> [port] [certificate_file key_file]\n", argv[0]);
        return 1;
    }

    setvbuf(stdout, NULL, _IOLBF, 0);

    const char *enrollment_file_path = argv[1];

    if (argc > 2) {
        port = atoi(argv[2]);
    }

    char default_certificate_file[1024];
    char default_key_file[1024];
    char executable_path[1024];

    snprintf(executable_path, sizeof(executable_path), "%s", argv[0]);
    snprintf(default_certificate_file, sizeof(default_certificate_file), "%s/../../certs/verifier_cert.pem", dirname(executable_path));
    snprintf(executable_path, sizeof(executable_path), "%s", argv[0]);
    snprintf(default_key_file, sizeof(default_key_file), "%s/../../certs/verifier_key.pem", dirname(executable_path));

    const char *certificate_file = argc > 4 ? argv[3] : default_certificate_file;
    const char *key_file = argc > 4 ? argv[4] : default_key_file;

    printf("==================== VERIFIER ====================\n\n");

    static uint32_t response_region[PUF_RESPONSE_REGION_WORDS];
    static uint32_t response_mask[PUF_RESPONSE_REGION_WORDS];

    print_timestamp();
    printf("VERIFIER - Loading the enrollment data from '%s'\n", enrollment_file_path);

    if (load_enrollment_data(enrollment_file_path, response_region, response_mask) == false) {
        fprintf(stderr, "Loading the enrollment data failed\n");
        return 1;
    }

    if (import_puf_model(&puf, response_region, response_mask) == false) {
        fprintf(stderr, "Importing the PUF model failed\n");
        return 1;
    }

    print_puf(&puf);
    printf("\n");

    printf("VERIFIER - Enrollment completed\n\n");

    if (initialize_memory(&memory, 1024) == false) {
        fprintf(stderr, "Initializing the memory failed\n");
        return 1;
    }

    print_memory(&memory);
    printf("\n");

    tls_context = create_tls_context(certificate_file, key_file);

    if (tls_context == NULL) {
        return 1;
    }

    if (create_tcp_server(&listening_socket, port) == false) {
        fprintf(stderr, "Creating the TCP server failed\n");
        SSL_CTX_free(tls_context);
        return 1;
    }

    print_timestamp();
    printf("VERIFIER - Starting the TLS server on port %d (certificate '%s')\n", port, certificate_file);

    while (true) {
        struct timeval start_time;
        int connection_socket = -1;
        SSL *connection = NULL;
        struct sockaddr_in client_address;
        socklen_t client_address_length = sizeof(client_address);
        attestation_parameters_type attestation_parameters;

        puf_challenge_from_seed(&attestation_parameters.challenge, 123);
        attestation_parameters.nonce = time(NULL);
        attestation_parameters.security_parameter = 100;
        ssize_t total_bytes_sent;
        int total_remote_responses = 0;
        puf_response_type *remote_responses = NULL;
        uint8_t *remote_final_hash = NULL;
        int total_local_responses = 0;
        puf_response_type *local_responses = NULL;
        uint8_t *local_final_hash = NULL;
        int remote_responses_check_result;
        int final_hashes_comparison_result;
        struct timeval end_time;
        long long execution_time_in_microseconds;
        double execution_time_in_milliseconds;
        double execution_time_in_seconds;

        printf("\n");
        print_timestamp();
        printf("VERIFIER - Waiting to accept a connection\n");

        connection_socket = accept(listening_socket, (struct sockaddr *) &client_address, &client_address_length);

        if (connection_socket < 0) {
            fprintf(stderr, "Accepting a connection failed\n");
            continue;
        }

        gettimeofday(&start_time, NULL);

        connection = accept_tls_connection(tls_context, connection_socket);

        if (connection == NULL) {
            close(connection_socket);
            continue;
        }

        print_timestamp();
        printf("VERIFIER - TLS connection with a prover established\n\n");

        printf("Prover:\n");
        printf(" - IP address: %s\n", inet_ntoa(client_address.sin_addr));
        printf(" - Port: %d\n\n", ntohs(client_address.sin_port));

        if (send_all(connection, &attestation_parameters, sizeof(attestation_parameters)) == false) {
            fprintf(stderr, "Sending the attestation parameters to the prover failed\n");
            close_tls_connection(connection, connection_socket);
            continue;
        }

        total_bytes_sent = sizeof(attestation_parameters);

        printf("Attestation parameters:\n");
        printf(" - Challenge: %08x%08x%08x%08x\n", attestation_parameters.challenge.part[0], attestation_parameters.challenge.part[1], attestation_parameters.challenge.part[2], attestation_parameters.challenge.part[3]);
        printf(" - Nonce: %d\n", attestation_parameters.nonce);
        printf(" - Security parameter: %d\n\n", attestation_parameters.security_parameter);

        print_timestamp();
        printf("VERIFIER - Sent the attestation parameters - Size: %ld bytes\n\n", total_bytes_sent);

        print_timestamp();
        printf("VERIFIER - Waiting to receive the number of remote responses\n");

        if (recv_all(connection, &total_remote_responses, sizeof(total_remote_responses)) == false
            || total_remote_responses <= 0) {
            fprintf(stderr, "Receiving the number of remote responses from the prover failed\n");
            close_tls_connection(connection, connection_socket);
            continue;
        }

        print_timestamp();
        printf("VERIFIER - Received the number of remote responses\n");

        remote_responses = (puf_response_type *) malloc(total_remote_responses * sizeof(puf_response_type));

        if (remote_responses == NULL) {
            fprintf(stderr, "Allocating memory for the remote responses failed\n");
            close_tls_connection(connection, connection_socket);
            continue;
        }

        print_timestamp();
        printf("VERIFIER - Waiting to receive the remote responses\n");

        if (recv_all(connection, remote_responses, total_remote_responses * sizeof(puf_response_type)) == false) {
            fprintf(stderr, "Receiving the remote responses from the prover failed\n");
            close_tls_connection(connection, connection_socket);
            release_attestation_resources(local_responses, remote_responses, local_final_hash, remote_final_hash);
            continue;
        }

        print_timestamp();
        printf("VERIFIER - Received the remote responses\n");

        remote_final_hash = (uint8_t *) malloc(SHA256_HASH_LENGTH);

        if (remote_final_hash == NULL) {
            fprintf(stderr, "Allocating memory for the remote final hash failed\n");
            close_tls_connection(connection, connection_socket);
            release_attestation_resources(local_responses, remote_responses, local_final_hash, remote_final_hash);
            continue;
        }

        print_timestamp();
        printf("VERIFIER - Waiting to receive the remote final hash\n");

        if (recv_all(connection, remote_final_hash, SHA256_HASH_LENGTH) == false) {
            fprintf(stderr, "Receiving the remote final hash from the prover failed\n");
            close_tls_connection(connection, connection_socket);
            release_attestation_resources(local_responses, remote_responses, local_final_hash, remote_final_hash);
            continue;
        }

        print_timestamp();
        printf("VERIFIER - Received the remote final hash\n\n");

        local_final_hash = (uint8_t *) malloc(SHA256_HASH_LENGTH);

        if (local_final_hash == NULL) {
            fprintf(stderr, "Allocating memory for the local final hash failed\n");
            close_tls_connection(connection, connection_socket);
            release_attestation_resources(local_responses, remote_responses, local_final_hash, remote_final_hash);
            continue;
        }

        if (run_attestation(&puf, &memory, &attestation_parameters.challenge, attestation_parameters.nonce, attestation_parameters.security_parameter, &local_responses, &total_local_responses, remote_responses, local_final_hash) == false) {
            fprintf(stderr, "The attestation process failed\n");
            printf("VERDICT,%d,error\n", attestation_parameters.security_parameter);
            close_tls_connection(connection, connection_socket);
            release_attestation_resources(local_responses, remote_responses, local_final_hash, remote_final_hash);
            continue;
        }

        print_timestamp();
        printf("VERIFIER - Attestation process completed\n\n");

        printf("Checking the remote responses:\n");

        if (check_remote_responses(remote_responses, total_remote_responses, local_responses, total_local_responses, &puf, &remote_responses_check_result) == false) {
            fprintf(stderr, "Checking the remote responses failed\n");
            printf("VERDICT,%d,error\n", attestation_parameters.security_parameter);
            close_tls_connection(connection, connection_socket);
            release_attestation_resources(local_responses, remote_responses, local_final_hash, remote_final_hash);
            continue;
        }

        if (remote_responses_check_result == 1) {
            printf(" > Outcome: %spositive (all remote responses are correct)%s\n\n", GREEN, RESET);
        } else {
            printf(" > Outcome: %snegative (one or more remote responses are not correct)%s\n\n", RED, RESET);
        }

        printf("Checking the final hashes:\n");
        printf(" - Remote final hash: ");
        print_sha256_hash(remote_final_hash);
        printf(" - Local final hash: ");
        print_sha256_hash(local_final_hash);

        if (compare_sha256_hashes(remote_final_hash, local_final_hash, &final_hashes_comparison_result) == false) {
            fprintf(stderr, "Comparing the final hashes failed\n");
            printf("VERDICT,%d,error\n", attestation_parameters.security_parameter);
            close_tls_connection(connection, connection_socket);
            release_attestation_resources(local_responses, remote_responses, local_final_hash, remote_final_hash);
            continue;
        }

        if (final_hashes_comparison_result == 1) {
            printf(" > Outcome: %spositive (the final hashes are equal)%s\n\n", GREEN, RESET);
        } else {
            printf(" > Outcome: %snegative (the final hashes are different)%s\n\n", RED, RESET);
        }

        if (remote_responses_check_result == 1 && final_hashes_comparison_result == 1) {
            printf("Attestation process outcome: prover intact\n\n");
        } else {
            printf("Attestation process outcome: prover not intact\n\n");
        }

        printf("VERDICT,%d,%s,%d,%d\n\n", attestation_parameters.security_parameter,
               (remote_responses_check_result == 1 && final_hashes_comparison_result == 1) ? "intact" : "not_intact",
               remote_responses_check_result, final_hashes_comparison_result);

        gettimeofday(&end_time, NULL);
        execution_time_in_microseconds = ((end_time.tv_sec - start_time.tv_sec) * 1000000) + (end_time.tv_usec - start_time.tv_usec);
        execution_time_in_milliseconds = (double) execution_time_in_microseconds / 1000.0;
        execution_time_in_seconds = (double) execution_time_in_microseconds / 1000000.0;

        printf("Execution time:\n");
        printf(" - %lld microseconds\n", execution_time_in_microseconds);
        printf(" - %.3f milliseconds\n", execution_time_in_milliseconds);
        printf(" - %.3f seconds\n\n", execution_time_in_seconds);

        close_tls_connection(connection, connection_socket);
        release_attestation_resources(local_responses, remote_responses, local_final_hash, remote_final_hash);

        printf("==================================================\n");
    }

    release_puf_and_memory_resources(&puf, &memory);
    SSL_CTX_free(tls_context);
    close(listening_socket);

    return 0;
}
