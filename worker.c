/**
 * CryptoFlow - Worker Implementation
 * Worker process and thread logic with exec() overlay
 */

#include "worker.h"
#include "crypto.h"
#include "ipc.h"

void *worker_thread(void *arg)
{
    thread_arg_t *targ = (thread_arg_t *)arg;
    struct timespec start, end;

    clock_gettime(CLOCK_MONOTONIC, &start);

    printf("  [Worker %d | Thread %d] Processing chunk %d, "
           "offset=%zu, len=%zu bytes\n",
           targ->worker_id, targ->thread_id, targ->chunk_id,
           targ->data_offset, targ->data_len);

    if (targ->operation == 0) {
        encrypt_chunk(targ->data + targ->data_offset, targ->data_len,
                      targ->key, targ->key_len,
                      targ->chunk_id, targ->data_offset);
    } else {
        decrypt_chunk(targ->data + targ->data_offset, targ->data_len,
                      targ->key, targ->key_len,
                      targ->chunk_id, targ->data_offset);
    }

    clock_gettime(CLOCK_MONOTONIC, &end);
    *(targ->thread_time) = (end.tv_sec - start.tv_sec) * 1000.0 +
                            (end.tv_nsec - start.tv_nsec) / 1000000.0;

    printf("  [Worker %d | Thread %d] Chunk %d done in %.2f ms\n",
           targ->worker_id, targ->thread_id, targ->chunk_id,
           *(targ->thread_time));

    return NULL;
}

void worker_process(int worker_id, int num_threads,
                    int msqid, int pipe_fd,
                    const char *key, size_t key_len,
                    int operation, int shm_id)
{
    printf("[Worker %d] Started with %d threads\n", worker_id, num_threads);

    unsigned char *shm_data = (unsigned char *)shm_attach(shm_id);
    if (!shm_data) {
        LOG_ERROR("Worker %d: failed to attach shared memory", worker_id);
        return;
    }

    int tasks_completed = 0;

    pipe_message_t pmsg;
    pmsg.worker_id = worker_id;
    pmsg.status = 1;
    pmsg.tasks_completed = 0;
    snprintf(pmsg.message, sizeof(pmsg.message), "Worker %d ready", worker_id);
    pipe_send(pipe_fd, &pmsg);

    while (1) {
        task_message_t task;
        if (msgq_recv_task(msqid, &task, MSG_TASK_ASSIGN) != 0) {
            break;
        }

        if (task.task_id == -1) {
            printf("[Worker %d] Received termination signal\n", worker_id);
            break;
        }

        printf("[Worker %d] Received task: chunk %d, offset %d, size %d bytes\n",
               worker_id, task.task_id, task.chunk_offset, task.chunk_size);

        unsigned char *chunk_data = shm_data + task.chunk_offset;

        pthread_t *threads = malloc(num_threads * sizeof(pthread_t));
        thread_arg_t *targs = malloc(num_threads * sizeof(thread_arg_t));
        double *thread_times = malloc(num_threads * sizeof(double));

        size_t sub_chunk_size = task.chunk_size / num_threads;
        size_t remainder = task.chunk_size % num_threads;

        struct timespec task_start, task_end;
        clock_gettime(CLOCK_MONOTONIC, &task_start);

        for (int t = 0; t < num_threads; t++) {
            targs[t].thread_id = t;
            targs[t].worker_id = worker_id;
            targs[t].chunk_id = task.task_id;
            targs[t].data = chunk_data;
            targs[t].data_offset = t * sub_chunk_size;
            targs[t].data_len = sub_chunk_size;
            targs[t].key = key;
            targs[t].key_len = key_len;
            targs[t].operation = operation;
            targs[t].thread_time = &thread_times[t];

            if (t == num_threads - 1) {
                targs[t].data_len += remainder;
            }

            pthread_create(&threads[t], NULL, worker_thread, &targs[t]);
        }

        for (int t = 0; t < num_threads; t++) {
            pthread_join(threads[t], NULL);
        }

        clock_gettime(CLOCK_MONOTONIC, &task_end);
        double task_time = (task_end.tv_sec - task_start.tv_sec) * 1000.0 +
                           (task_end.tv_nsec - task_start.tv_nsec) / 1000000.0;

        tasks_completed++;

        result_message_t result;
        result.mtype = MSG_TASK_RESULT;
        result.task_id = task.task_id;
        result.worker_id = worker_id;
        result.status = 0;
        result.elapsed_ms = task_time;
        msgq_send_result(msqid, &result);

        pmsg.worker_id = worker_id;
        pmsg.status = 1;
        pmsg.tasks_completed = tasks_completed;
        snprintf(pmsg.message, sizeof(pmsg.message),
                 "Completed chunk %d in %.2f ms", task.task_id, task_time);
        pipe_send(pipe_fd, &pmsg);

        free(threads);
        free(targs);
        free(thread_times);
    }

    pmsg.worker_id = worker_id;
    pmsg.status = 2;
    pmsg.tasks_completed = tasks_completed;
    snprintf(pmsg.message, sizeof(pmsg.message),
             "Worker %d finished: %d tasks completed", worker_id, tasks_completed);
    pipe_send(pipe_fd, &pmsg);

    shm_detach(shm_data);
    printf("[Worker %d] Exiting. Completed %d tasks.\n", worker_id, tasks_completed);
}

int exec_command(const char *command, char *output, size_t out_len)
{
    int pipe_fd[2];
    if (pipe_create(pipe_fd) != 0) {
        return -1;
    }

    pid_t pid = fork();
    if (pid == -1) {
        LOG_ERROR("exec_command: fork failed");
        close(pipe_fd[0]);
        close(pipe_fd[1]);
        return -1;
    }

    if (pid == 0) {
        close(pipe_fd[0]);
        dup2(pipe_fd[1], STDOUT_FILENO);
        close(pipe_fd[1]);

        char cmd_copy[512];
        snprintf(cmd_copy, sizeof(cmd_copy), "%s", command);

        char *argv[64];
        int argc_e = 0;
        char *token = strtok(cmd_copy, " ");
        while (token != NULL && argc_e < 63) {
            argv[argc_e++] = token;
            token = strtok(NULL, " ");
        }
        argv[argc_e] = NULL;

        execvp(argv[0], argv);
        _exit(EXIT_FAILURE);
    }

    close(pipe_fd[1]);

    if (output && out_len > 0) {
        ssize_t n = read(pipe_fd[0], output, out_len - 1);
        if (n > 0) {
            output[n] = '\0';
        } else {
            output[0] = '\0';
        }
    }
    close(pipe_fd[0]);

    int status;
    waitpid(pid, &status, 0);

    return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 0 : -1;
}
