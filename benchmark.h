/**
 * CryptoFlow - Benchmark Module Header
 * Timing and performance measurement
 */

#ifndef BENCHMARK_H
#define BENCHMARK_H

#include "config.h"

double benchmark_sequential(const char *input_file,
                            const char *key, size_t key_len);
double benchmark_parallel(const config_t *cfg);
void run_benchmark_suite(const config_t *cfg);
void save_benchmark_csv(const benchmark_result_t *results, int count);
void print_benchmark_table(const benchmark_result_t *results, int count);

/**
 * Verify file integrity using exec() + md5sum
 * Compares input and output file checksums.
 */
int verify_integrity(const char *input_file,
                     const char *output_file,
                     const char *key, size_t key_len);

#endif /* BENCHMARK_H */
