/**
 * CryptoFlow - Encryption/Decryption Implementation
 * Uses XOR cipher for simplicity and parallelizability.
 */

#include "crypto.h"

void xor_crypt(unsigned char *data, size_t len,
               const char *key, size_t key_len, size_t offset)
{
    if (key_len == 0 || key == NULL || data == NULL) return;

    for (size_t i = 0; i < len; i++) {
        size_t key_pos = (offset + i) % key_len;
        data[i] ^= (unsigned char)key[key_pos];
    }
}

void encrypt_chunk(unsigned char *data, size_t len,
                   const char *key, size_t key_len,
                   int chunk_id, size_t offset)
{
    (void)chunk_id;
    xor_crypt(data, len, key, key_len, offset);
}

void decrypt_chunk(unsigned char *data, size_t len,
                   const char *key, size_t key_len,
                   int chunk_id, size_t offset)
{
    (void)chunk_id;
    xor_crypt(data, len, key, key_len, offset);
}

unsigned int compute_checksum(const unsigned char *data, size_t len)
{
    unsigned int checksum = 0;
    for (size_t i = 0; i < len; i++) {
        checksum += data[i];
        checksum = (checksum << 1) | (checksum >> 31);
    }
    return checksum;
}
