#include "attestation.h"

// SHA-256 of the block, the PUF response and the previous hash
bool calculate_block_hash(uint8_t *block, int size, const puf_response_type *response, uint8_t *previous_hash, uint8_t *block_hash) {
    if (block == NULL) {
        fprintf(stderr, "The pointer to the block is null\n");
        return false;
    }

    if (size <= 0) {
        fprintf(stderr, "The size is not valid\n");
        return false;
    }

    if (block_hash == NULL) {
        fprintf(stderr, "The pointer to the block's hash is null\n");
        return false;
    }

    EVP_MD_CTX *context;
    context = EVP_MD_CTX_new();

    if (context == NULL) {
        fprintf(stderr, "Creating the context failed\n");
        return false;
    }

    if (EVP_DigestInit_ex(context, EVP_sha256(), NULL) != 1) {
        fprintf(stderr, "Initializing the context failed\n");
        EVP_MD_CTX_free(context);
        return false;
    }

    if (EVP_DigestUpdate(context, (const unsigned char *) block, size) != 1) {
        fprintf(stderr, "Updating the context with the block failed\n");
        EVP_MD_CTX_free(context);
        return false;
    }

    uint8_t response_as_bytes[PUF_RESPONSE_WORDS * 4];

    for (int w = 0; w < PUF_RESPONSE_WORDS; w++) {
        response_as_bytes[4 * w] = (response->word[w] >> 24) & 0xFF;
        response_as_bytes[4 * w + 1] = (response->word[w] >> 16) & 0xFF;
        response_as_bytes[4 * w + 2] = (response->word[w] >> 8) & 0xFF;
        response_as_bytes[4 * w + 3] = response->word[w] & 0xFF;
    }

    if (EVP_DigestUpdate(context, (const unsigned char *) response_as_bytes, sizeof(response_as_bytes)) != 1) {
        fprintf(stderr, "Updating the context with the response failed\n");
        EVP_MD_CTX_free(context);
        return false;
    }

    if (previous_hash != NULL) {
        if (EVP_DigestUpdate(context, (const unsigned char *) previous_hash, SHA256_HASH_LENGTH) != 1) {
            fprintf(stderr, "Updating the context with the previous hash failed\n");
            EVP_MD_CTX_free(context);
            return false;
        }
    }

    if (EVP_DigestFinal_ex(context, block_hash, NULL) != 1) {
        fprintf(stderr, "Finalizing the hash failed\n");
        EVP_MD_CTX_free(context);
        return false;
    }

    EVP_MD_CTX_free(context);

    return true;
}

