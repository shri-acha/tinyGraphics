/* createFrameBuffer validation and the existing custom/terminal backends. */
#include "tiny_test.h"
#include "fixtures.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>

static void test_framebuffer_valid(void) {
    frameBuffer* fb = createFrameBuffer(128, 64);
    CHECK(fb != NULL);
    CHECK_EQ_INT(fb->width, 128);
    CHECK_EQ_INT(fb->height, 64);
    int bad = 0;
    for (int i = 0; i < 128 * 64; i++) {
        bad += fb->buffer[i].color.literal != 0;
        bad += fb->depth_buffer[i] != INT_MAX;
    }
    CHECK_EQ_INT(bad, 0);
    CHECK_EQ_INT(sizeof(pixelBuffer), 2);
    CHECK_EQ_INT(destroyFrameBuffer(fb), 0);
    fb = createFrameBuffer(1, 1);
    CHECK(fb != NULL);
    destroyFrameBuffer(fb);
}

static void test_framebuffer_invalid_sizes(void) {
    CHECK(createFrameBuffer(0, 10) == NULL);
    CHECK(createFrameBuffer(10, 0) == NULL);
    CHECK(createFrameBuffer(-1, 10) == NULL);
    CHECK(createFrameBuffer(10, -1) == NULL);
    CHECK(createFrameBuffer(INT_MIN, INT_MIN) == NULL);
    CHECK(createFrameBuffer(INT_MAX, 2) == NULL);          /* w*h overflows int */
    CHECK(createFrameBuffer(65536, 65536) == NULL);
    CHECK_EQ_INT(destroyFrameBuffer(NULL), -1);
}

static void test_custom_backend_lifecycle(void) {
    renderContext* rc = make_rc(32, 32);
    tinyWindow* win = tinyCreateWindow(tinyGetCustomBackend(), 32, 32, NULL, rc, NULL);
    CHECK(win != NULL);
    CHECK_EQ_INT(tinyWindowShouldClose(win), 0);
    renderCircle2D(rc, (Point2){ .x = 16, .y = 16 }, 5, (Color){ RGB565_WHITE });
    CHECK_EQ_INT(rc->frame_buffer->buffer[16 * 32 + 16].color.literal, RGB565_WHITE);
    /* >= 1: renderCircle2D currently registers the circle twice (pre-existing,
     * src/2D/circle.c and src/2D/_circle.c both call loadRenderedObjectToContext). */
    CHECK(rc->scene_context->no_of_objs >= 1);
    tinyWindowPresent(win);
    CHECK_EQ_INT(rc->frame_buffer->buffer[16 * 32 + 16].color.literal, 0);
    CHECK_EQ_INT(rc->scene_context->no_of_objs, 0);
    tinyDestroyWindow(win);
    free_rc(rc);
}

/* Default backend selection without GLFW (TINY_NO_GLFW) is the custom one. */
static void test_default_backend_headless(void) {
    renderContext* rc = make_rc(8, 8);
    tinyWindow* win = tinyCreateWindow(NULL, 8, 8, NULL, rc, NULL);
    CHECK(win != NULL);
    CHECK(win->backend == tinyGetCustomBackend());
    tinyDestroyWindow(win);
    free_rc(rc);
}

/* Terminal backend: square framebuffer only (safe fixture, see README notes
 * on formatBuffer), stdout redirected so the test log stays readable. */
static void test_terminal_backend_lifecycle(void) {
    renderContext* rc = make_rc(8, 8);
    tinyWindow* win = tinyCreateWindow(tinyGetTerminalBackend(), 8, 8, NULL, rc, NULL);
    CHECK(win != NULL);
    renderPoint2D(rc, (Point2){ .x = 1, .y = 2 }, (Color){ RGB565_GREEN });
    fflush(stdout);
    int saved = dup(1);
    int devnull = open("/dev/null", O_WRONLY);
    dup2(devnull, 1);
    tinyWindowPresent(win);
    fflush(stdout);
    dup2(saved, 1);
    close(devnull);
    close(saved);
    CHECK_EQ_INT(rc->frame_buffer->buffer[2 * 8 + 1].color.literal, 0);
    tinyDestroyWindow(win);
    free_rc(rc);
}

void run_core_tests(void) {
    RUN(test_framebuffer_valid);
    RUN(test_framebuffer_invalid_sizes);
    RUN(test_custom_backend_lifecycle);
    RUN(test_default_backend_headless);
    RUN(test_terminal_backend_lifecycle);
}
