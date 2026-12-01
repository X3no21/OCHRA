#include "memory.h"

// copies block block_index into block
bool get_block(memory_type *memory, int block_index, uint8_t *block) {
    if (memory == NULL) {
        ESP_LOGE(MEMORY_TAG, "The pointer to the memory is null");
        return false;
    }

    if (block_index < 0 || block_index >= memory->total_blocks) {
        ESP_LOGE(MEMORY_TAG, "The block index is out of bounds");
        return false;
    }

    if (block == NULL) {
        ESP_LOGE(MEMORY_TAG, "The pointer to the block is null");
        return false;
    }

    if (esp_partition_read(memory->partition, memory->block_size * block_index, block, memory->block_size) != ESP_OK) {
        ESP_LOGE(MEMORY_TAG, "Reading the block failed");
        return false;
    }

    return true;
}

// opens the attested memory and splits it into blocks of block_size bytes
bool initialize_memory(memory_type *memory, int block_size) {
    if (memory == NULL) {
        ESP_LOGE(MEMORY_TAG, "The pointer to the memory is null");
        return false;
    }

    if (block_size <= 0 || block_size > MAX_BLOCK_SIZE) {
        ESP_LOGE(MEMORY_TAG, "The block size is out of bounds");
        return false;
    }

    memory->partition = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_ANY, NULL);

    if (memory->partition == NULL) {
        ESP_LOGE(MEMORY_TAG, "Initializing the partition failed");
        return false;
    }

    memory->size = memory->partition->size;
    memory->block_size = block_size;
    memory->total_blocks = memory->size / memory->block_size;

    return true;
}

void print_block(const uint8_t *block, int size, char format) {
    if (block == NULL) {
        ESP_LOGE(MEMORY_TAG, "The pointer to the block is null");
        return;
    }

    if (size <= 0) {
        ESP_LOGE(MEMORY_TAG, "The size is not valid");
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
            ESP_LOGE(MEMORY_TAG, "The format is not recognized");
    }
}

void print_memory(const memory_type *memory) {
    if (memory == NULL) {
        ESP_LOGE(MEMORY_TAG, "The pointer to the memory is null");
        return;
    }

    printf("Memory:\n");
    printf(" - Size: %d bytes\n", memory->size);
    printf(" - Block size: %d bytes\n", memory->block_size);
    printf(" - Number of blocks: %d\n", memory->total_blocks);
}
