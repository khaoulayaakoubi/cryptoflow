/**
 * CryptoFlow - Parallel File Encryption Pipeline
 * Configuration Header
 *
 * All configurable parameters for the pipeline.
 * Modify these values or use command-line arguments.
 */

#ifndef CONFIG_H
#define CONFIG_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/msg.h>
#include <sys/sem.h>
#include <sys/wait.h>
#include <pthread.h>
#include <errno.h>
#include <time.h>
#include <fcntl.h>

/* ──────────────────────────────────────────────
 * CONFIGURABLE PARAMETERS
 * Change these or override via command-line
 * ────────────────────────────────────────────── */

/* Number of worker processes (default) */
#define DEFAULT_NUM_PROCESSES      4

/* Number of threads per worker process (default) */
#define DEFAULT_NUM_THREADS        4

/* Chunk size in bytes for file splitting */
#define DEFAULT_CHUNK_SIZE         (64 * 1024)  /* 64 KB */

/* Maximum number of chunks (limits shared memory) */
#define MAX_CHUNKS                 256

/* Maximum file size supported (64 MB) */
#define MAX_FILE_SIZE              (64 * 1024 * 1024)

/* Shared memory key base */
#define SHM_KEY_BASE              0xCF0000

/* Message queue key */
#define MSG_KEY                   0xCF0001

/* Semaphore key */
#define SEM_KEY                   0xCF0002

/* Pipe buffer size */
#define PIPE_BUF_SIZE             1024

/* Default encryption key (XOR cipher) */
#define DEFAULT_KEY               "CryptoFlow2025"

/* ──────────────────────────────────────────────
 * IPC PERMISSIONS
 * ────────────────────────────────────────────── */
#define IPC_PERMS                 0666

/* ──────────────────────────────────────────────
 * MESSAGE TYPES
 * ────────────────────────────────────────────── */
#define MSG_TASK_ASSIGN           1
#define MSG_TASK_RESULT           2
#define MSG_BENCHMARK             3

/* ──────────────────────────────────────────────
 * DINING PHILOSOPHERS CONFIG
 * ────────────────────────────────────────────── */
#define PHILOSOPHER_THINK_TIME    1   /* seconds */
#define PHILOSOPHER_EAT_TIME      2   /* seconds */

/* ──────────────────────────────────────────────
 * SLEEPING BARBER CONFIG
 * ────────────────────────────────────────────── */
#define BARBER_CHAIRS             4   /* Number of waiting chairs */
#define BARBER_HAIRCUT_TIME       2   /* seconds per "haircut" (task) */

/* ──────────────────────────────────────────────
 * LOGGING
 * ────────────────────────────────────────────── */
#define LOG_INFO(fmt, ...)  fprintf(stdout, "[INFO]  " fmt "\n", ##__VA_ARGS__)
#define LOG_WARN(fmt, ...)  fprintf(stderr, "[WARN]  " fmt "\n", ##__VA_ARGS__)
#define LOG_ERROR(fmt, ...) fprintf(stderr, "[ERROR] " fmt "\n", ##__VA_ARGS__)

/* ──────────────────────────────────────────────
 * BENCHMARK OUTPUT FILE
 * ────────────────────────────────────────────── */
#define BENCHMARK_FILE            "benchmark_results.csv"

/* ──────────────────────────────────────────────
 * DATA STRUCTURES
 * ────────────────────────────────────────────── */

/**
 * Task message structure for message queue
 */
typedef struct {
    long mtype;                     /* Message type */
    int  task_id;                   /* Chunk/task identifier */
    int  chunk_offset;             /* Offset in shared memory */
    int  chunk_size;               /* Size of this chunk */
    int  worker_id;                /* Assigned worker ID */
    int  operation;                /* 0=encrypt, 1=decrypt */
} task_message_t;

/**
 * Result message structure
 */
typedef struct {
    long mtype;                     /* Message type */
    int  task_id;                   /* Completed task ID */
    int  worker_id;                 /* Worker that completed it */
    int  status;                    /* 0=success, -1=error */
    double elapsed_ms;             /* Time taken */
} result_message_t;

/**
 * Benchmark result for one run
 */
typedef struct {
    int num_processes;
    int num_threads;
    long file_size;
    double sequential_time_ms;
    double parallel_time_ms;
    double speedup;
} benchmark_result_t;

/**
 * Pipe message for status communication
 */
typedef struct {
    int  worker_id;
    int  status;                    /* 0=idle, 1=working, 2=done, -1=error */
    int  tasks_completed;
    char message[256];
} pipe_message_t;

/**
 * Configuration structure (populated from CLI or defaults)
 */
typedef struct {
    int num_processes;
    int num_threads;
    int chunk_size;
    char input_file[512];
    char output_file[512];
    char key[256];
    int  operation;                 /* 0=encrypt, 1=decrypt, 2=benchmark */
    int  verbose;
    int  run_philosophers;         /* Run dining philosophers demo */
    int  run_barber;               /* Run sleeping barber demo */
    int  barber_chairs;
} config_t;

/**
 * Parse command-line arguments into config
 */
void parse_args(int argc, char *argv[], config_t *cfg);

/**
 * Print usage information
 */
void print_usage(const char *prog_name);

/**
 * Print current configuration
 */
void print_config(const config_t *cfg);

#endif /* CONFIG_H */
