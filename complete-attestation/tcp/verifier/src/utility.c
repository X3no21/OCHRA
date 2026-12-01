#include "utility.h"

// bits (MSB first) to uint32
bool bits_to_unsigned_integer(int *bits, int total_bits, uint32_t *unsigned_integer) {
    if (bits == NULL) {
        fprintf(stderr, "The pointer to the bits is null\n");
        return false;
    }

    if (total_bits <= 0 || total_bits > MAX_TOTAL_BITS) {
        fprintf(stderr, "The number of bits is out of bounds\n");
        return false;
    }

    if (unsigned_integer == NULL) {
        fprintf(stderr, "The pointer to the unsigned integer is null\n");
        return false;
    }

    *unsigned_integer = (uint32_t) 0;

    for (int i = 0; i < total_bits; i++) {
        if (bits[i] != 0 && bits[i] != 1) {
            fprintf(stderr, "A bit has an invalid value\n");
            return false;
        }

        *unsigned_integer = (*unsigned_integer << 1) | bits[i];
    }

    return true;
}

// sets *result to 1 if the two hashes match, 0 otherwise
bool compare_sha256_hashes(const uint8_t *first_hash, const uint8_t *second_hash, int *result) {
    if (first_hash == NULL) {
        fprintf(stderr, "The pointer to the first hash is null\n");
        return false;
    }

    if (second_hash == NULL) {
        fprintf(stderr, "The pointer to the second hash is null\n");
        return false;
    }

    if (result == NULL) {
        fprintf(stderr, "The pointer to the result is null\n");
        return false;
    }

    *result = (memcmp(first_hash, second_hash, SHA256_HASH_LENGTH) == 0) ? 1 : 0;

    return true;
}

void print_sha256_hash(const uint8_t *hash) {
    if (hash == NULL) {
        fprintf(stderr, "The pointer to the hash is null\n");
        return;
    }

    for (int i = 0; i < SHA256_HASH_LENGTH; i++) {
        printf("%02x", hash[i]);
    }

    printf("\n");
}

void print_timestamp() {
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);

    printf("[%02d:%02d:%02d] ", tm->tm_hour, tm->tm_min, tm->tm_sec);
}

// uint32 to bits (MSB first)
bool unsigned_integer_to_bits(uint32_t unsigned_integer, int total_bits, int *bits) {
    if (total_bits <= 0 || total_bits > MAX_TOTAL_BITS) {
        fprintf(stderr, "The number of bits is out of bounds\n");
        return false;
    }

    if (bits == NULL) {
        fprintf(stderr, "The pointer to the bits is null\n");
        return false;
    }

    for (int i = 0; i < total_bits; i++) {
        bits[total_bits - i - 1] = (unsigned_integer >> i) & 1;
    }

    return true;
}
