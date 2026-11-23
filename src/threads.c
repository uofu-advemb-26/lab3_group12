#include <stdio.h>

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"
#include "threads.h"

#ifndef THREADS_TEST_BUILD
#include "pico/cyw43_arch.h"
#include "pico/stdlib.h"
#endif

#define MAIN_TASK_PRIORITY      ( tskIDLE_PRIORITY + 1UL )
#define MAIN_TASK_STACK_SIZE configMINIMAL_STACK_SIZE

#define SIDE_TASK_PRIORITY      ( tskIDLE_PRIORITY + 1UL )
#define SIDE_TASK_STACK_SIZE configMINIMAL_STACK_SIZE

SemaphoreHandle_t semaphore;
int counter = 0;

bool init(void)
{
    if (semaphore != NULL) {
        return false;
    }
    counter = 0;
    semaphore = xSemaphoreCreateCounting(1U, 1U);
    return semaphore != NULL;
}

void threads_deinit(void)
{
    if (semaphore != NULL) {
        vSemaphoreDelete(semaphore);
        semaphore = NULL;
    }
}

BaseType_t thread_step(const char *thread_name, TickType_t timeout_ticks)
{
    if ((semaphore == NULL) || (thread_name == NULL)) {
        return pdFALSE;
    }

    if (xSemaphoreTake(semaphore, timeout_ticks) != pdTRUE) {
        return pdFALSE;
    }
    {
        counter++;
#ifndef THREADS_TEST_BUILD
        printf("hello world from %s! Count %d\n", thread_name, counter);
#endif
    }

    return xSemaphoreGive(semaphore);
}

#ifndef THREADS_TEST_BUILD 
static void side_thread(void *params)
{
    (void)params;

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(100U));
        (void)thread_step("thread", portMAX_DELAY);
    }
}

static void main_thread(void *params)
{
    (void)params;
    bool led_on = false;

    for (;;) {
        cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, led_on);
        vTaskDelay(pdMS_TO_TICKS(100U));
        (void)thread_step("main", portMAX_DELAY);
        led_on = !led_on;
    }
}

int main(void)
{
    TaskHandle_t main_task_handle = NULL;
    TaskHandle_t side_task_handle = NULL;

    stdio_init_all();
    hard_assert(cyw43_arch_init() == PICO_OK);
    hard_assert(init());

    hard_assert(xTaskCreate(main_thread,
                            "MainThread",
                            MAIN_TASK_STACK_SIZE,
                            NULL,
                            MAIN_TASK_PRIORITY,
                            &main_task_handle) == pdPASS);

    hard_assert(xTaskCreate(side_thread,
                            "SideThread",
                            SIDE_TASK_STACK_SIZE,
                            NULL,
                            SIDE_TASK_PRIORITY,
                            &side_task_handle) == pdPASS);

    vTaskStartScheduler();

    panic("FreeRTOS EXPLODED");
}
#endif
