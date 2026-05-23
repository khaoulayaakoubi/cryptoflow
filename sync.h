/**
 * CryptoFlow - Synchronization Module Header
 * Semaphores, Dining Philosophers, Sleeping Barber
 */

#ifndef SYNC_H
#define SYNC_H

#include "config.h"

int sem_create(key_t key, int n_sems, int initial_value);
int sem_get(key_t key, int n_sems);
void sem_wait(int semid, int sem_num);
void sem_signal(int semid, int sem_num);
void sem_remove(int semid);

#define PHILOSOPHER_SEM_BASE   0

void philosopher_run(int n_philosophers, int semid,
                     int philosopher_id,
                     int think_time, int eat_time);
void dining_philosophers_demo(int n_philosophers);

#define BARBER_SEM_MUTEX      0
#define BARBER_SEM_CUSTOMERS  1
#define BARBER_SEM_BARBER     2

void barber_run(int n_chairs, int n_customers, int semid, int shm_id);
void customer_run(int customer_id, int n_chairs, int semid, int shm_id);
void sleeping_barber_demo(int n_chairs, int n_customers);

#endif /* SYNC_H */
