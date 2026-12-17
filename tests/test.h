#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int tests_run, tests_failed;

#define CHECK(cond)                                                         \
    do {                                                                    \
        tests_run++;                                                        \
        if(!(cond)) {                                                       \
            tests_failed++;                                                 \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                   \
    } while(0)

#define TEST_SUMMARY()                                             \
    do {                                                           \
        printf("%d checks, %d failed\n", tests_run, tests_failed); \
        return tests_failed ? 1 : 0;                               \
    } while(0)

static inline void print_hex(FILE* f, const uint8_t* b, size_t n) {
    for(size_t i = 0; i < n; i++)
        fprintf(f, "%02x", b[i]);
    fputc('\n', f);
}

static inline void check_bytes(
    const char* what,
    const uint8_t* got,
    const uint8_t* exp,
    size_t n,
    const char* file,
    int line) {
    tests_run++;
    if(memcmp(got, exp, n) != 0) {
        tests_failed++;
        fprintf(stderr, "FAIL %s:%d: %s\n  got: ", file, line, what);
        print_hex(stderr, got, n);
        fprintf(stderr, "  exp: ");
        print_hex(stderr, exp, n);
    }
}

#define CHECK_BYTES(what, got, exp, n) check_bytes((what), (got), (exp), (n), __FILE__, __LINE__)

static inline int hex_nibble(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'a' && c <= 'f') return c - 'a' + 10;
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Parses an even-length hex string into out. Returns bytes written, or 0 on bad input or overflow. */
static inline size_t hex_to_bytes(const char* hex, uint8_t* out, size_t max) {
    size_t len = strlen(hex);
    if(len % 2 != 0 || len / 2 > max) return 0;
    for(size_t i = 0; i < len / 2; i++) {
        int hi = hex_nibble(hex[2 * i]);
        int lo = hex_nibble(hex[2 * i + 1]);
        if(hi < 0 || lo < 0) return 0;
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return len / 2;
}
