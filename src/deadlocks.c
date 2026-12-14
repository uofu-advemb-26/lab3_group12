#include <stdio.h>
#include "deadlocks.h"
#include "task.h"

static void park_task(void)
{
    /* A task entry must not return, even if resumed by mistake. */
    for (;;) {
        vTaskSuspend(NULL);
    }
}

void lock_pair_task(void *parameters)
{
    lock_pair_args_t *args = parameters;
    if (args == NULL || args->first == NULL || args->second == NULL ||
        args->first_taken == NULL || args->start_second == NULL ||
        args->attempting_second == NULL || args->completed == NULL) {
        park_task();
    }
    if (xSemaphoreTake(args->first, portMAX_DELAY) == pdTRUE) {
        (void)xSemaphoreGive(args->first_taken);
        /* The test opens both gates only after BOTH first locks are held.
         * Waiting while holding a lock is intentional for Activity 4. */
        if (xSemaphoreTake(args->start_second, portMAX_DELAY) == pdTRUE) {
            (void)xSemaphoreGive(args->attempting_second);
            if (xSemaphoreTake(args->second, portMAX_DELAY) == pdTRUE) {
                (void)xSemaphoreGive(args->second);
                (void)xSemaphoreGive(args->first);
                (void)xSemaphoreGive(args->completed);
                park_task();
            }
        }
        (void)xSemaphoreGive(args->first);
    }
    park_task();
}

static void print_even_count(int value)
{
#ifndef THREADS_TEST_BUILD
    printf("Count %d\n", value);
#else
    (void)value; /* Keep the test UART reserved for Unity results. */
#endif
}

BaseType_t orphaned_step(SemaphoreHandle_t lock, int *value, TickType_t timeout)
{
    if (lock == NULL || value == NULL || xSemaphoreTake(lock, timeout) != pdTRUE) {
        return pdFALSE;
    }
    {
        ++*value;
        if ((*value % 2) != 0) {
            /* Deliberate bug: equivalent to continue before give in the lab. */
            return pdTRUE;
        }
        print_even_count(*value);
    }
    return xSemaphoreGive(lock);
}

BaseType_t repaired_step(SemaphoreHandle_t lock, int *value, TickType_t timeout)
{
    if (lock == NULL || value == NULL || xSemaphoreTake(lock, timeout) != pdTRUE) {
        return pdFALSE;
    }
    {
        ++*value;
        if ((*value % 2) == 0) {
            print_even_count(*value);
        }
    }
    /* Every successful take reaches this release, including odd counts. */
    return xSemaphoreGive(lock);
}

static void run_orphan_example(void *parameters, BaseType_t repaired)
{
    orphan_args_t *args = parameters;
    if (args == NULL || args->lock == NULL || args->value == NULL ||
        args->progress == NULL) {
        park_task();
    }
    for (;;) {
        BaseType_t result = repaired
            ? repaired_step(args->lock, args->value, portMAX_DELAY)
            : orphaned_step(args->lock, args->value, portMAX_DELAY);
        if (result == pdTRUE) {
            /* A full progress counter is harmless; it is only instrumentation. */
            (void)xSemaphoreGive(args->progress);
        }
        vTaskDelay(1U); /* Pacing outside the repaired critical section. */
    }
}

void orphaned_task(void *parameters)
{
    run_orphan_example(parameters, pdFALSE);
}

void repaired_task(void *parameters)
{
    run_orphan_example(parameters, pdTRUE);
}
