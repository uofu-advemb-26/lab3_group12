#include <stdio.h>
#include <string.h>
#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"
#include "pico/stdlib.h"
#include "hardware/regs/timer.h"
#include "hardware/structs/timer.h"
#include "threads.h"
#include "deadlocks.h"
#include "unity.h"

#define TEST_TASK_PRIORITY (tskIDLE_PRIORITY + 2U)
#define WORKER_PRIORITY (TEST_TASK_PRIORITY + 1U)
#define TEST_STACK (configMINIMAL_STACK_SIZE * 4U)
#define WORKER_STACK (configMINIMAL_STACK_SIZE * 2U)
#define WAIT_TICKS pdMS_TO_TICKS(500U)
#define OBSERVE_TICKS pdMS_TO_TICKS(10U)
#ifndef TEST_STARTUP_MS
#define TEST_STARTUP_MS 3000U
#endif

/* Static lifetime matters: Unity can longjmp out of a failed test while its
 * worker still uses these arguments. tearDown deletes the workers first. */
static TaskHandle_t workers[2];
static SemaphoreHandle_t owned[12];
static unsigned owned_count;
static lock_pair_args_t pair_args[2];
static orphan_args_t orphan_args;
static int orphan_count;

static SemaphoreHandle_t make_semaphore(UBaseType_t maximum, UBaseType_t initial)
{
    TEST_ASSERT_TRUE(owned_count < sizeof owned / sizeof owned[0]);
    SemaphoreHandle_t result = xSemaphoreCreateCounting(maximum, initial);
    TEST_ASSERT_NOT_NULL(result);
    owned[owned_count++] = result;
    return result;
}

static void start_worker(unsigned index, TaskFunction_t entry, void *args)
{
    TEST_ASSERT_LESS_THAN_UINT(2U, index);
    TEST_ASSERT_EQUAL(pdPASS, xTaskCreate(entry, "LabWorker", WORKER_STACK,
                                        args, WORKER_PRIORITY, &workers[index]));
}

void setUp(void)
{
    memset(workers, 0, sizeof workers);
    memset(owned, 0, sizeof owned);
    memset(pair_args, 0, sizeof pair_args);
    memset(&orphan_args, 0, sizeof orphan_args);
    owned_count = 0U;
    orphan_count = 0;
    TEST_ASSERT_TRUE_MESSAGE(init(), "Could not initialize the shared semaphore");
}

void tearDown(void)
{
    for (unsigned i = 0; i < 2U; ++i) {
        if (workers[i] != NULL) {
            vTaskSuspend(workers[i]);
            vTaskDelete(workers[i]);
            workers[i] = NULL;
        }
    }
    while (owned_count > 0U) {
        vSemaphoreDelete(owned[--owned_count]);
    }
    threads_deinit();
    vTaskDelay(1U); 
}

static void test_step_increments_counter_and_releases_lock(void)
{
    TEST_ASSERT_EQUAL_INT(0, counter);
    TEST_ASSERT_EQUAL(pdTRUE, thread_step("test", 0U));
    TEST_ASSERT_EQUAL_INT(1, counter);
    TEST_ASSERT_EQUAL_UINT(1U, uxSemaphoreGetCount(semaphore));
    TEST_ASSERT_EQUAL(pdTRUE, xSemaphoreTake(semaphore, 0U));
    TEST_ASSERT_EQUAL(pdTRUE, xSemaphoreGive(semaphore));
}

static void test_two_steps_have_the_expected_side_effect(void)
{
    TEST_ASSERT_EQUAL(pdTRUE, thread_step("first", 0U));
    TEST_ASSERT_EQUAL(pdTRUE, thread_step("second", 0U));
    TEST_ASSERT_EQUAL_INT(2, counter);
    TEST_ASSERT_EQUAL_UINT(1U, uxSemaphoreGetCount(semaphore));
}

static void test_step_times_out_without_changing_shared_state(void)
{
    TEST_ASSERT_EQUAL(pdTRUE, xSemaphoreTake(semaphore, 0U));
    TEST_ASSERT_EQUAL(pdFALSE, thread_step("held", pdMS_TO_TICKS(5U)));
    TEST_ASSERT_EQUAL_INT(0, counter);
    TEST_ASSERT_EQUAL_UINT(0U, uxSemaphoreGetCount(semaphore));
    TEST_ASSERT_EQUAL(pdTRUE, xSemaphoreGive(semaphore));
    TEST_ASSERT_EQUAL(pdTRUE, thread_step("released", 0U));
    TEST_ASSERT_EQUAL_INT(1, counter);
}

static void test_invalid_name_does_not_change_state(void)
{
    TEST_ASSERT_EQUAL(pdFALSE, thread_step(NULL, 0U));
    TEST_ASSERT_EQUAL_INT(0, counter);
    TEST_ASSERT_EQUAL_UINT(1U, uxSemaphoreGetCount(semaphore));
}

