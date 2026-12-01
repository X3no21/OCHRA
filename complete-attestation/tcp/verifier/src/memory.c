#include "memory.h"

// copies block block_index into block
bool get_block(memory_type *memory, int block_index, uint8_t *block) {
    if (memory == NULL) {
        fprintf(stderr, "The pointer to the memory is null\n");
        return false;
    }

    if (block_index < 0 || block_index >= memory->total_blocks) {
        fprintf(stderr, "The block index is out of bounds\n");
        return false;
    }

    if (block == NULL) {
        fprintf(stderr, "The pointer to the block is null\n");
        return false;
    }

    if (lseek(memory->fd, memory->block_size * block_index, SEEK_SET) == -1) {
        fprintf(stderr, "Moving the file pointer to the block's position failed\n");
        return false;
    }

    if (read(memory->fd, block, memory->block_size) != memory->block_size) {
        fprintf(stderr, "Reading the block failed\n");
        return false;
    }

    return true;
}

// opens the attested memory and splits it into blocks of block_size bytes
bool initialize_memory(memory_type *memory, int block_size) {
    if (memory == NULL) {
        fprintf(stderr, "The pointer to the memory is null\n");
        return false;
    }

    if (block_size <= 0 || block_size > MAX_BLOCK_SIZE) {
        fprintf(stderr, "The block size is out of bounds\n");
        return false;
    }

    memory->fd = open("partition.bin", O_RDONLY);

    if (memory->fd < 0) {
        fprintf(stderr, "Initializing the file descriptor failed\n");
        return false;
    }

    memory->size = lseek(memory->fd, 0, SEEK_END);

    if (memory->size == -1) {
        fprintf(stderr, "Initializing the size failed\n");
        return false;
    }

    memory->block_size = block_size;
    memory->total_blocks = memory->size / memory->block_size;

    return true;
}

void print_block(const uint8_t *block, int size, char format) {
    if (block == NULL) {
        fprintf(stderr, "The pointer to the block is null\n");
        return;
    }

    if (size <= 0) {
        fprintf(stderr, "The size is not valid\n");
        return;
    }

    printf("\n");

    switch (format) {
        case 'b':
            for (int i = 0; i < size; i++) {
                for (int j = 7; j >= 0; j--) {
                    printf("%d", (block[i] >> j) & 1);
                }

                printf(" ");

                if ((i + 1) % 8 == 0) {
                    printf("\n");
                }
            }

            if (size % 8 != 0) {
                printf("\n");
            }

            break;

        case 'h':
            for (int i = 0; i < size; i++) {
                printf("%02x ", block[i]);

                if ((i + 1) % 16 == 0) {
                    printf("\n");
                }
            }

            if (size % 16 != 0) {
                printf("\n");
            }

            break;

        default:
            fprintf(stderr, "The format is not recognized\n");
    }
}

void print_memory(const memory_type *memory) {
    if (memory == NULL) {
        fprintf(stderr, "The pointer to the memory is null\n");
        return;
    }

    printf("Memory:\n");
    printf(" - Size: %d bytes\n", memory->size);
    printf(" - Block size: %d bytes\n", memory->block_size);
    printf(" - Number of blocks: %d\n", memory->total_blocks);
}
