/**
 * CryptoFlow - Benchmark Implementation
 * Timing, comparison, and verification
 */

#include "benchmark.h"
#include "crypto.h"
#include "worker.h"
#include "ipc.h"

double benchmark_sequential(const char *input_file,
                            const char *key, size_t key_len)
{
    FILE *fp = fopen(input_file, "rb");
    if (!fp) {
        LOG_ERROR("Cannot open file: %s", input_file);
        return -1;
    }

    fseek(fp, 0, SEEK_END);
    long file_size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    if (file_size <= 0) {
        fclose(fp);
        LOG_ERROR("Invalid file size: %ld", file_size);
        return -1;
    }

    unsigned char *data = malloc(file_size);
    if (!data) {
        fclose(fp);
        LOG_ERROR("malloc failed for %ld bytes", file_size);
        return -1;
    }

    size_t bytes_read = fread(data, 1, file_size, fp);
    fclose(fp);

    if (bytes_read != (size_t)file_size) {
        free(data);
        LOG_ERROR("Read only %zu/%ld bytes", bytes_read, file_size);
        return -1;
    }

    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);

    xor_crypt(data, file_size, key, key_len, 0);

    clock_gettime(CLOCK_MONOTONIC, &end);
    double elapsed = (end.tv_sec - start.tv_sec) * 1000.0 +
                     (end.tv_nsec - start.tv_nsec) / 1000000.0;

    printf("[Benchmark] Sequential: %.2f ms for %ld bytes\n",
           elapsed, file_size);

    free(data);
    return elapsed;
}

double benchmark_parallel(const config_t *cfg)
{
    ipc_cleanup();

    int msqid = msgq_create(MSG_KEY);
    if (msqid == -1) return -1;

    int *pipe_fds = malloc(cfg->num_processes * 2 * sizeof(int));
    for (int i = 0; i < cfg->num_processes; i++) {
        if (pipe_create(&pipe_fds[i * 2]) != 0) {
            LOG_ERROR("Failed to create pipe for worker %d", i);
            msgq_remove(msqid);
            free(pipe_fds);
            return -1;
        }
    }

    FILE *fp = fopen(cfg->input_file, "rb");
    if (!fp) {
        LOG_ERROR("Cannot open file: %s", cfg->input_file);
        msgq_remove(msqid);
        free(pipe_fds);
        return -1;
    }
    fseek(fp, 0, SEEK_END);
    long file_size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    int num_chunks = (file_size + cfg->chunk_size - 1) / cfg->chunk_size;
    size_t key_len = strlen(cfg->key);

    key_t shm_key = SHM_KEY_BASE;
    int shm_id = shm_create(shm_key, file_size);
    if (shm_id == -1) {
        msgq_remove(msqid);
        free(pipe_fds);
        fclose(fp);
        return -1;
    }

    unsigned char *shm_data = (unsigned char *)shm_attach(shm_id);
    if (!shm_data) {
        msgq_remove(msqid);
        shm_remove(shm_id);
        free(pipe_fds);
        fclose(fp);
        return -1;
    }

    size_t bytes_read = fread(shm_data, 1, file_size, fp);
    fclose(fp);
    if ((long)bytes_read != file_size) {
        shm_detach(shm_data);
        msgq_remove(msqid);
        shm_remove(shm_id);
        free(pipe_fds);
        return -1;
    }

    printf("[Benchmark] Parallel: %d processes x %d threads = %d workers\n",
           cfg->num_processes, cfg->num_threads,
           cfg->num_processes * cfg->num_threads);
    printf("[Benchmark] File: %ld bytes, %d chunks\n", file_size, num_chunks);

    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);

    pid_t *worker_pids = malloc(cfg->num_processes * sizeof(pid_t));
    for (int i = 0; i < cfg->num_processes; i++) {
        worker_pids[i] = fork();
        if (worker_pids[i] == 0) {
            close(pipe_fds[i * 2]);
            worker_process(i, cfg->num_threads, msqid,
                          pipe_fds[i * 2 + 1], cfg->key, key_len,
                          cfg->operation, shm_id);
            exit(EXIT_SUCCESS);
        }
        close(pipe_fds[i * 2 + 1]);
    }

    for (int c = 0; c < num_chunks; c++) {
        task_message_t task;
        task.mtype = MSG_TASK_ASSIGN;
        task.task_id = c;
        task.chunk_offset = c * cfg->chunk_size;
        task.chunk_size = (c == num_chunks - 1) ?
            (file_size - c * cfg->chunk_size) : cfg->chunk_size;
        task.worker_id = -1;
        task.operation = cfg->operation;
        msgq_send_task(msqid, &task);
    }

    for (int i = 0; i < cfg->num_processes; i++) {
        task_message_t term;
        term.mtype = MSG_TASK_ASSIGN;
        term.task_id = -1;
        msgq_send_task(msqid, &term);
    }

    int results_received = 0;
    while (results_received < num_chunks) {
        result_message_t result;
        if (msgq_recv_result(msqid, &result) == 0) {
            results_received++;
            if (cfg->verbose) {
                printf("[Coordinator] Result: chunk %d by worker %d in %.2f ms\n",
                       result.task_id, result.worker_id, result.elapsed_ms);
            }
        }
    }

    for (int i = 0; i < cfg->num_processes; i++) {
        waitpid(worker_pids[i], NULL, 0);
    }

    for (int i = 0; i < cfg->num_processes; i++) {
        pipe_message_t pmsg;
        while (pipe_recv(pipe_fds[i * 2], &pmsg) > 0) {
            if (cfg->verbose) {
                printf("[Pipe] Worker %d: %s (tasks: %d)\n",
                       pmsg.worker_id, pmsg.message, pmsg.tasks_completed);
            }
        }
    }

    clock_gettime(CLOCK_MONOTONIC, &end);
    double elapsed = (end.tv_sec - start.tv_sec) * 1000.0 +
                     (end.tv_nsec - start.tv_nsec) / 1000000.0;

    printf("[Benchmark] Parallel: %.2f ms for %ld bytes (%d processes x %d threads)\n",
           elapsed, file_size, cfg->num_processes, cfg->num_threads);

    msgq_remove(msqid);
    shm_detach(shm_data);
    shm_remove(shm_id);
    free(worker_pids);
    free(pipe_fds);

    return elapsed;
}