static void test_uninitialized_step_fails_safely(void)
{
    threads_deinit();
    TEST_ASSERT_EQUAL(pdFALSE, thread_step("test", 0U));
    TEST_ASSERT_EQUAL_INT(0, counter);
}

static void test_reinitialization_does_not_replace_a_live_lock(void)
{
    SemaphoreHandle_t original = semaphore;
    TEST_ASSERT_EQUAL(pdTRUE, thread_step("test", 0U));
    TEST_ASSERT_FALSE(init());
    TEST_ASSERT_EQUAL_PTR(original, semaphore);
    TEST_ASSERT_EQUAL_INT(1, counter);
}

static void test_opposite_lock_order_deadlocks(void)
{
    SemaphoreHandle_t a = make_semaphore(1U, 1U);
    SemaphoreHandle_t b = make_semaphore(1U, 1U);
    for (unsigned i = 0; i < 2U; ++i) {
        pair_args[i].first = i == 0U ? a : b;
        pair_args[i].second = i == 0U ? b : a;
        pair_args[i].first_taken = make_semaphore(1U, 0U);
        pair_args[i].start_second = make_semaphore(1U, 0U);
        pair_args[i].attempting_second = make_semaphore(1U, 0U);
        pair_args[i].completed = make_semaphore(1U, 0U);
        start_worker(i, lock_pair_task, &pair_args[i]);
    }
    for (unsigned i = 0; i < 2U; ++i) {
        TEST_ASSERT_EQUAL(pdTRUE, xSemaphoreTake(pair_args[i].first_taken, WAIT_TICKS));
    }
    /* Both locks are held before either second take is allowed. */
    TEST_ASSERT_EQUAL(pdTRUE, xSemaphoreGive(pair_args[0].start_second));
    TEST_ASSERT_EQUAL(pdTRUE, xSemaphoreGive(pair_args[1].start_second));
    for (unsigned i = 0; i < 2U; ++i) {
        TEST_ASSERT_EQUAL(pdTRUE, xSemaphoreTake(pair_args[i].attempting_second, WAIT_TICKS));
    }
    vTaskDelay(OBSERVE_TICKS);
    eTaskState before[2] = {eTaskGetState(workers[0]), eTaskGetState(workers[1])};
    vTaskSuspend(workers[0]);
    vTaskSuspend(workers[1]);
    for (unsigned i = 0; i < 2U; ++i) {
        TEST_ASSERT_EQUAL(eBlocked, before[i]);
        TEST_ASSERT_EQUAL(eSuspended, eTaskGetState(workers[i]));
        TEST_ASSERT_EQUAL_UINT(0U, uxSemaphoreGetCount(pair_args[i].completed));
    }
    TEST_ASSERT_EQUAL_UINT(0U, uxSemaphoreGetCount(a));
    TEST_ASSERT_EQUAL_UINT(0U, uxSemaphoreGetCount(b));
    /* tearDown deletes both deadlocked tasks and then all ten semaphores. */
}

static void test_orphaned_odd_step_retains_lock(void)
{
    TEST_ASSERT_EQUAL(pdTRUE, orphaned_step(semaphore, &orphan_count, 0U));
    TEST_ASSERT_EQUAL_INT(1, orphan_count);
    TEST_ASSERT_EQUAL_UINT(0U, uxSemaphoreGetCount(semaphore));
    TEST_ASSERT_EQUAL(pdFALSE, orphaned_step(semaphore, &orphan_count, 0U));
    TEST_ASSERT_EQUAL_INT(1, orphan_count);
}

static void test_orphaned_even_step_releases_lock(void)
{
    orphan_count = 1;
    TEST_ASSERT_EQUAL(pdTRUE, orphaned_step(semaphore, &orphan_count, 0U));
    TEST_ASSERT_EQUAL_INT(2, orphan_count);
    TEST_ASSERT_EQUAL_UINT(1U, uxSemaphoreGetCount(semaphore));
}

static void prepare_orphan_task(void)
{
    orphan_args.lock = semaphore;
    orphan_args.value = &orphan_count;
    orphan_args.progress = make_semaphore(16U, 0U);
}

static void test_orphaned_task_deadlocks_on_its_second_take(void)
{
    prepare_orphan_task();
    start_worker(0U, orphaned_task, &orphan_args);
    TEST_ASSERT_EQUAL(pdTRUE, xSemaphoreTake(orphan_args.progress, WAIT_TICKS));
    TEST_ASSERT_EQUAL(pdFALSE, xSemaphoreTake(orphan_args.progress, OBSERVE_TICKS));
    eTaskState before = eTaskGetState(workers[0]);
    vTaskSuspend(workers[0]);
    TEST_ASSERT_EQUAL(eBlocked, before);
    TEST_ASSERT_EQUAL(eSuspended, eTaskGetState(workers[0]));
    TEST_ASSERT_EQUAL_INT(1, orphan_count);
    TEST_ASSERT_EQUAL_UINT(0U, uxSemaphoreGetCount(semaphore));
}

