/* Tiny assertion harness. Every CHECK counts as one assertion; the runner
 * prints the honest total at the end. */
#ifndef TEST_H
#define TEST_H

#include <stdio.h>

extern unsigned test_checks;
extern unsigned test_failures;

void test_record(int ok, const char *file, int line, const char *expr);

#define CHECK(cond) test_record((cond) ? 1 : 0, __FILE__, __LINE__, #cond)
#define CHECK_INT(actual, expected)                                            \
    do {                                                                       \
        long a_ = (long)(actual);                                              \
        long e_ = (long)(expected);                                            \
        test_record(a_ == e_, __FILE__, __LINE__, #actual " == " #expected);   \
        if (a_ != e_) {                                                        \
            printf("    %s:%d got %ld expected %ld\n", __FILE__, __LINE__, a_, e_); \
        }                                                                      \
    } while (0)
#define CHECK_NEAR(actual, expected, tolerance)                                \
    do {                                                                       \
        double a_ = (double)(actual);                                          \
        double e_ = (double)(expected);                                        \
        double t_ = (double)(tolerance);                                       \
        double d_ = (a_ > e_) ? (a_ - e_) : (e_ - a_);                         \
        test_record(d_ <= t_, __FILE__, __LINE__, #actual " ~= " #expected);    \
        if (d_ > t_) {                                                         \
            printf("    %s:%d got %f expected %f (+-%f)\n", __FILE__, __LINE__, a_, e_, t_); \
        }                                                                      \
    } while (0)

void test_sched(void);
void test_app(void);
void test_inversion(void);
void test_watchdog(void);

#endif /* TEST_H */