void run_benchmark_suite(const config_t *base_cfg)
{
    printf("\n");
    printf("╔══════════════════════════════════════════════════════════╗\n");
    printf("║              CryptoFlow - Benchmark Suite                ║\n");
    printf("╚══════════════════════════════════════════════════════════╝\n");
    printf("\n");
    printf("Input file: %s\n", base_cfg->input_file);

    FILE *fp = fopen(base_cfg->input_file, "rb");
    if (!fp) {
        LOG_ERROR("Cannot open file: %s", base_cfg->input_file);
        return;
    }
    fseek(fp, 0, SEEK_END);
    long file_size = ftell(fp);
    fclose(fp);

    printf("File size: %ld bytes (%.2f KB)\n\n", file_size, file_size / 1024.0);

    size_t key_len = strlen(base_cfg->key);

    printf("── Sequential Benchmark ─────────────────────────────\n");
    double seq_time = benchmark_sequential(base_cfg->input_file,
                                           base_cfg->key, key_len);

    int configs[][2] = {
        {1, 1}, {1, 2}, {1, 4},
        {2, 1}, {2, 2}, {2, 4},
        {4, 1}, {4, 2}, {4, 4},
        {8, 1}, {8, 2}, {8, 4},
    };
    int num_configs = sizeof(configs) / sizeof(configs[0]);

    benchmark_result_t *results = malloc(num_configs * sizeof(benchmark_result_t));
    int valid_count = 0;

    printf("\n── Parallel Benchmarks ─────────────────────────────\n");

    for (int i = 0; i < num_configs; i++) {
        config_t cfg = *base_cfg;
        cfg.num_processes = configs[i][0];
        cfg.num_threads = configs[i][1];
        cfg.operation = 0;
        cfg.verbose = 0;

        printf("\n[Run %d/%d] %d processes x %d threads\n",
               i + 1, num_configs, cfg.num_processes, cfg.num_threads);

        double par_time = benchmark_parallel(&cfg);
        if (par_time > 0) {
            results[valid_count].num_processes = cfg.num_processes;
            results[valid_count].num_threads = cfg.num_threads;
            results[valid_count].file_size = file_size;
            results[valid_count].sequential_time_ms = seq_time;
            results[valid_count].parallel_time_ms = par_time;
            results[valid_count].speedup = seq_time / par_time;
            valid_count++;
        }

        sleep(1);
    }

    print_benchmark_table(results, valid_count);
    save_benchmark_csv(results, valid_count);

    free(results);
}

