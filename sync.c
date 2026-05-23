/**
 * CryptoFlow - Synchronization Implementation
 * Semaphores, Dining Philosophers, Sleeping Barber
 */

#include "sync.h"
#include "ipc.h"

/* ═══════════════════════════════════════════════
 * SEMAPHORE WRAPPERS (System V)
 * ═══════════════════════════════════════════════ */

/**
 * Union for semctl (required by some systems)
 */
union semun {
    int val;
    struct semid_ds *buf;
    unsigned short *array;
};

int sem_create(key_t key, int n_sems, int initial_value)
{
    int semid = semget(key, n_sems, IPC_CREAT | IPC_PERMS);
    if (semid == -1) {
        LOG_ERROR("sem_create: semget failed for key=0x%x: %s",
                  key, strerror(errno));
        return -1;
    }

    /* Initialize all semaphores to initial_value */
    union semun arg;
    arg.val = initial_value;
    for (int i = 0; i < n_sems; i++) {
        if (semctl(semid, i, SETVAL, arg) == -1) {
            LOG_ERROR("sem_create: semctl SETVAL failed for sem %d: %s",
                      i, strerror(errno));
            sem_remove(semid);
            return -1;
        }
    }
    return semid;
}

int sem_get(key_t key, int n_sems)
{
    int semid = semget(key, n_sems, 0);
    if (semid == -1) {
        LOG_ERROR("sem_get: semget failed for key=0x%x: %s",
                  key, strerror(errno));
        return -1;
    }
    return semid;
}

void sem_wait(int semid, int sem_num)
{
    struct sembuf op;
    op.sem_num = sem_num;
    op.sem_op  = -1;   /* P operation (decrement) */
    op.sem_flg = 0;
    while (semop(semid, &op, 1) == -1) {
        if (errno != EINTR) {
            LOG_ERROR("sem_wait: semop failed on sem %d: %s",
                      sem_num, strerror(errno));
            exit(EXIT_FAILURE);
        }
        /* Retry if interrupted by signal */
    }
}

void sem_signal(int semid, int sem_num)
{
    struct sembuf op;
    op.sem_num = sem_num;
    op.sem_op  = 1;    /* V operation (increment) */
    op.sem_flg = 0;
    if (semop(semid, &op, 1) == -1) {
        LOG_ERROR("sem_signal: semop failed on sem %d: %s",
                  sem_num, strerror(errno));
    }
}

void sem_remove(int semid)
{
    if (semid >= 0) {
        semctl(semid, 0, IPC_RMID);
    }
}

/* ═══════════════════════════════════════════════
 * DINING PHILOSOPHERS
 *
 * Implementation: Asymmetric solution to avoid deadlock
 * - Odd philosophers pick left fork first
 * - Even philosophers pick right fork first
 * This breaks the circular wait condition.
 *
 * Analogy in CryptoFlow:
 * - Philosophers = Worker processes
 * - Forks = Shared memory segments (limited resources)
 * - Eating = Writing encrypted data to shared memory
 * - Thinking = Processing/encrypting data
 * ═══════════════════════════════════════════════ */

void philosopher_run(int n_philosophers, int semid,
                     int philosopher_id,
                     int think_time, int eat_time)
{
    int left  = philosopher_id;
    int right = (philosopher_id + 1) % n_philosophers;

    printf("[Philosopher %d] Seated at the table. Left fork=%d, Right fork=%d\n",
           philosopher_id, left, right);

    for (int round = 0; round < 3; round++) {
        /* THINKING phase - simulate data processing */
        printf("[Philosopher %d] Round %d: Thinking (processing data)...\n",
               philosopher_id, round + 1);
        sleep(think_time);

        /* PICK UP FORKS (asymmetric to prevent deadlock) */
        if (philosopher_id % 2 == 0) {
            /* Even: pick right fork first, then left */
            sem_wait(semid, right);
            printf("[Philosopher %d] Picked up RIGHT fork %d\n",
                   philosopher_id, right);
            sem_wait(semid, left);
            printf("[Philosopher %d] Picked up LEFT fork %d\n",
                   philosopher_id, left);
        } else {
            /* Odd: pick left fork first, then right */
            sem_wait(semid, left);
            printf("[Philosopher %d] Picked up LEFT fork %d\n",
                   philosopher_id, left);
            sem_wait(semid, right);
            printf("[Philosopher %d] Picked up RIGHT fork %d\n",
                   philosopher_id, right);
        }

        /* EATING phase - simulate writing to shared memory */
        printf("[Philosopher %d] Round %d: Eating (writing to shared memory)...\n",
               philosopher_id, round + 1);
        sleep(eat_time);

        /* PUT DOWN FORKS */
        sem_signal(semid, left);
        sem_signal(semid, right);
        printf("[Philosopher %d] Put down both forks. Done eating.\n",
               philosopher_id);
    }

    printf("[Philosopher %d] Finished all rounds. Leaving the table.\n",
           philosopher_id);
}

