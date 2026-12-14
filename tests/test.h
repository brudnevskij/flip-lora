#pragma once
#include <stdio.h>

static int tests_run, tests_failed;

#define CHECK(cond)                                                          \
    do {                                                                     \
        tests_run++;                                                         \
        if(!(cond)) {                                                        \
            tests_failed++;                                                  \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                    \
    } while(0)

#define TEST_SUMMARY()                                                  \
    do {                                                                \
        printf("%d checks, %d failed\n", tests_run, tests_failed);     \
        return tests_failed ? 1 : 0;                                    \
    } while(0)