// accepts the Prover's responses if each is close enough to the expected one
bool check_remote_responses(puf_response_type *remote_responses, int total_remote_responses, puf_response_type *local_responses, int total_local_responses, puf_type *puf, int *result) {
    if (remote_responses == NULL) {
        fprintf(stderr, "The pointer to the remote responses is null\n");
        return false;
    }

    if (local_responses == NULL) {
        fprintf(stderr, "The pointer to the local responses is null\n");
        return false;
    }

    if (puf == NULL) {
        fprintf(stderr, "The pointer to the PUF is null\n");
        return false;
    }

    if (result == NULL) {
        fprintf(stderr, "The pointer to the result is null\n");
        return false;
    }

    if (total_remote_responses != total_local_responses) {
        *result = 0;
        return true;
    }

    for (int i = 0; i < total_remote_responses; i++) {
        if (puf_response_distance(&remote_responses[i], &local_responses[i]) > PUF_RESPONSE_MAX_ERRORS) {
            *result = 0;
            return true;
        }
    }

    *result = 1;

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
bool run_attestation(puf_type *puf, memory_type *memory, const puf_challenge_type *challenge, int nonce, int security_parameter, puf_response_type **local_responses, int *total_local_responses, puf_response_type *remote_responses, uint8_t *final_hash) {
    if (puf == NULL) {
        fprintf(stderr, "The pointer to the PUF is null\n");
        return false;
    }

    if (memory == NULL) {
        fprintf(stderr, "The pointer to the memory is null\n");
        return false;
    }

    if (security_parameter <= 0 || security_parameter > 100) {
        fprintf(stderr, "The security parameter is out of bounds\n");
        return false;
    }

    if (total_local_responses == NULL) {
        fprintf(stderr, "The pointer to the number of local responses is null\n");
        return false;
    }

    if (remote_responses == NULL) {
        fprintf(stderr, "The pointer to the remote responses is null\n");
        return false;
    }

    if (final_hash == NULL) {
        fprintf(stderr, "The pointer to the final hash is null\n");
        return false;
    }

    *total_local_responses = (int) fmax(MIN_TOTAL_CRPS, memory->total_blocks * security_parameter * 0.01);

    puf_response_type response;
    puf_challenge_type current_challenge;

    puf_challenge_add_nonce(&current_challenge, challenge, nonce);

    if (query_puf(puf, &current_challenge, &response) == false) {
        fprintf(stderr, "Calculating the first local response failed\n");
        return false;
    }

    *local_responses = (puf_response_type *) malloc(*total_local_responses * sizeof(puf_response_type));

    if (*local_responses == NULL) {
        fprintf(stderr, "Allocating memory for the local responses failed\n");
        return false;
    }

    memset(*local_responses, 0, *total_local_responses * sizeof(puf_response_type));
    (*local_responses)[0] = response;

    uint32_t attestation_seed = (puf_response_scalar(&remote_responses[0]) + (uint32_t) nonce) % (uint32_t) (pow(2, 32) - 1);
    int blocks_random_walk_size = memory->total_blocks * log2(memory->total_blocks);
    uint16_t *blocks_random_walk;
    blocks_random_walk = (uint16_t *) malloc(blocks_random_walk_size * sizeof(uint16_t));

    if (blocks_random_walk == NULL) {
        fprintf(stderr, "Allocating memory for the blocks' random walk failed\n");
        return false;
    }

    for (int i = 0; i < blocks_random_walk_size; i++) {
        blocks_random_walk[i] = (uint16_t) (generate_pseudorandom_number_for_attestation(&attestation_seed) % memory->total_blocks);
    }

    uint8_t *block;
    block = (uint8_t *) malloc(memory->block_size);

    if (block == NULL) {
        fprintf(stderr, "Allocating memory for a block failed\n");
        free(blocks_random_walk);
        return false;
    }

    if (get_block(memory, blocks_random_walk[0], block) == false) {
        fprintf(stderr, "Retrieving the first block failed\n");
        free(blocks_random_walk);
        free(block);
        return false;
    }

    response = remote_responses[0];

    if (calculate_block_hash(block, memory->block_size, &response, NULL, final_hash) == false) {
        fprintf(stderr, "Calculating the first block's hash failed\n");
        free(blocks_random_walk);
        free(block);
        return false;
    }

    int *crps_random_walk;
    crps_random_walk = (int *) malloc(*total_local_responses * sizeof(int));

    if (crps_random_walk == NULL) {
        fprintf(stderr, "Allocating memory for the CRPs' random walk failed\n");
        free(blocks_random_walk);
        free(block);
        return false;
    }

    for (int i = 0; i < *total_local_responses; i++) {
        crps_random_walk[i] = generate_pseudorandom_number_for_attestation(&attestation_seed) % *total_local_responses;
    }

    int iterations = 0;

    for (int i = 1; i < blocks_random_walk_size; i++) {
        if (iterations >= *total_local_responses) {
            for (int j = 0; j < *total_local_responses; j++) {
                crps_random_walk[j] = generate_pseudorandom_number_for_attestation(&attestation_seed) % *total_local_responses;
            }

            iterations = 0;
        }

        int response_index = crps_random_walk[iterations % *total_local_responses];

        if (puf_response_is_zero(&(*local_responses)[response_index])) {
            puf_next_challenge(&current_challenge, &response, nonce);

            if (query_puf(puf, &current_challenge, &response) == false) {
                fprintf(stderr, "Calculating a local response failed\n");
                free(blocks_random_walk);
                free(block);
                free(crps_random_walk);
                return false;
            }

            (*local_responses)[response_index] = response;
        }

        response = remote_responses[response_index];

        if (get_block(memory, blocks_random_walk[i], block) == false) {
            fprintf(stderr, "Retrieving a block failed\n");
            free(blocks_random_walk);
            free(block);
            free(crps_random_walk);
            return false;
        }

        if (calculate_block_hash(block, memory->block_size, &response, final_hash, final_hash) == false) {
            fprintf(stderr, "Calculating a block's hash failed\n");
            free(blocks_random_walk);
            free(block);
            free(crps_random_walk);
            return false;
        }

        iterations++;
    }

    free(blocks_random_walk);
    free(block);
    free(crps_random_walk);

    return true;
}
