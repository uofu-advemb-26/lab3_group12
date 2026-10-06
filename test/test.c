#include <stdio.h>

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"
#include "pico/stdlib.h"
#include "threads.h"
#include "unity.h"

#define TEST_TASK_PRIORITY (tskIDLE_PRIORITY + 2U)
#define TEST_TASK_STACK_SIZE (configMINIMAL_STACK_SIZE * 4U)

void setUp(void)
{
    TEST_ASSERT_TRUE_MESSAGE(init(),
                             "Failed to create the counting semaphore");
}

void tearDown(void)
{
    if (semaphore != NULL) {
        vSemaphoreDelete(semaphore);
        semaphore = NULL;
    }
}


static void test_step_increments_counter_and_releases_lock(void)
{
    TEST_ASSERT_EQUAL_INT(0, counter);

    TEST_ASSERT_EQUAL(1, thread_step("test", 0U));

    printf("counter is %d\n", counter);
    TEST_ASSERT_EQUAL_INT(1, counter);
    printf("semaphore count is %d\n", uxSemaphoreGetCount(semaphore));
    TEST_ASSERT_EQUAL_UINT32(1U, uxSemaphoreGetCount(semaphore));
}

static void test_two_steps_have_the_expected_side_effect(void)
{
    TEST_ASSERT_EQUAL(1, thread_step("first", 0U));
    TEST_ASSERT_EQUAL(1, thread_step("second", 0U));

    TEST_ASSERT_EQUAL_INT(2, counter);
    TEST_ASSERT_EQUAL_UINT32(1U, uxSemaphoreGetCount(semaphore));
}

static void test_step_times_out_without_changing_shared_state(void)
{
    // hold resource
    TEST_ASSERT_EQUAL(1, xSemaphoreTake(semaphore, 0U));
    TEST_ASSERT_EQUAL_UINT32(0U, uxSemaphoreGetCount(semaphore));

    TEST_ASSERT_EQUAL(0,
                      thread_step("main", pdMS_TO_TICKS(5U)));

    TEST_ASSERT_EQUAL_INT(0, counter);
    TEST_ASSERT_EQUAL_UINT32(0U, uxSemaphoreGetCount(semaphore));

    // forced to release
    TEST_ASSERT_EQUAL(1, xSemaphoreGive(semaphore));
    TEST_ASSERT_EQUAL_UINT32(1U, uxSemaphoreGetCount(semaphore));

}

static void test_invalid_arguments_do_not_change_state(void)
{
    TEST_ASSERT_EQUAL(0, thread_step(NULL, 0U));
    TEST_ASSERT_EQUAL_INT(0, counter);
    TEST_ASSERT_EQUAL_UINT32(1U, uxSemaphoreGetCount(semaphore));
}

static void test_runner_task(void *params)
{
    (void)params;

    UNITY_BEGIN();
    RUN_TEST(test_step_increments_counter_and_releases_lock);
    RUN_TEST(test_two_steps_have_the_expected_side_effect);
    RUN_TEST(test_step_times_out_without_changing_shared_state);
    RUN_TEST(test_invalid_arguments_do_not_change_state);
    (void)UNITY_END();

    fflush(stdout);
    vTaskSuspend(NULL);
}

int main(void)
{
    stdio_init_all();

    sleep_ms(2000U); // Unity needs some time for the serial and to hook into, esp for CI/CD
    hard_assert(xTaskCreate(test_runner_task,
                            "UnityTests",
                            TEST_TASK_STACK_SIZE,
                            NULL,
                            TEST_TASK_PRIORITY,
                            NULL) == pdPASS);

    vTaskStartScheduler();
    panic("FreeRTOS exploded");
}
