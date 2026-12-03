#ifndef THREADS_H
#define THREADS_H

#include <stdbool.h>

#include "FreeRTOS.h"
#include "semphr.h"

extern SemaphoreHandle_t semaphore;
extern int counter;

bool init(void);
void threads_deinit(void);

/*
 * Returns pdTRUE after acquiring the semaphore, incrementing/printing the
 * counter and releasing the semaphore false otherwise.
 */
BaseType_t thread_step(const char *thread_name, TickType_t timeout_ticks);

#endif
