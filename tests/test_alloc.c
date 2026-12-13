/*
 * Allocation-failure coverage for createFrameBuffer. Linked with
 * -Wl,--wrap=malloc,--wrap=calloc (no sanitizer, which owns malloc itself).
 * Fails the N-th allocation and checks nothing leaks via live-count.
 */
#include "tiny_test.h"
#include "../graphics.h"
#include <stddef.h>

TT_MAIN_DEFINE

void* __real_malloc(size_t n);
void* __real_calloc(size_t n, size_t s);
void  __real_free(void* p);

static int g_fail_at;     /* 1-based allocation index to fail, 0 = never */
static int g_count;
static int g_live;

void* __wrap_malloc(size_t n) {
    if (g_fail_at && ++g_count == g_fail_at) return NULL;
    void* p = __real_malloc(n);
    if (p) g_live++;
    return p;
}
void* __wrap_calloc(size_t n, size_t s) {
    if (g_fail_at && ++g_count == g_fail_at) return NULL;
    void* p = __real_calloc(n, s);
    if (p) g_live++;
    return p;
}
void __wrap_free(void* p) {
    if (p) g_live--;
    __real_free(p);
}

static void test_each_allocation_failure(void) {
    /* createFrameBuffer performs exactly three allocations */
    for (int k = 1; k <= 3; k++) {
        g_fail_at = k; g_count = 0; g_live = 0;
        frameBuffer* fb = createFrameBuffer(128, 64);
        CHECK(fb == NULL);
        CHECK_EQ_INT(g_live, 0);
    }
    g_fail_at = 0; g_live = 0;
    frameBuffer* fb = createFrameBuffer(128, 64);
    CHECK(fb != NULL);
    CHECK_EQ_INT(g_live, 3);
    destroyFrameBuffer(fb);
    CHECK_EQ_INT(g_live, 0);
}

int main(void) {
    RUN(test_each_allocation_failure);
    TT_SUMMARY();
}
