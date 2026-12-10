#ifndef TESTS_TEST_HARNESS_H
#define TESTS_TEST_HARNESS_H

#include <stdio.h>
#include <stdlib.h>

#define TEST_ASSERT(cond)                                                                         \
    do                                                                                            \
    {                                                                                             \
        if (!(cond))                                                                              \
        {                                                                                         \
            (void)fprintf(stderr, "TEST_ASSERT failed: %s (%s:%d)\n", #cond, __FILE__, __LINE__); \
            abort();                                                                              \
        }                                                                                         \
    } while (0)

#endif /* TESTS_TEST_HARNESS_H */
