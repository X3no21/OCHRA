#include "utility.h"

// bits (MSB first) to uint32
bool bits_to_unsigned_integer(int *bits, int total_bits, uint32_t *unsigned_integer) {
    if (bits == NULL) {
        ESP_LOGE(UTILITY_TAG, "The pointer to the bits is null");
        return false;
    }

    if (total_bits <= 0 || total_bits > MAX_TOTAL_BITS) {
        ESP_LOGE(UTILITY_TAG, "The number of bits is out of bounds");
        return false;
    }

    if (unsigned_integer == NULL) {
        ESP_LOGE(UTILITY_TAG, "The pointer to the unsigned integer is null");
        return false;
    }

    *unsigned_integer = (uint32_t) 0;

    for (int i = 0; i < total_bits; i++) {
        if (bits[i] != 0 && bits[i] != 1) {
            ESP_LOGE(UTILITY_TAG, "A bit has an invalid value");
            return false;
        }

        *unsigned_integer = (*unsigned_integer << 1) | bits[i];
    }

    return true;
}

void print_sha256_hash(const uint8_t *hash) {
    if (hash == NULL) {
        ESP_LOGE(UTILITY_TAG, "The pointer to the hash is null");
        return;
    }

    for (int i = 0; i < SHA256_HASH_LENGTH; i++) {
        printf("%02x", hash[i]);
    }

    printf("\n");
}

// uint32 to bits (MSB first)
bool unsigned_integer_to_bits(uint32_t unsigned_integer, int total_bits, int *bits) {
    if (total_bits <= 0 || total_bits > MAX_TOTAL_BITS) {
        ESP_LOGE(UTILITY_TAG, "The number of bits is out of bounds");
        return false;
    }

    if (bits == NULL) {
        ESP_LOGE(UTILITY_TAG, "The pointer to the bits is null");
        return false;
    }

    for (int i = 0; i < total_bits; i++) {
        bits[total_bits - i - 1] = (unsigned_integer >> i) & 1;
    }

    return true;
}
