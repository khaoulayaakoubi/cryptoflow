/**
 * CryptoFlow - Worker Module Header
 */

#ifndef WORKER_H
#define WORKER_H

#include "config.h"

typedef struct {
    int thread_id;
    int worker_id;
    int chunk_id;
    unsigned char *data;
    size_t data_offset;
    size_t data_len;
    const char *key;
    size_t key_len;
    int operation;
    double *thread_time;
} thread_arg_t;

void worker_process(int worker_id, int num_threads,
                    int msqid, int pipe_fd,
                    const char *key, size_t key_len,
                    int operation, int shm_id);

void *worker_thread(void *arg);

int exec_command(const char *command, char *output, size_t out_len);

#endif /* WORKER_H */