static void test_repaired_step_releases_on_odd_and_even_counts(void)
{
    for (int expected = 1; expected <= 6; ++expected) {
        TEST_ASSERT_EQUAL(pdTRUE, repaired_step(semaphore, &orphan_count, 0U));
        TEST_ASSERT_EQUAL_INT(expected, orphan_count);
        TEST_ASSERT_EQUAL_UINT(1U, uxSemaphoreGetCount(semaphore));
    }
}

static void test_repaired_step_timeout_has_no_side_effect(void)
{
    TEST_ASSERT_EQUAL(pdTRUE, xSemaphoreTake(semaphore, 0U));
    TEST_ASSERT_EQUAL(pdFALSE, repaired_step(semaphore, &orphan_count, pdMS_TO_TICKS(5U)));
    TEST_ASSERT_EQUAL_INT(0, orphan_count);
    TEST_ASSERT_EQUAL_UINT(0U, uxSemaphoreGetCount(semaphore));
    TEST_ASSERT_EQUAL(pdTRUE, xSemaphoreGive(semaphore));
}

static void test_orphan_steps_reject_invalid_arguments(void)
{
    TEST_ASSERT_EQUAL(pdFALSE, orphaned_step(NULL, &orphan_count, 0U));
    TEST_ASSERT_EQUAL(pdFALSE, repaired_step(NULL, &orphan_count, 0U));
    TEST_ASSERT_EQUAL(pdFALSE, orphaned_step(semaphore, NULL, 0U));
    TEST_ASSERT_EQUAL(pdFALSE, repaired_step(semaphore, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(0, orphan_count);
    TEST_ASSERT_EQUAL_UINT(1U, uxSemaphoreGetCount(semaphore));
}

static void test_repaired_task_keeps_making_progress(void)
{
    prepare_orphan_task();
    start_worker(0U, repaired_task, &orphan_args);
    for (unsigned i = 0; i < 6U; ++i) {
        TEST_ASSERT_EQUAL(pdTRUE, xSemaphoreTake(orphan_args.progress, WAIT_TICKS));
    }
    /* Higher-priority worker has reached its delay, after releasing the lock.
     * Suspend before reading its counter to avoid introducing a test race. */
    vTaskSuspend(workers[0]);
    TEST_ASSERT_TRUE(orphan_count >= 6);
    TEST_ASSERT_EQUAL_UINT(1U, uxSemaphoreGetCount(semaphore));
    TEST_ASSERT_EQUAL(pdTRUE, xSemaphoreTake(semaphore, 0U));
    TEST_ASSERT_EQUAL(pdTRUE, xSemaphoreGive(semaphore));
}

static void test_runner_task(void *parameters)
{
    (void)parameters;
    UNITY_BEGIN();
    RUN_TEST(test_step_increments_counter_and_releases_lock);
    RUN_TEST(test_two_steps_have_the_expected_side_effect);
    RUN_TEST(test_step_times_out_without_changing_shared_state);
    RUN_TEST(test_invalid_name_does_not_change_state);
    RUN_TEST(test_uninitialized_step_fails_safely);
    RUN_TEST(test_reinitialization_does_not_replace_a_live_lock);
    RUN_TEST(test_opposite_lock_order_deadlocks);
    RUN_TEST(test_orphaned_odd_step_retains_lock);
    RUN_TEST(test_orphaned_even_step_releases_lock);
    RUN_TEST(test_orphaned_task_deadlocks_on_its_second_take);
    RUN_TEST(test_repaired_step_releases_on_odd_and_even_counts);
    RUN_TEST(test_repaired_step_timeout_has_no_side_effect);
    RUN_TEST(test_orphan_steps_reject_invalid_arguments);
    RUN_TEST(test_repaired_task_keeps_making_progress);
    (void)UNITY_END();
    stdio_flush();
    for (;;) {
        vTaskSuspend(NULL);
    }
}

int main(void)
{
    stdio_init_all();
    // The debugger can hold the unused second core halted.It will then freeze the time that rtos uses
    hw_clear_bits(&timer_hw->dbgpause, TIMER_DBGPAUSE_DBG1_BITS);
    sleep_ms(TEST_STARTUP_MS);
    hard_assert(xTaskCreate(test_runner_task, "UnityTests", TEST_STACK, NULL,
                            TEST_TASK_PRIORITY, NULL) == pdPASS);
    vTaskStartScheduler();
    panic("FreeRTOS scheduler could not start");
}
