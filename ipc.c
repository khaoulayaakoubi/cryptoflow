/**
 * CryptoFlow - IPC Implementation
 * Inter-Process Communication: Pipes, Shared Memory, Message Queues
 */

#include "ipc.h"

/* ═══════════════════════════════════════════════
 * SHARED MEMORY
 * ═══════════════════════════════════════════════ */

int shm_create(key_t key, size_t size)
{
    int shmid = shmget(key, size, IPC_CREAT | IPC_PERMS);
    if (shmid == -1) {
        LOG_ERROR("shm_create: shmget failed for key=0x%x size=%zu: %s",
                  key, size, strerror(errno));
        return -1;
    }
    return shmid;
}

void *shm_attach(int shmid)
{
    void *ptr = shmat(shmid, NULL, 0);
    if (ptr == (void *)-1) {
        LOG_ERROR("shm_attach: shmat failed for shmid=%d: %s",
                  shmid, strerror(errno));
        return NULL;
    }
    return ptr;
}

void shm_detach(void *ptr)
{
    if (ptr != NULL && ptr != (void *)-1) {
        shmdt(ptr);
    }
}

void shm_remove(int shmid)
{
    if (shmid >= 0) {
        shmctl(shmid, IPC_RMID, NULL);
    }
}

/* ═══════════════════════════════════════════════
 * MESSAGE QUEUES
 * ═══════════════════════════════════════════════ */

int msgq_create(key_t key)
{
    int msqid = msgget(key, IPC_CREAT | IPC_PERMS);
    if (msqid == -1) {
        LOG_ERROR("msgq_create: msgget failed for key=0x%x: %s",
                  key, strerror(errno));
        return -1;
    }
    return msqid;
}

int msgq_get(key_t key)
{
    int msqid = msgget(key, IPC_PERMS);
    if (msqid == -1) {
        LOG_ERROR("msgq_get: msgget failed for key=0x%x: %s",
                  key, strerror(errno));
        return -1;
    }
    return msqid;
}

int msgq_send_task(int msqid, const task_message_t *msg)
{
    if (msgsnd(msqid, msg, sizeof(task_message_t) - sizeof(long), 0) == -1) {
        LOG_ERROR("msgq_send_task: msgsnd failed: %s", strerror(errno));
        return -1;
    }
    return 0;
}

int msgq_recv_task(int msqid, task_message_t *msg, long mtype)
{
    ssize_t n = msgrcv(msqid, msg, sizeof(task_message_t) - sizeof(long),
                       mtype, 0);
    if (n == -1) {
        LOG_ERROR("msgq_recv_task: msgrcv failed: %s", strerror(errno));
        return -1;
    }
    return 0;
}

int msgq_send_result(int msqid, const result_message_t *msg)
{
    if (msgsnd(msqid, msg, sizeof(result_message_t) - sizeof(long), 0) == -1) {
        LOG_ERROR("msgq_send_result: msgsnd failed: %s", strerror(errno));
        return -1;
    }
    return 0;
}

int msgq_recv_result(int msqid, result_message_t *msg)
{
    ssize_t n = msgrcv(msqid, msg, sizeof(result_message_t) - sizeof(long),
                       MSG_TASK_RESULT, 0);
    if (n == -1) {
        LOG_ERROR("msgq_recv_result: msgrcv failed: %s", strerror(errno));
        return -1;
    }
    return 0;
}

void msgq_remove(int msqid)
{
    if (msqid >= 0) {
        msgctl(msqid, IPC_RMID, NULL);
    }
}

/* ═══════════════════════════════════════════════
 * PIPES
 * ═══════════════════════════════════════════════ */

int pipe_create(int fd[2])
{
    if (pipe(fd) == -1) {
        LOG_ERROR("pipe_create: pipe() failed: %s", strerror(errno));
        return -1;
    }
    return 0;
}

int pipe_send(int fd, const pipe_message_t *msg)
{
    ssize_t n = write(fd, msg, sizeof(pipe_message_t));
    if (n != sizeof(pipe_message_t)) {
        LOG_ERROR("pipe_send: write failed: %s", strerror(errno));
        return -1;
    }
    return (int)n;
}

int pipe_recv(int fd, pipe_message_t *msg)
{
    ssize_t n = read(fd, msg, sizeof(pipe_message_t));
    if (n <= 0) {
        if (n == 0) return 0;  /* EOF */
        LOG_ERROR("pipe_recv: read failed: %s", strerror(errno));
        return -1;
    }
    return (int)n;
}

/* ═══════════════════════════════════════════════
 * CLEANUP
 * ═══════════════════════════════════════════════ */

void ipc_cleanup(void)
{
    /* Try to remove any stale IPC resources */
    int msqid = msgget(MSG_KEY, 0);
    if (msqid >= 0) msgq_remove(msqid);

    int semid = semget(SEM_KEY, 0, 0);
    if (semid >= 0) semctl(semid, 0, IPC_RMID);

    /* Shared memory segments are removed individually by their creators */
}
