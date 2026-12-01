#include "attestation.h"

// SHA-256 of the block, the PUF response and the previous hash
bool calculate_block_hash(uint8_t *block, int size, const puf_response_type *response, uint8_t *previous_hash, uint8_t *block_hash) {
    if (block == NULL) {
        ESP_LOGE(ATTESTATION_TAG, "The pointer to the block is null");
        return false;
    }

    if (size <= 0) {
        ESP_LOGE(ATTESTATION_TAG, "The size is not valid");
        return false;
    }

    if (block_hash == NULL) {
        ESP_LOGE(ATTESTATION_TAG, "The pointer to the block's hash is null");
        return false;
    }

    int input_size = size + PUF_RESPONSE_WORDS * 4 + (previous_hash != NULL ? SHA256_HASH_LENGTH : 0);
    uint8_t *input = (uint8_t *) malloc(input_size);

    if (input == NULL) {
        ESP_LOGE(ATTESTATION_TAG, "Allocating memory for the concatenated input failed");
        return false;
    }

    memcpy(input, block, size);

    for (int w = 0; w < PUF_RESPONSE_WORDS; w++) {
        input[size + 4 * w] = (response->word[w] >> 24) & 0xFF;
        input[size + 4 * w + 1] = (response->word[w] >> 16) & 0xFF;
        input[size + 4 * w + 2] = (response->word[w] >> 8) & 0xFF;
        input[size + 4 * w + 3] = response->word[w] & 0xFF;
    }

    if (previous_hash != NULL) {
        memcpy(input + size + PUF_RESPONSE_WORDS * 4, previous_hash, SHA256_HASH_LENGTH);
    }

    uint8_t computed_hash[SHA256_HASH_LENGTH];
    size_t computed_hash_length;

    psa_status_t hash_status = psa_hash_compute(PSA_ALG_SHA_256, input, input_size, computed_hash, sizeof(computed_hash), &computed_hash_length);

    free(input);

    if (hash_status != PSA_SUCCESS) {
        ESP_LOGE(ATTESTATION_TAG, "Computing the hash failed");
        return false;
    }

    memcpy(block_hash, computed_hash, SHA256_HASH_LENGTH);

    return true;
}

// LCG step used to pick the next memory block
uint32_t generate_pseudorandom_number_for_attestation(uint32_t *seed) {
    uint32_t multiplier = 1664525;
    uint32_t increment = 1013904223;
    uint32_t modulus = 4294967295;

    *seed = (multiplier * (*seed) + increment) % modulus;

    return *seed;
}

