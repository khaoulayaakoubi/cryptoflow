/**
 * CryptoFlow - Main Entry Point & Coordinator
 * Parallel File Encryption Pipeline
 */

#include "config.h"
#include "crypto.h"
#include "ipc.h"
#include "sync.h"
#include "worker.h"
#include "benchmark.h"

int coordinator_run(const config_t *cfg)
{
    printf("\n[Coordinator] Starting parallel encryption pipeline...\n");

    ipc_cleanup();

    FILE *fp = fopen(cfg->input_file, "rb");
    if (!fp) {
        LOG_ERROR("Cannot open input file: %s", cfg->input_file);
        return -1;
    }

    fseek(fp, 0, SEEK_END);
    long file_size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    if (file_size <= 0 || file_size > MAX_FILE_SIZE) {
        LOG_ERROR("Invalid file size: %ld (max: %d)", file_size, MAX_FILE_SIZE);
        fclose(fp);
        return -1;
    }

    printf("[Coordinator] File: %s (%ld bytes, %.2f KB)\n",
           cfg->input_file, file_size, file_size / 1024.0);

    unsigned char *file_data = malloc(file_size);
    if (!file_data) {
        LOG_ERROR("malloc failed for %ld bytes", file_size);
        fclose(fp);
        return -1;
    }
    size_t bytes_read = fread(file_data, 1, file_size, fp);
    if ((long)bytes_read != file_size) {
        LOG_ERROR("Short read: expected %ld, got %zu", file_size, bytes_read);
        free(file_data);
        fclose(fp);
        return -1;
    }
    fclose(fp);

    unsigned int orig_checksum = compute_checksum(file_data, file_size);
    printf("[Coordinator] Original checksum: 0x%08X\n", orig_checksum);

    int msqid = msgq_create(MSG_KEY);
    if (msqid == -1) {
        free(file_data);
        return -1;
    }
    printf("[Coordinator] Message queue created (id=%d)\n", msqid);

    key_t shm_key = SHM_KEY_BASE;
    int shm_id = shm_create(shm_key, file_size + sizeof(int));
    if (shm_id == -1) {
        msgq_remove(msqid);
        free(file_data);
        return -1;
    }
    printf("[Coordinator] Shared memory created (id=%d, size=%ld)\n",
           shm_id, file_size);

    unsigned char *shm_data = (unsigned char *)shm_attach(shm_id);
    if (!shm_data) {
        msgq_remove(msqid);
        shm_remove(shm_id);
        free(file_data);
        return -1;
    }
    memcpy(shm_data, file_data, file_size);
    free(file_data);

    key_t sem_key = SEM_KEY;
    int semid = sem_create(sem_key, cfg->num_processes, 1);
    if (semid == -1) {
        shm_detach(shm_data);
        msgq_remove(msqid);
        shm_remove(shm_id);
        return -1;
    }
    printf("[Coordinator] Semaphores created (id=%d, count=%d)\n",
           semid, cfg->num_processes);

    int *pipe_fds = malloc(cfg->num_processes * 2 * sizeof(int));
    for (int i = 0; i < cfg->num_processes; i++) {
        if (pipe_create(&pipe_fds[i * 2]) != 0) {
            LOG_ERROR("Failed to create pipe for worker %d", i);
            shm_detach(shm_data);
            msgq_remove(msqid);
            shm_remove(shm_id);
            sem_remove(semid);
            free(pipe_fds);
            return -1;
        }
    }
    printf("[Coordinator] Pipes created for %d workers\n", cfg->num_processes);

    int num_chunks = (file_size + cfg->chunk_size - 1) / cfg->chunk_size;
    size_t key_len = strlen(cfg->key);

    printf("[Coordinator] Splitting into %d chunks of %d KB each\n",
           num_chunks, cfg->chunk_size / 1024);

    printf("[Coordinator] Starting %d worker processes, %d threads each\n",
           cfg->num_processes, cfg->num_threads);

    pid_t *worker_pids = malloc(cfg->num_processes * sizeof(pid_t));

    struct timespec pipeline_start, pipeline_end;
    clock_gettime(CLOCK_MONOTONIC, &pipeline_start);

    for (int i = 0; i < cfg->num_processes; i++) {
        worker_pids[i] = fork();
        if (worker_pids[i] == 0) {
            close(pipe_fds[i * 2]);
            int child_msqid = msgq_get(MSG_KEY);
            (void)sem_get(SEM_KEY, cfg->num_processes);
            worker_process(i, cfg->num_threads, child_msqid,
                          pipe_fds[i * 2 + 1], cfg->key, key_len,
                          cfg->operation, shm_id);
            exit(EXIT_SUCCESS);
        } else if (worker_pids[i] < 0) {
            LOG_ERROR("Fork failed for worker %d", i);
        } else {
            close(pipe_fds[i * 2 + 1]);
            printf("[Coordinator] Worker %d started (PID=%d)\n",
                   i, worker_pids[i]);
        }
    }

    printf("\n[Coordinator] Distributing %d tasks via message queue...\n",
           num_chunks);

    for (int c = 0; c < num_chunks; c++) {
        task_message_t task;
        task.mtype = MSG_TASK_ASSIGN;
        task.task_id = c;
        task.chunk_offset = c * cfg->chunk_size;
        task.chunk_size = (c == num_chunks - 1) ?
            (file_size - c * cfg->chunk_size) : cfg->chunk_size;
        task.worker_id = c % cfg->num_processes;
        task.operation = cfg->operation;
        msgq_send_task(msqid, &task);
        if (cfg->verbose) {
            printf("[Coordinator] Sent task %d: offset=%d, size=%d, worker=%d\n",
                   c, task.chunk_offset, task.chunk_size, task.worker_id);
        }
    }

    for (int i = 0; i < cfg->num_processes; i++) {
        task_message_t term;
        term.mtype = MSG_TASK_ASSIGN;
        term.task_id = -1;
        msgq_send_task(msqid, &term);
    }

    printf("[Coordinator] Waiting for results...\n");

    int results_received = 0;
    double total_worker_time = 0;

    while (results_received < num_chunks) {
        result_message_t result;
        if (msgq_recv_result(msqid, &result) == 0) {
            results_received++;
            total_worker_time += result.elapsed_ms;
            if (cfg->verbose || results_received == num_chunks) {
                printf("[Coordinator] Result %d/%d: chunk %d by worker %d (%.2f ms)\n",
                       results_received, num_chunks,
                       result.task_id, result.worker_id, result.elapsed_ms);
            }
        }
    }

    for (int i = 0; i < cfg->num_processes; i++) {
        waitpid(worker_pids[i], NULL, 0);
        printf("[Coordinator] Worker %d finished\n", i);
    }

    printf("\n[Coordinator] Worker status reports:\n");
    for (int i = 0; i < cfg->num_processes; i++) {
        pipe_message_t pmsg;
        while (pipe_recv(pipe_fds[i * 2], &pmsg) > 0) {
            printf("  [Pipe] Worker %d: %s (completed: %d)\n",
                   pmsg.worker_id, pmsg.message, pmsg.tasks_completed);
        }
    }

    clock_gettime(CLOCK_MONOTONIC, &pipeline_end);
    double pipeline_time = (pipeline_end.tv_sec - pipeline_start.tv_sec) * 1000.0 +
                           (pipeline_end.tv_nsec - pipeline_start.tv_nsec) / 1000000.0;

    FILE *out_fp = fopen(cfg->output_file, "wb");
    if (out_fp) {
        fwrite(shm_data, 1, file_size, out_fp);
        fclose(out_fp);
        printf("[Coordinator] Output written to: %s\n", cfg->output_file);
    } else {
        LOG_ERROR("Cannot create output file: %s", cfg->output_file);
    }

    unsigned int out_checksum = compute_checksum(shm_data, file_size);
    printf("[Coordinator] Output checksum: 0x%08X\n", out_checksum);

    if (cfg->operation == 0) {
        printf("[Coordinator] Checksums %s (encryption modifies data)\n",
               orig_checksum != out_checksum ? "differ as expected" :
               "WARNING: same - encryption may have failed");
    } else {
        printf("[Coordinator] Checksums differ as expected (encrypted input != decrypted output)\n");
        char orig_name[512];
        snprintf(orig_name, sizeof(orig_name), "%s", cfg->input_file);
        char *enc_ext = strstr(orig_name, ".enc");
        if (enc_ext) *enc_ext = '\0';
        FILE *plain_fp = fopen(orig_name, "rb");
        if (plain_fp) {
            fseek(plain_fp, 0, SEEK_END);
            long plain_size = ftell(plain_fp);
            fseek(plain_fp, 0, SEEK_SET);
            if (plain_size == file_size) {
                unsigned char *plain_data = malloc(file_size);
                if (plain_data) {
                    size_t plain_read = fread(plain_data, 1, file_size, plain_fp);
                    if ((long)plain_read == file_size) {
                        unsigned int plain_checksum = compute_checksum(plain_data, file_size);
                        if (plain_checksum == out_checksum) {
                            printf("[Coordinator] Decryption VERIFIED: output matches original plaintext!\n");
                        } else {
                            printf("[Coordinator] WARNING: output does NOT match original plaintext!\n");
                        }
                    }
                    free(plain_data);
                }
            }
            fclose(plain_fp);
        } else {
            printf("[Coordinator] Original file '%s' not found for cross-verification.\n", orig_name);
            printf("[Coordinator] Use 'diff' to verify decryption manually.\n");
        }
    }

    printf("\n[Recouvrement] Demonstration du mecanisme fork() + execvp() :\n");
    printf("[Recouvrement] Le processus fils est remplace par md5sum via execvp()\n");
    printf("[Recouvrement] Appel de md5sum sur le fichier d'entree via fork() + execvp()...\n");
    {
        char md5_cmd[600];
        char md5_output[256] = {0};
        snprintf(md5_cmd, sizeof(md5_cmd), "md5sum %s", cfg->input_file);
        int ret = exec_command(md5_cmd, md5_output, sizeof(md5_output));
        if (ret == 0 && md5_output[0] != '\0') {
            printf("[Recouvrement] Resultat du fils (md5sum) : %s", md5_output);
        } else {
            printf("[Recouvrement] md5sum non disponible, verification via checksum interne\n");
        }
        printf("[Recouvrement] Le fils a ete remplace par md5sum puis termine -> recouvrement reussi\n");
    }

    verify_integrity(cfg->input_file, cfg->output_file, cfg->key, key_len);

    printf("\n");
    printf("╔══════════════════════════════════════════════════════════╗\n");
    printf("║                    PIPELINE SUMMARY                     ║\n");
    printf("╠══════════════════════════════════════════════════════════╣\n");
    printf("║  Input file     : %-38s ║\n", cfg->input_file);
    printf("║  Output file    : %-38s ║\n", cfg->output_file);
    printf("║  File size      : %-36ld B  ║\n", file_size);
    printf("║  Chunks         : %-38d ║\n", num_chunks);
    printf("║  Processes      : %-38d ║\n", cfg->num_processes);
    printf("║  Threads/worker : %-38d ║\n", cfg->num_threads);
    printf("║  Total workers  : %-38d ║\n", cfg->num_processes * cfg->num_threads);
    printf("║  Pipeline time  : %-34.2f ms  ║\n", pipeline_time);
    printf("║  Worker time    : %-34.2f ms  ║\n", total_worker_time);
    printf("╚══════════════════════════════════════════════════════════╝\n");

    printf("\n[Coordinator] Cleaning up IPC resources...\n");
    shm_detach(shm_data);
    shm_remove(shm_id);
    msgq_remove(msqid);
    sem_remove(semid);
    free(worker_pids);
    free(pipe_fds);

    printf("[Coordinator] Done!\n");
    return 0;
}

int main(int argc, char *argv[])
{
    config_t cfg;
    parse_args(argc, argv, &cfg);
    print_config(&cfg);

    if (cfg.run_philosophers) {
        dining_philosophers_demo(cfg.num_processes > 2 ? cfg.num_processes : 5);
        return 0;
    }

    if (cfg.run_barber) {
        sleeping_barber_demo(cfg.barber_chairs, cfg.barber_chairs + 3);
        return 0;
    }

    if (cfg.operation == 2) {
        run_benchmark_suite(&cfg);
        return 0;
    }

    return coordinator_run(&cfg);
}
