/**
 * CryptoFlow - Encryption/Decryption Module Header
 * XOR-based cipher for parallel processing
 */

#ifndef CRYPTO_H
#define CRYPTO_H

#include "config.h"

/**
 * XOR encrypt/decrypt a buffer in-place.
 * XOR is symmetric: encrypting twice with the same key returns plaintext.
 *
 * @param data     Pointer to data buffer
 * @param len      Length of data in bytes
 * @param key      Encryption key string
 * @param key_len  Length of key
 * @param offset   Byte offset in the file (for key cycling diversity)
 */
void xor_crypt(unsigned char *data, size_t len,
               const char *key, size_t key_len, size_t offset);

/**
 * Encrypt a chunk of data
 */
void encrypt_chunk(unsigned char *data, size_t len,
                   const char *key, size_t key_len,
                   int chunk_id, size_t offset);

/**
 * Decrypt a chunk of data (same as encrypt for XOR)
 */
void decrypt_chunk(unsigned char *data, size_t len,
                   const char *key, size_t key_len,
                   int chunk_id, size_t offset);

/**
 * Compute simple checksum for verification
 */
unsigned int compute_checksum(const unsigned char *data, size_t len);

#endif /* CRYPTO_H */
