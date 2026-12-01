#ifndef UTILITY_H
#define UTILITY_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "esp_log.h"

#define MAX_TOTAL_BITS 32 // maximum number of bits
#define SHA256_HASH_LENGTH 32 // length of a SHA-256 hash in bytes
#define UTILITY_TAG "UTILITY"

bool bits_to_unsigned_integer(int *bits, int total_bits, uint32_t *unsigned_integer);
void print_sha256_hash(const uint8_t *hash);
bool unsigned_integer_to_bits(uint32_t unsigned_integer, int total_bits, int *bits);

#endif
