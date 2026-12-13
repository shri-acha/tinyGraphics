#pragma once
/* Minimal self-contained test harness (no external dependency). */
#include <stdio.h>
#include <stdlib.h>

extern int tt_failures;
extern int tt_checks;

#define CHECK(cond) do { \
    tt_checks++; \
    if (!(cond)) { \
        tt_failures++; \
        fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

#define CHECK_EQ_INT(a, b) do { \
    long long _a = (long long)(a), _b = (long long)(b); \
    tt_checks++; \
    if (_a != _b) { \
        tt_failures++; \
        fprintf(stderr, "  FAIL %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, #a, #b, _a, _b); \
    } \
} while (0)

#define RUN(test) do { \
    int _before = tt_failures; \
    test(); \
    printf("%s %s\n", tt_failures == _before ? "ok  " : "FAIL", #test); \
} while (0)

#define TT_MAIN_DEFINE int tt_failures = 0; int tt_checks = 0;

#define TT_SUMMARY() do { \
    printf("%d checks, %d failures\n", tt_checks, tt_failures); \
    return tt_failures ? 1 : 0; \
} while (0)
