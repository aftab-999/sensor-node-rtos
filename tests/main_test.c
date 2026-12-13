#include <stdio.h>

#include "test.h"

unsigned test_checks = 0u;
unsigned test_failures = 0u;

void test_record(int ok, const char *file, int line, const char *expr)
{
    test_checks++;
    if (!ok) {
        test_failures++;
        printf("FAIL %s:%d: %s\n", file, line, expr);
    }
}

int main(void)
{
    printf("sensor-node-rtos host tests\n");
    printf("---------------------------\n");

    printf("scheduler: queues, mutex, binary semaphore, pre-emption\n");
    test_sched();

    printf("engine node: four tasks against their deadlines\n");
    test_app();

    printf("priority inversion: mutex against binary semaphore\n");
    test_inversion();

    printf("watchdog and deadline resets\n");
    test_watchdog();

    printf("---------------------------\n");
    printf("%u checks, %u failed\n", test_checks, test_failures);
    return (test_failures == 0u) ? 0 : 1;
}
