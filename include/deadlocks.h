#ifndef DEADLOCKS_H
#define DEADLOCKS_H

#include "FreeRTOS.h"
#include "semphr.h"

/* All handles and this struct must outlive the task. Each task has its own
 * first_taken/start_second/attempting_second/completed signals. */
typedef struct {
    SemaphoreHandle_t first;
    SemaphoreHandle_t second;
    SemaphoreHandle_t first_taken;
    SemaphoreHandle_t start_second;
    SemaphoreHandle_t attempting_second;
    SemaphoreHandle_t completed;
} lock_pair_args_t;

/* Activity 4: start two with reversed first/second handles. */
void lock_pair_task(void *parameters);

/* Activity 5: the broken step intentionally leaks the lock on odd counts.
 * A completed step returns pdTRUE, even if it intentionally retains the lock.
 * Invalid arguments/acquisition timeout return pdFALSE without side effects.
 * Use the broken version only in the controlled demonstration/tests. */
BaseType_t orphaned_step(SemaphoreHandle_t lock, int *value, TickType_t timeout);
BaseType_t repaired_step(SemaphoreHandle_t lock, int *value, TickType_t timeout);

typedef struct {
    SemaphoreHandle_t lock;
    int *value;
    SemaphoreHandle_t progress; /* One signal per completed step. */
} orphan_args_t;

void orphaned_task(void *parameters);
void repaired_task(void *parameters);

#endif
