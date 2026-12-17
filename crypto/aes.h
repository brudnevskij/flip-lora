#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define AES_BLOCK_SIZE 16

typedef struct {
    uint8_t round_keys[15 * AES_BLOCK_SIZE];
    uint8_t rounds;
} AesContext;

bool aes_init(AesContext* ctx, const uint8_t* key, size_t key_len);
