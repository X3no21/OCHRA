#ifndef MEMORY_H
#define MEMORY_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <fcntl.h>
#include <unistd.h>

#define MAX_BLOCK_SIZE 8192 // maximum size of a block in bytes

// structure for a memory
typedef struct {
    int fd;
    int size;
    int block_size; // size of a block in bytes
    int total_blocks;
} memory_type;

bool get_block(memory_type *memory, int block_index, uint8_t *block);
bool initialize_memory(memory_type *memory, int block_size);
void print_block(const uint8_t *block, int size, char format);
void print_memory(const memory_type *memory);

#endif