void dining_philosophers_demo(int n_philosophers)
{
    printf("\n");
    printf("╔══════════════════════════════════════════════════════════╗\n");
    printf("║         DINING PHILOSOPHERS - Synchronization Demo      ║\n");
    printf("╠══════════════════════════════════════════════════════════╣\n");
    printf("║  Philosophers : %-3d (Worker Processes)                  ║\n", n_philosophers);
    printf("║  Forks        : %-3d (Shared Memory Segments)            ║\n", n_philosophers);
    printf("║  Algorithm    : Asymmetric (deadlock-free)               ║\n");
    printf("╚══════════════════════════════════════════════════════════╝\n");
    printf("\n");
    printf("Analogy:\n");
    printf("  Philosophers = Worker processes competing for resources\n");
    printf("  Forks        = Shared memory segments (limited access)\n");
    printf("  Eating       = Writing encrypted data to shared memory\n");
    printf("  Thinking     = Processing/encrypting data chunks\n\n");

    /* Create semaphores for forks (one per philosopher) */
    key_t sem_key = ftok(".", 'P');
    int semid = sem_create(sem_key, n_philosophers, 1);
    if (semid == -1) {
        LOG_ERROR("Failed to create semaphores for philosophers");
        return;
    }

    /* Fork philosopher processes */
    pid_t *pids = malloc(n_philosophers * sizeof(pid_t));

    for (int i = 0; i < n_philosophers; i++) {
        pids[i] = fork();
        if (pids[i] == 0) {
            /* Child process = philosopher */
            philosopher_run(n_philosophers, semid, i,
                           PHILOSOPHER_THINK_TIME, PHILOSOPHER_EAT_TIME);
            exit(EXIT_SUCCESS);
        } else if (pids[i] < 0) {
            LOG_ERROR("Fork failed for philosopher %d", i);
        }
    }

    /* Parent waits for all philosophers */
    for (int i = 0; i < n_philosophers; i++) {
        waitpid(pids[i], NULL, 0);
    }

    sem_remove(semid);
    free(pids);

    printf("\n[Dining Philosophers] All philosophers finished. No deadlock occurred!\n\n");
}

/* ═══════════════════════════════════════════════
 * SLEEPING BARBER
 *
 * Implementation: Classic solution with 3 semaphores
 * - mutex: protects the waiting count
 * - customers: signals barber that a customer is waiting
 * - barber: signals customer that barber is ready
 *
 * Analogy in CryptoFlow:
 * - Barber   = Coordinator process (dispatches tasks)
 * - Customers = Encryption tasks (chunks to process)
 * - Chairs   = Worker process slots (limited concurrency)
 * - Haircut  = Processing a chunk (encryption task)
 * ═══════════════════════════════════════════════ */

/* Shared memory structure for barber shop state */
typedef struct {
    int waiting_count;
    int total_served;
} barber_shop_state_t;

void barber_run(int n_chairs, int n_customers, int semid, int shm_id)
{
    barber_shop_state_t *shop = (barber_shop_state_t *)shm_attach(shm_id);
    if (shop == NULL) {
        LOG_ERROR("Barber: failed to attach shared memory");
        return;
    }

    printf("[Barber] Opening the shop with %d chairs.\n", n_chairs);
    printf("[Barber] Expecting %d customers today.\n", n_customers);

    for (int i = 0; i < n_customers; i++) {
        printf("[Barber] Waiting for customers (tasks)...\n");

        /* Wait for a customer */
        sem_wait(semid, BARBER_SEM_CUSTOMERS);

        /* Acquire mutex to modify waiting count */
        sem_wait(semid, BARBER_SEM_MUTEX);
        shop->waiting_count--;
        sem_signal(semid, BARBER_SEM_MUTEX);

        /* Signal that barber is ready */
        sem_signal(semid, BARBER_SEM_BARBER);

        /* Perform haircut (process a task) */
        printf("[Barber] Cutting hair (processing task #%d)...\n",
               shop->total_served + 1);
        sleep(BARBER_HAIRCUT_TIME);

        shop->total_served++;
        printf("[Barber] Finished haircut. Total served: %d\n",
               shop->total_served);
    }

    printf("[Barber] Closing the shop. Total customers served: %d\n",
           shop->total_served);
    shm_detach(shop);
}

