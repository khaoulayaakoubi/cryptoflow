/**
 * CryptoFlow - IPC Module Header
 * Inter-Process Communication: Pipes, Shared Memory, Message Queues
 */

#ifndef IPC_H
#define IPC_H

#include "config.h"

/* ──────────────────────────────────────────────
 * SHARED MEMORY
 * ────────────────────────────────────────────── */

/**
 * Create a shared memory segment
 * @return shmid on success, -1 on error
 */
int shm_create(key_t key, size_t size);

/**
 * Attach to a shared memory segment
 * @return pointer to segment, NULL on error
 */
void *shm_attach(int shmid);

/**
 * Detach from a shared memory segment
 */
void shm_detach(void *ptr);

/**
 * Remove a shared memory segment
 */
void shm_remove(int shmid);

/* ──────────────────────────────────────────────
 * MESSAGE QUEUES
 * ────────────────────────────────────────────── */

/**
 * Create a message queue
 * @return msqid on success, -1 on error
 */
int msgq_create(key_t key);

/**
 * Get existing message queue
 * @return msqid on success, -1 on error
 */
int msgq_get(key_t key);

/**
 * Send a task message
 * @return 0 on success, -1 on error
 */
int msgq_send_task(int msqid, const task_message_t *msg);

/**
 * Receive a task message
 * @return 0 on success, -1 on error
 */
int msgq_recv_task(int msqid, task_message_t *msg, long mtype);

/**
 * Send a result message
 * @return 0 on success, -1 on error
 */
int msgq_send_result(int msqid, const result_message_t *msg);

/**
 * Receive a result message
 * @return 0 on success, -1 on error
 */
int msgq_recv_result(int msqid, result_message_t *msg);

/**
 * Remove a message queue
 */
void msgq_remove(int msqid);

/* ──────────────────────────────────────────────
 * PIPES
 * ────────────────────────────────────────────── */

/**
 * Create a pipe and set non-blocking if needed
 * @return 0 on success, -1 on error
 */
int pipe_create(int fd[2]);

/**
 * Write a pipe message
 * @return bytes written, -1 on error
 */
int pipe_send(int fd, const pipe_message_t *msg);

/**
 * Read a pipe message
 * @return bytes read, -1 on error
 */
int pipe_recv(int fd, pipe_message_t *msg);

/* ──────────────────────────────────────────────
 * CLEANUP
 * ────────────────────────────────────────────── */

/**
 * Cleanup all IPC resources created by this process
 */
void ipc_cleanup(void);

#endif /* IPC_H */
