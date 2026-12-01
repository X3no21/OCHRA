#ifndef UTILITY_H
#define UTILITY_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define GREEN "\033[0;32m" // ANSI escape sequence to change the text color to green
#define MAX_TOTAL_BITS 32 // maximum number of bits
#define RED "\033[0;31m" // ANSI escape sequence to change the text color to red
#define RESET "\033[0m" // ANSI escape sequence to reset the text color to the default value
#define SHA256_HASH_LENGTH 32 // length of a SHA-256 hash in bytes

bool bits_to_unsigned_integer(int *bits, int total_bits, uint32_t *unsigned_integer);
bool compare_sha256_hashes(const uint8_t *first_hash, const uint8_t *second_hash, int *result);
void print_sha256_hash(const uint8_t *hash);
void print_timestamp();
bool unsigned_integer_to_bits(uint32_t unsigned_integer, int total_bits, int *bits);

#endif