void customer_run(int customer_id, int n_chairs, int semid, int shm_id)
{
    barber_shop_state_t *shop = (barber_shop_state_t *)shm_attach(shm_id);
    if (shop == NULL) {
        LOG_ERROR("Customer %d: failed to attach shared memory", customer_id);
        return;
    }

    /* Random arrival delay */
    usleep((rand() % 500) * 1000);

    /* Try to enter the shop (retry if full - all tasks must be processed) */
    int seated = 0;
    while (!seated) {
        sem_wait(semid, BARBER_SEM_MUTEX);

        if (shop->waiting_count < n_chairs) {
            shop->waiting_count++;
            printf("[Customer %d] Arrived and sitting down. Waiting: %d/%d\n",
                   customer_id, shop->waiting_count, n_chairs);

            /* Signal barber that a customer is waiting */
            sem_signal(semid, BARBER_SEM_CUSTOMERS);

            /* Release mutex */
            sem_signal(semid, BARBER_SEM_MUTEX);

            /* Wait for barber to be ready */
            sem_wait(semid, BARBER_SEM_BARBER);

            printf("[Customer %d] Getting haircut (task being processed)...\n",
                   customer_id);
            seated = 1;
        } else {
            /* Shop full, wait outside and retry */
            sem_signal(semid, BARBER_SEM_MUTEX);
            printf("[Customer %d] Shop full! Waiting outside...\n",
                   customer_id);
            usleep((rand() % 500 + 200) * 1000);
        }
    }

    shm_detach(shop);
}

void sleeping_barber_demo(int n_chairs, int n_customers)
{
    printf("\n");
    printf("╔══════════════════════════════════════════════════════════╗\n");
    printf("║          SLEEPING BARBER - Synchronization Demo         ║\n");
    printf("╠══════════════════════════════════════════════════════════╣\n");
    printf("║  Chairs    : %-3d (Worker Slots)                         ║\n", n_chairs);
    printf("║  Customers : %-3d (Encryption Tasks)                     ║\n", n_customers);
    printf("║  Barber    : 1   (Coordinator Process)                  ║\n");
    printf("╚══════════════════════════════════════════════════════════╝\n");
    printf("\n");
    printf("Analogy:\n");
    printf("  Barber    = Coordinator process dispatching tasks\n");
    printf("  Customers = Encryption tasks (file chunks)\n");
    printf("  Chairs    = Worker process slots (limited concurrency)\n");
    printf("  Haircut   = Processing an encryption task\n\n");

    /* Clean up any leftover barber IPC resources from a previous interrupted run */
    {
        key_t old_sem_key = ftok(".", 'B');
        int old_semid = semget(old_sem_key, 3, 0);
        if (old_semid >= 0) {
            semctl(old_semid, 0, IPC_RMID);
            printf("[Barber] Cleaned up leftover semaphores from previous run.\n");
        }
        key_t old_shm_key = ftok(".", 'S');
        int old_shmid = shmget(old_shm_key, 0, 0);
        if (old_shmid >= 0) {
            shmctl(old_shmid, IPC_RMID, NULL);
            printf("[Barber] Cleaned up leftover shared memory from previous run.\n");
        }
    }

    /* Create semaphores: mutex=1, customers=0, barber=0 */
    key_t sem_key = ftok(".", 'B');
    int semid = sem_create(sem_key, 3, 0);  /* All start at 0 */
    if (semid == -1) {
        LOG_ERROR("Failed to create barber semaphores");
        return;
    }
    /* Set mutex to 1 */
    union semun arg;
    arg.val = 1;
    semctl(semid, BARBER_SEM_MUTEX, SETVAL, arg);
    arg.val = 0;
    semctl(semid, BARBER_SEM_CUSTOMERS, SETVAL, arg);
    semctl(semid, BARBER_SEM_BARBER, SETVAL, arg);

    /* Create shared memory for shop state */
    key_t shm_key = ftok(".", 'S');
    int shm_id = shm_create(shm_key, sizeof(barber_shop_state_t));
    if (shm_id == -1) {
        LOG_ERROR("Failed to create barber shop shared memory");
        sem_remove(semid);
        return;
    }

    /* Initialize shop state */
    barber_shop_state_t *shop = (barber_shop_state_t *)shm_attach(shm_id);
    shop->waiting_count = 0;
    shop->total_served = 0;
    shm_detach(shop);

    /* Fork the barber process */
    pid_t barber_pid = fork();
    if (barber_pid == 0) {
        barber_run(n_chairs, n_customers, semid, shm_id);
        exit(EXIT_SUCCESS);
    }

    /* Fork customer processes */
    pid_t *customer_pids = malloc(n_customers * sizeof(pid_t));
    srand(time(NULL));

    for (int i = 0; i < n_customers; i++) {
        customer_pids[i] = fork();
        if (customer_pids[i] == 0) {
            customer_run(i + 1, n_chairs, semid, shm_id);
            exit(EXIT_SUCCESS);
        }
        /* Small delay between customer arrivals */
        usleep((rand() % 300) * 1000);
    }

    /* Wait for all customers */
    for (int i = 0; i < n_customers; i++) {
        waitpid(customer_pids[i], NULL, 0);
    }

    /* Wait for barber */
    waitpid(barber_pid, NULL, 0);

    /* Cleanup */
    sem_remove(semid);
    shm_remove(shm_id);
    free(customer_pids);

    printf("\n[Sleeping Barber] All customers served. Demo complete!\n\n");
}
