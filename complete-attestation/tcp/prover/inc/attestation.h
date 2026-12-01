#ifndef ATTESTATION_H
#define ATTESTATION_H

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_log.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "psa/crypto.h"
#include "memory.h"
#include "puf.h"

#define ATTESTATION_TAG "ATTESTATION"
#define MIN_TOTAL_CRPS 2 // minimum number of CRPs
#define SHA256_HASH_LENGTH 32 // length of a SHA-256 hash in bytes
#define ATTESTATION_YIELD_EVERY_N_ITERATIONS 256 // how often the random-walk loop blocks for one tick, see run_attestation

// structure for attestation parameters
typedef struct {
    puf_challenge_type challenge;
    int nonce;
    int security_parameter;
} attestation_parameters_type;

bool calculate_block_hash(uint8_t *block, int size, const puf_response_type *response, uint8_t *previous_hash, uint8_t *block_hash);
uint32_t generate_pseudorandom_number_for_attestation(uint32_t *seed);
bool run_attestation(puf_type *puf, memory_type *memory, const puf_challenge_type *challenge, int nonce, int security_parameter, puf_response_type **responses, int *total_responses, uint8_t *final_hash);

#endif