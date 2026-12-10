/*
 * test_util.h - the smallest possible test framework.
 *
 *   CHECK(condition)        count a pass or print the failing line
 *   CHECK_EQ(a, b)          same, and print both numbers on failure
 *   return TEST_SUMMARY();  at the end of main(): exit code 0 = all passed
 */
#ifndef TEST_UTIL_H
#define TEST_UTIL_H

#include <stdio.h>

static int g_checks;
static int g_failures;

#define CHECK(cond)                                                     \
    do {                                                                \
        g_checks++;                                                     \
        if (!(cond)) {                                                  \
            g_failures++;                                               \
            printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
        }                                                               \
    } while (0)

#define CHECK_EQ(a, b)                                                  \
    do {                                                                \
        long long va_ = (long long)(a), vb_ = (long long)(b);           \
        g_checks++;                                                     \
        if (va_ != vb_) {                                               \
            g_failures++;                                               \
            printf("  FAIL %s:%d: %s == %s (%lld != %lld)\n", __FILE__, \
                   __LINE__, #a, #b, va_, vb_);                         \
        }                                                               \
    } while (0)

#define TEST(name) printf("- %s\n", name)

#define TEST_SUMMARY()                                                  \
    (printf("%s: %d checks, %d failed\n", __FILE__, g_checks, g_failures), \
     g_failures != 0)

#endif /* TEST_UTIL_H */
