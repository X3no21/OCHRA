#include "task.h"

volatile bool attestation_running = false;
volatile bool protocol_busy = true;
#define ENROLLMENT_HEX_LINE_WIDTH 32 // bytes per line of the enrollment dump
#define ENROLLMENT_YIELD_EVERY_N_LINES 8 // yield every N lines of the dump
#define ENROLLMENT_SETTLE_TIME_MS 5000 // time for the serial capture before connecting

static char enrollment_line[ENROLLMENT_HEX_LINE_WIDTH * 2 + 2];

// writes one numbered line of the dump
static void emit_enrollment_line(int bytes_in_line, int *line_index) {
    enrollment_line[bytes_in_line * 2] = '\n';
    enrollment_line[bytes_in_line * 2 + 1] = '\0';
    printf("%04x:", (unsigned) *line_index);
    fputs(enrollment_line, stdout);
    (*line_index)++;
}

// prints a buffer as hex lines; the host joins them back by index
static void print_enrollment_hex_stream(const void *data, size_t length, int *column, int *lines_since_yield, int *line_index) {
    static const char digits[] = "0123456789abcdef";
    const uint8_t *bytes = (const uint8_t *) data;

    for (size_t i = 0; i < length; i++) {
        enrollment_line[*column * 2] = digits[bytes[i] >> 4];
        enrollment_line[*column * 2 + 1] = digits[bytes[i] & 0x0f];
        (*column)++;

        if (*column == ENROLLMENT_HEX_LINE_WIDTH) {
            emit_enrollment_line(ENROLLMENT_HEX_LINE_WIDTH, line_index);
            *column = 0;
            (*lines_since_yield)++;

            if (*lines_since_yield >= ENROLLMENT_YIELD_EVERY_N_LINES) {
                vTaskDelay(1);
                *lines_since_yield = 0;
            }
        }
    }
}

// dumps the enrollment data over serial (one-time, physical access)
static void print_enrollment_data(void) {
    for (int copy = 0; copy < 2; copy++) {
        int column = 0;
        int lines_since_yield = 0;
        int line_index = 0;

        printf("===ENROLLMENT_BEGIN===\n");
        print_enrollment_hex_stream(puf_response_region(), PUF_RESPONSE_REGION_WORDS * sizeof(uint32_t), &column, &lines_since_yield, &line_index);
        print_enrollment_hex_stream(puf_response_mask(), PUF_RESPONSE_REGION_WORDS * sizeof(uint32_t), &column, &lines_since_yield, &line_index);

        if (column != 0) {
            emit_enrollment_line(column, &line_index);
        }

        printf("===ENROLLMENT_COUNT=%d===\n", line_index);
        printf("===ENROLLMENT_END===\n");
    }
}