// random walk over memory driven by PUF responses; returns the responses and the final hash
bool run_attestation(puf_type *puf, memory_type *memory, const puf_challenge_type *challenge, int nonce, int security_parameter, puf_response_type **responses, int *total_responses, uint8_t *final_hash) {
    if (puf == NULL) {
        ESP_LOGE(ATTESTATION_TAG, "The pointer to the PUF is null");
        return false;
    }

    if (memory == NULL) {
        ESP_LOGE(ATTESTATION_TAG, "The pointer to the memory is null");
        return false;
    }

    if (security_parameter <= 0 || security_parameter > 100) {
        ESP_LOGE(ATTESTATION_TAG, "The security parameter is out of bounds");
        return false;
    }

    if (total_responses == NULL) {
        ESP_LOGE(ATTESTATION_TAG, "The pointer to the number of responses is null");
        return false;
    }

    if (final_hash == NULL) {
        ESP_LOGE(ATTESTATION_TAG, "The pointer to the final hash is null");
        return false;
    }

    *total_responses = (int) fmax(MIN_TOTAL_CRPS, memory->total_blocks * security_parameter * 0.01);

    puf_response_type response;
    puf_challenge_type current_challenge;

    puf_challenge_add_nonce(&current_challenge, challenge, nonce);

    if (query_puf(puf, &current_challenge, &response) == false) {
        ESP_LOGE(ATTESTATION_TAG, "Calculating the first response failed");
        return false;
    }

    *responses = (puf_response_type *) malloc(*total_responses * sizeof(puf_response_type));

    if (*responses == NULL) {
        ESP_LOGE(ATTESTATION_TAG, "Allocating memory for the responses failed");
        return false;
    }

    memset(*responses, 0, *total_responses * sizeof(puf_response_type));
    (*responses)[0] = response;

    uint32_t attestation_seed = (puf_response_scalar(&response) + (uint32_t) nonce) % (uint32_t) (pow(2, 32) - 1);
    int blocks_random_walk_size = memory->total_blocks * log2(memory->total_blocks);
    uint16_t *blocks_random_walk;
    blocks_random_walk = (uint16_t *) malloc(blocks_random_walk_size * sizeof(uint16_t));

    if (blocks_random_walk == NULL) {
        ESP_LOGE(ATTESTATION_TAG, "Allocating memory for the blocks' random walk failed");
        return false;
    }

    for (int i = 0; i < blocks_random_walk_size; i++) {
        blocks_random_walk[i] = (uint16_t) (generate_pseudorandom_number_for_attestation(&attestation_seed) % memory->total_blocks);
    }

    uint8_t *block;
    block = (uint8_t *) malloc(memory->block_size);

    if (block == NULL) {
        ESP_LOGE(ATTESTATION_TAG, "Allocating memory for a block failed");
        free(blocks_random_walk);
        return false;
    }

    if (get_block(memory, blocks_random_walk[0], block) == false) {
        ESP_LOGE(ATTESTATION_TAG, "Retrieving the first block failed");
        free(blocks_random_walk);
        free(block);
        return false;
    }

    if (calculate_block_hash(block, memory->block_size, &response, NULL, final_hash) == false) {
        ESP_LOGE(ATTESTATION_TAG, "Calculating the first block's hash failed");
        free(blocks_random_walk);
        free(block);
        return false;
    }

    int *crps_random_walk;
    crps_random_walk = (int *) malloc(*total_responses * sizeof(int));

    if (crps_random_walk == NULL) {
        ESP_LOGE(ATTESTATION_TAG, "Allocating memory for the CRPs' random walk failed");
        free(blocks_random_walk);
        free(block);
        return false;
    }

    for (int i = 0; i < *total_responses; i++) {
        crps_random_walk[i] = generate_pseudorandom_number_for_attestation(&attestation_seed) % *total_responses;
    }

    int iterations = 0;

    for (int i = 1; i < blocks_random_walk_size; i++) {
        if (iterations >= *total_responses) {
            for (int j = 0; j < *total_responses; j++) {
                crps_random_walk[j] = generate_pseudorandom_number_for_attestation(&attestation_seed) % *total_responses;
            }

            iterations = 0;
        }

        int response_index = crps_random_walk[iterations % *total_responses];

        if (puf_response_is_zero(&(*responses)[response_index])) {
            puf_next_challenge(&current_challenge, &response, nonce);

            if (query_puf(puf, &current_challenge, &response) == false) {
                ESP_LOGE(ATTESTATION_TAG, "Calculating a response failed");
                free(blocks_random_walk);
                free(block);
                free(crps_random_walk);
                return false;
            }

            (*responses)[response_index] = response;
        } else {
            response = (*responses)[response_index];
        }

        if (get_block(memory, blocks_random_walk[i], block) == false) {
            ESP_LOGE(ATTESTATION_TAG, "Retrieving a block failed");
            free(blocks_random_walk);
            free(block);
            free(crps_random_walk);
            return false;
        }

        if (calculate_block_hash(block, memory->block_size, &response, final_hash, final_hash) == false) {
            ESP_LOGE(ATTESTATION_TAG, "Calculating a block's hash failed");
            free(blocks_random_walk);
            free(block);
            free(crps_random_walk);
            return false;
        }

        iterations++;

        if (i % ATTESTATION_YIELD_EVERY_N_ITERATIONS == 0) {
            vTaskDelay(1);
        }
    }

    free(blocks_random_walk);
    free(block);
    free(crps_random_walk);

    return true;
}
