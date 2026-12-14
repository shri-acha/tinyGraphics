/*
 * Allocation-failure coverage for createFrameBuffer, newSceneContext and the
 * renderContext setup order used by examples/esp32_ssd1306. Linked with
 * -Wl,--wrap=malloc,--wrap=calloc (no sanitizer, which owns malloc itself).
 * Fails the N-th allocation and checks nothing leaks via live-count.
 */
#include "tiny_test.h"
#include "../graphics.h"
#include <stddef.h>
#include <stdlib.h>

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

static void test_scene_context_allocation_failure(void) {
    /* newSceneContext performs exactly one allocation */
    g_fail_at = 1; g_count = 0; g_live = 0;
    sceneContext* sc = newSceneContext();
    CHECK(sc == NULL);
    CHECK_EQ_INT(g_count, 1);
    CHECK_EQ_INT(g_live, 0);

    g_fail_at = 0; g_live = 0;
    sc = newSceneContext();
    CHECK(sc != NULL);
    CHECK_EQ_INT(g_live, 1);
    CHECK_EQ_INT(sc->no_of_objs, 0);
    CHECK(sc->objs == NULL);
    free(sc);
    CHECK_EQ_INT(g_live, 0);
}

/*
 * Mirrors the ESP32 example: calloc renderContext, createFrameBuffer (stop on
 * failure), newSceneContext (stop on failure), then destroyContext. Five
 * allocations in total; failing any one must reach cleanup without leaking.
 */
static int example_setup(void) {
    renderContext* rc = calloc(1, sizeof(renderContext));
    if (!rc) return -1;
    rc->frame_buffer = createFrameBuffer(128, 64);
    if (!rc->frame_buffer) { destroyContext(rc); return -2; }
    rc->scene_context = newSceneContext();
    if (!rc->scene_context) { destroyContext(rc); return -3; }
    destroyContext(rc);
    return 0;
}

static void test_example_setup_order(void) {
    static const int expect[5] = { -1, -2, -2, -2, -3 };
    for (int k = 1; k <= 5; k++) {
        g_fail_at = k; g_count = 0; g_live = 0;
        CHECK_EQ_INT(example_setup(), expect[k - 1]);
        CHECK_EQ_INT(g_live, 0);
    }
    g_fail_at = 0; g_live = 0;
    CHECK_EQ_INT(example_setup(), 0);
    CHECK_EQ_INT(g_live, 0);
}

int main(void) {
    RUN(test_each_allocation_failure);
    RUN(test_scene_context_allocation_failure);
    RUN(test_example_setup_order);
    TT_SUMMARY();
}