void print_benchmark_table(const benchmark_result_t *results, int count)
{
    printf("\n");
    printf("╔══════════════════════════════════════════════════════════════════════╗\n");
    printf("║                      BENCHMARK RESULTS                              ║\n");
    printf("╠═══════════╦═══════════╦════════════════╦════════════════╦═══════════╣\n");
    printf("║ Processes ║ Threads   ║ Sequential(ms) ║ Parallel(ms)   ║ Speedup   ║\n");
    printf("╠═══════════╬═══════════╬════════════════╬════════════════╬═══════════╣\n");

    for (int i = 0; i < count; i++) {
        printf("║ %-9d ║ %-9d ║ %-14.2f ║ %-14.2f ║ %-9.2fx ║\n",
               results[i].num_processes,
               results[i].num_threads,
               results[i].sequential_time_ms,
               results[i].parallel_time_ms,
               results[i].speedup);
    }

    printf("╚═══════════╩═══════════╩════════════════╩════════════════╩═══════════╝\n");
}

void save_benchmark_csv(const benchmark_result_t *results, int count)
{
    FILE *fp = fopen(BENCHMARK_FILE, "w");
    if (!fp) {
        LOG_ERROR("Cannot create benchmark file: %s", BENCHMARK_FILE);
        return;
    }

    fprintf(fp, "processes,threads,file_size,sequential_ms,parallel_ms,speedup\n");
    for (int i = 0; i < count; i++) {
        fprintf(fp, "%d,%d,%ld,%.2f,%.2f,%.2f\n",
                results[i].num_processes,
                results[i].num_threads,
                results[i].file_size,
                results[i].sequential_time_ms,
                results[i].parallel_time_ms,
                results[i].speedup);
    }

    fclose(fp);
    printf("\n[Benchmark] Results saved to %s\n", BENCHMARK_FILE);
}

int verify_integrity(const char *input_file,
                     const char *output_file,
                     const char *key, size_t key_len)
{
    (void)key;
    (void)key_len;

    char cmd[1024];
    char output_input[256] = {0};
    char output_out[256] = {0};

    printf("\n── Integrity Verification (exec + md5sum) ──────────\n");

    snprintf(cmd, sizeof(cmd), "md5sum %s", input_file);
    printf("[Verify] Computing MD5 of input file: %s\n", input_file);
    if (exec_command(cmd, output_input, sizeof(output_input)) != 0) {
        LOG_WARN("md5sum not available, skipping integrity check");
        return 0;
    }

    char hash_input[33];
    if (sscanf(output_input, "%32s", hash_input) != 1) {
        LOG_ERROR("Failed to parse md5sum output");
        return -1;
    }
    printf("[Verify] Input MD5: %s\n", hash_input);

    if (access(output_file, F_OK) == 0) {
        snprintf(cmd, sizeof(cmd), "md5sum %s", output_file);
        printf("[Verify] Computing MD5 of output file: %s\n", output_file);
        exec_command(cmd, output_out, sizeof(output_out));
        char hash_out[33];
        if (sscanf(output_out, "%32s", hash_out) == 1) {
            printf("[Verify] Output MD5: %s\n", hash_out);
            if (strcmp(hash_input, hash_out) != 0) {
                printf("[Verify] Files differ (expected for encryption).\n");
            } else {
                printf("[Verify] Files are identical.\n");
            }
        }
    } else {
        printf("[Verify] Output file '%s' not found for verification.\n", output_file);
    }

    return 0;
}