// runs an attestation round with the Verifier, then waits for the next one
void attestation_task(void *pvParameters) {
    puf_type puf;

    printf("===================== PROVER =====================\n\n");

    if (initialize_puf(&puf) == false) {
        ESP_LOGE(TASK_TAG, "Initializing the PUF failed");
        vTaskDelete(NULL);
    }

    print_puf(&puf);
    printf("\n");

    print_enrollment_data();

    printf("PROVER - Enrollment completed\n\n");

    vTaskDelay(pdMS_TO_TICKS(ENROLLMENT_SETTLE_TIME_MS));

    while (true) {
        protocol_busy = true;

        int64_t start_time;
        memory_type memory;
        esp_tls_t *connection = NULL;
        attestation_parameters_type attestation_parameters;
        uint8_t *final_hash = NULL;
        puf_response_type *responses = NULL;
        int total_responses = 0;
        int total_bytes_sent;
        int64_t end_time;
        int64_t execution_time_in_microseconds;
        double execution_time_in_milliseconds;
        double execution_time_in_seconds;

        if (initialize_memory(&memory, 1024) == false) {
            ESP_LOGE(TASK_TAG, "Initializing the memory failed");
            vTaskDelete(NULL);
        }

        print_memory(&memory);
        printf("\n");

        if (create_tls_client(&connection) == false) {
            ESP_LOGE(TASK_TAG, "Connecting to the verifier over TLS failed");
            vTaskDelete(NULL);
        }

        start_time = esp_timer_get_time();

        printf("PROVER - Connection with the verifier established\n\n");

        printf("Verifier:\n");
        printf(" - IP address: %s\n", IP_ADDRESS);
        printf(" - Port: %d\n\n", PORT);

        printf("PROVER - Waiting to receive the attestation parameters\n");

        if (recv_all(connection, &attestation_parameters, sizeof(attestation_parameters)) == false) {
            ESP_LOGE(TASK_TAG, "Receiving the attestation parameters from the verifier failed");
            close_tls_client(connection);
            vTaskDelete(NULL);
        }

        printf("PROVER - Received the attestation parameters\n\n");

        printf("Attestation parameters:\n");
        printf(" - Challenge: %08lx%08lx%08lx%08lx\n", attestation_parameters.challenge.part[0], attestation_parameters.challenge.part[1], attestation_parameters.challenge.part[2], attestation_parameters.challenge.part[3]);
        printf(" - Nonce: %d\n", attestation_parameters.nonce);
        printf(" - Security parameter: %d\n\n", attestation_parameters.security_parameter);

        final_hash = (uint8_t *) malloc(SHA256_HASH_LENGTH);

        if (final_hash == NULL) {
            ESP_LOGE(TASK_TAG, "Allocating memory for the final hash failed");
            close_tls_client(connection);
            vTaskDelete(NULL);
        }

        int64_t run_attestation_start_time = esp_timer_get_time();

        attestation_running = true;
        bool attestation_ok = run_attestation(&puf, &memory, &attestation_parameters.challenge, attestation_parameters.nonce, attestation_parameters.security_parameter, &responses, &total_responses, final_hash);
        attestation_running = false;

        if (attestation_ok == false) {
            ESP_LOGE(TASK_TAG, "The attestation process failed");
            close_tls_client(connection);
            release_attestation_resources(responses, final_hash);
            vTaskDelete(NULL);
        }

        double run_attestation_duration_in_milliseconds = (double) (esp_timer_get_time() - run_attestation_start_time) / 1000.0;

        printf("PROVER - Attestation process completed\n\n");

        printf("Result:\n");
        printf(" - Final hash: ");
        print_sha256_hash(final_hash);
        printf("\n");

        if (send_all(connection, &total_responses, sizeof(total_responses)) == false) {
            ESP_LOGE(TASK_TAG, "Sending the number of responses to the verifier failed");
            close_tls_client(connection);
            release_attestation_resources(responses, final_hash);
            vTaskDelete(NULL);
        }

        total_bytes_sent = sizeof(total_responses);
        printf("PROVER - Sent the number of responses - Size: %d bytes\n", total_bytes_sent);

        if (send_all(connection, responses, total_responses * sizeof(puf_response_type)) == false) {
            ESP_LOGE(TASK_TAG, "Sending the responses to the verifier failed");
            close_tls_client(connection);
            release_attestation_resources(responses, final_hash);
            vTaskDelete(NULL);
        }

        total_bytes_sent = total_responses * sizeof(puf_response_type);
        printf("PROVER - Sent the responses - Size: %d bytes\n", total_bytes_sent);

        if (send_all(connection, final_hash, SHA256_HASH_LENGTH) == false) {
            ESP_LOGE(TASK_TAG, "Sending the final hash to the verifier failed");
            close_tls_client(connection);
            release_attestation_resources(responses, final_hash);
            vTaskDelete(NULL);
        }

        total_bytes_sent = SHA256_HASH_LENGTH;
        printf("PROVER - Sent the final hash - Size: %d bytes\n\n", total_bytes_sent);

        end_time = esp_timer_get_time();
        execution_time_in_microseconds = end_time - start_time;
        execution_time_in_milliseconds = (double) execution_time_in_microseconds / 1000.0;
        execution_time_in_seconds = (double) execution_time_in_microseconds / 1000000.0;

        printf("Execution time:\n");
        printf(" - %lld microseconds\n", execution_time_in_microseconds);
        printf(" - %.3f milliseconds\n", execution_time_in_milliseconds);
        printf(" - %.3f seconds\n\n", execution_time_in_seconds);

        printf("CSV_TIMING,%d,%.3f,%.3f\n\n", attestation_parameters.security_parameter, execution_time_in_milliseconds, run_attestation_duration_in_milliseconds);

        close_tls_client(connection);
        release_attestation_resources(responses, final_hash);

        printf("==================================================\n\n");

        protocol_busy = false;
        vTaskDelay(pdMS_TO_TICKS(30000));
    }

    vTaskDelete(NULL);
}
