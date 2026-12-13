/* Portable display backend contract, exercised with the capture driver. */
#include "tiny_test.h"
#include "fixtures.h"
#include <limits.h>
#include <string.h>

static int g_events_seen;
static void count_events(Event e) { (void)e; g_events_seen++; }

static void test_known_pixels_reach_driver(void) {
    CaptureDriver cap; memset(&cap, 0, sizeof(cap));
    tinyDisplayDriver drv = capture_descriptor(&cap, 16, 8);
    renderContext* rc = make_rc(16, 8);
    tinyWindow* win = tinyCreateWindow(tinyGetDisplayBackend(), 16, 8, "t", rc, &drv);
    CHECK(win != NULL);
    CHECK_EQ_INT(cap.open_calls, 1);
    CHECK_EQ_INT(cap.open_w, 16); CHECK_EQ_INT(cap.open_h, 8);
    CHECK_EQ_INT(tinyWindowShouldClose(win), 0);

    renderPoint2D(rc, (Point2){ .x = 0, .y = 0 }, (Color){ RGB565_RED });
    renderPoint2D(rc, (Point2){ .x = 15, .y = 7 }, (Color){ RGB565_BLUE });
    renderHorizontalLine2D(rc, 2, 5, 3, (Color){ RGB565_GREEN });
    renderPoint2D(rc, (Point2){ .x = 16, .y = 0 }, (Color){ RGB565_WHITE }); /* clipped */
    tinyWindowPresent(win);

    CHECK_EQ_INT(cap.present_calls, 1);
    CHECK_EQ_INT(cap.last_w, 16); CHECK_EQ_INT(cap.last_h, 8);
    CHECK_EQ_INT(cap.last[0], RGB565_RED);
    CHECK_EQ_INT(cap.last[7 * 16 + 15], RGB565_BLUE);
    for (int x = 2; x <= 5; x++) CHECK_EQ_INT(cap.last[3 * 16 + x], RGB565_GREEN);
    CHECK_EQ_INT(cap.last[3 * 16 + 1], 0);
    CHECK_EQ_INT(cap.last[3 * 16 + 6], 0);
    int lit = 0;
    for (int i = 0; i < 16 * 8; i++) lit += cap.last[i] != 0;
    CHECK_EQ_INT(lit, 6);
    CHECK_EQ_INT(tinyDisplayBackendFrameCount(win), 1);
    CHECK_EQ_INT(tinyDisplayBackendGetError(win, NULL), TINY_DISPLAY_OK);

    tinyDestroyWindow(win);
    CHECK_EQ_INT(cap.close_calls, 1);
    free_rc(rc);
}

static void test_clearing_and_repeated_frames(void) {
    CaptureDriver cap; memset(&cap, 0, sizeof(cap));
    tinyDisplayDriver drv = capture_descriptor(&cap, 128, 64);
    renderContext* rc = make_rc(128, 64);
    tinyWindow* win = tinyCreateWindow(tinyGetDisplayBackend(), 128, 64, NULL, rc, &drv);
    CHECK(win != NULL);

    for (int f = 0; f < 5; f++) {
        draw_scene(rc, f);
        CHECK(rc->scene_context->no_of_objs > 0);
        tinyWindowPresent(win);
        /* documented clearing after every present */
        int dirty = 0;
        for (int i = 0; i < 128 * 64; i++) {
            dirty += rc->frame_buffer->buffer[i].color.literal != 0;
            dirty += rc->frame_buffer->depth_buffer[i] != INT_MAX;
        }
        CHECK_EQ_INT(dirty, 0);
        CHECK_EQ_INT(rc->scene_context->no_of_objs, 0);
        /* circle centre moved with the frame number */
        CHECK_EQ_INT(cap.last[32 * 128 + 32 + f], RGB565_WHITE);
    }
    CHECK_EQ_INT(cap.present_calls, 5);
    CHECK_EQ_INT(tinyDisplayBackendFrameCount(win), 5);

    /* a present with nothing drawn sends an all-black frame */
    tinyWindowPresent(win);
    int lit = 0;
    for (int i = 0; i < 128 * 64; i++) lit += cap.last[i] != 0;
    CHECK_EQ_INT(lit, 0);
    tinyDestroyWindow(win);
    CHECK_EQ_INT(cap.close_calls, 1);
    free_rc(rc);
}

static void test_events_processed_on_present(void) {
    CaptureDriver cap; memset(&cap, 0, sizeof(cap));
    tinyDisplayDriver drv = capture_descriptor(&cap, 8, 8);
    renderContext* rc = make_rc(8, 8);
    registerEventHandler(rc, count_events);
    tinyWindow* win = tinyCreateWindow(tinyGetDisplayBackend(), 8, 8, NULL, rc, &drv);
    g_events_seen = 0;
    tinyPushKeyEvent(rc, 65, DOWN);
    tinyPushKeyEvent(rc, 65, UP);
    tinyWindowPresent(win);
    CHECK_EQ_INT(g_events_seen, 2);
    tinyPushKeyEvent(rc, 66, DOWN);
    tinyWindowPollEvents(win);
    CHECK_EQ_INT(g_events_seen, 3);
    tinyDestroyWindow(win);
    free_rc(rc);
}

static void test_invalid_init(void) {
    CaptureDriver cap; memset(&cap, 0, sizeof(cap));
    renderContext* rc = make_rc(16, 8);

    /* NULL descriptor */
    CHECK(tinyCreateWindow(tinyGetDisplayBackend(), 16, 8, NULL, rc, NULL) == NULL);

    /* descriptor without present */
    static const tinyDisplayDriverOps no_present = { "bad", NULL, NULL, NULL };
    tinyDisplayDriver drv = capture_descriptor(&cap, 16, 8);
    drv.ops = &no_present;
    CHECK(tinyCreateWindow(tinyGetDisplayBackend(), 16, 8, NULL, rc, &drv) == NULL);
    CHECK_EQ_INT(drv.init_error, TINY_DISPLAY_ERR_INVALID);
    drv.ops = NULL;
    CHECK(tinyCreateWindow(tinyGetDisplayBackend(), 16, 8, NULL, rc, &drv) == NULL);
    CHECK_EQ_INT(drv.init_error, TINY_DISPLAY_ERR_INVALID);

    /* window vs driver mismatch, non-positive sizes, framebuffer mismatch */
    drv = capture_descriptor(&cap, 16, 8);
    CHECK(tinyCreateWindow(tinyGetDisplayBackend(), 16, 16, NULL, rc, &drv) == NULL);
    CHECK_EQ_INT(drv.init_error, TINY_DISPLAY_ERR_DIMENSIONS);
    tinyDisplayDriver zero = capture_descriptor(&cap, 0, 0);
    CHECK(tinyCreateWindow(tinyGetDisplayBackend(), 0, 0, NULL, NULL, &zero) == NULL);
    CHECK_EQ_INT(zero.init_error, TINY_DISPLAY_ERR_DIMENSIONS);
    tinyDisplayDriver neg = capture_descriptor(&cap, -16, 8);
    CHECK(tinyCreateWindow(tinyGetDisplayBackend(), -16, 8, NULL, NULL, &neg) == NULL);
    tinyDisplayDriver big = capture_descriptor(&cap, 32, 8);
    CHECK(tinyCreateWindow(tinyGetDisplayBackend(), 32, 8, NULL, rc, &big) == NULL); /* fb is 16x8 */
    CHECK_EQ_INT(big.init_error, TINY_DISPLAY_ERR_DIMENSIONS);
    CHECK_EQ_INT(cap.open_calls, 0); /* validation happens before the driver is touched */

    /* open failure: window not created, close not owed */
    cap.fail_open = -42;
    drv = capture_descriptor(&cap, 16, 8);
    CHECK(tinyCreateWindow(tinyGetDisplayBackend(), 16, 8, NULL, rc, &drv) == NULL);
    CHECK_EQ_INT(drv.init_error, TINY_DISPLAY_ERR_OPEN);
    CHECK_EQ_INT(drv.init_driver_code, -42);
    CHECK_EQ_INT(cap.open_calls, 1);
    CHECK_EQ_INT(cap.close_calls, 0);

    /* accessors on non-display windows */
    CHECK_EQ_INT(tinyDisplayBackendGetError(NULL, NULL), TINY_DISPLAY_ERR_INVALID);
    tinyWindow* custom = tinyCreateWindow(tinyGetCustomBackend(), 16, 8, NULL, rc, NULL);
    CHECK_EQ_INT(tinyDisplayBackendGetError(custom, NULL), TINY_DISPLAY_ERR_INVALID);
    CHECK_EQ_INT(tinyDisplayBackendFrameCount(custom), 0);
    tinyDestroyWindow(custom);
    free_rc(rc);
}

static void test_present_failure_latches_and_closes(void) {
    CaptureDriver cap; memset(&cap, 0, sizeof(cap));
    cap.fail_present_at = 2;
    cap.fail_code = 0x5A;
    tinyDisplayDriver drv = capture_descriptor(&cap, 8, 8);
    renderContext* rc = make_rc(8, 8);
    tinyWindow* win = tinyCreateWindow(tinyGetDisplayBackend(), 8, 8, NULL, rc, &drv);

    tinyWindowPresent(win);
    CHECK_EQ_INT(tinyWindowShouldClose(win), 0);
    renderPoint2D(rc, (Point2){ .x = 1, .y = 1 }, (Color){ RGB565_WHITE });
    tinyWindowPresent(win);                     /* driver fails */
    CHECK_EQ_INT(tinyWindowShouldClose(win), 1);
    int code = 0;
    CHECK_EQ_INT(tinyDisplayBackendGetError(win, &code), TINY_DISPLAY_ERR_PRESENT);
    CHECK_EQ_INT(code, 0x5A);
    /* frame still cleared on failure */
    CHECK_EQ_INT(rc->frame_buffer->buffer[1 * 8 + 1].color.literal, 0);

    /* no retry: further presents never reach the driver, first error kept */
    tinyWindowPresent(win);
    rc->frame_buffer->width = 4;                /* would be a dimension error */
    tinyWindowPresent(win);
    rc->frame_buffer->width = 8;
    CHECK_EQ_INT(cap.present_calls, 2);
    CHECK_EQ_INT(tinyDisplayBackendGetError(win, &code), TINY_DISPLAY_ERR_PRESENT);
    CHECK_EQ_INT(code, 0x5A);
    CHECK_EQ_INT(tinyDisplayBackendFrameCount(win), 1);

    tinyDestroyWindow(win);
    CHECK_EQ_INT(cap.close_calls, 1);           /* still closed exactly once */
    free_rc(rc);
}

static void test_missing_or_resized_framebuffer(void) {
    CaptureDriver cap; memset(&cap, 0, sizeof(cap));
    tinyDisplayDriver drv = capture_descriptor(&cap, 8, 8);
    /* window created before the framebuffer exists */
    renderContext* rc = (renderContext*)calloc(1, sizeof(renderContext));
    tinyWindow* win = tinyCreateWindow(tinyGetDisplayBackend(), 8, 8, NULL, rc, &drv);
    CHECK(win != NULL);
    tinyWindowPresent(win);
    CHECK_EQ_INT(tinyDisplayBackendGetError(win, NULL), TINY_DISPLAY_ERR_NO_FRAME);
    CHECK_EQ_INT(tinyWindowShouldClose(win), 1);
    CHECK_EQ_INT(cap.present_calls, 0);
    tinyDestroyWindow(win);
    CHECK_EQ_INT(cap.close_calls, 1);

    /* wrong-sized framebuffer attached later */
    memset(&cap, 0, sizeof(cap));
    drv = capture_descriptor(&cap, 8, 8);
    win = tinyCreateWindow(tinyGetDisplayBackend(), 8, 8, NULL, rc, &drv);
    rc->frame_buffer = createFrameBuffer(16, 8);
    tinyWindowPresent(win);
    CHECK_EQ_INT(tinyDisplayBackendGetError(win, NULL), TINY_DISPLAY_ERR_DIMENSIONS);
    CHECK_EQ_INT(cap.present_calls, 0);
    tinyDestroyWindow(win);
    destroyContext(rc);
}

static int g_minimal_presents;
static int minimal_present(void* ctx, const frameBuffer* fb) {
    (void)ctx; (void)fb;
    g_minimal_presents++;
    return 0;
}

static void test_driver_without_open_close(void) {
    static const tinyDisplayDriverOps minimal = { "minimal", NULL, minimal_present, NULL };
    tinyDisplayDriver drv = { &minimal, NULL, 4, 4, 0, 0 };
    renderContext* rc = make_rc(4, 4);
    g_minimal_presents = 0;
    tinyWindow* win = tinyCreateWindow(tinyGetDisplayBackend(), 4, 4, NULL, rc, &drv);
    CHECK(win != NULL);
    tinyWindowSwapBuffers(win);
    tinyWindowPresent(win);
    tinyWindowPresent(win);
    CHECK_EQ_INT(g_minimal_presents, 2);
    tinyDestroyWindow(win);
    free_rc(rc);
}

static void test_error_strings(void) {
    CHECK(strcmp(tinyDisplayErrorString(TINY_DISPLAY_OK), "ok") == 0);
    for (int c = TINY_DISPLAY_ERR_NOMEM; c < 0; c++) {
        CHECK(strcmp(tinyDisplayErrorString(c), "unknown error") != 0);
    }
    CHECK(strcmp(tinyDisplayErrorString(12345), "unknown error") == 0);
}

void run_display_backend_tests(void) {
    RUN(test_known_pixels_reach_driver);
    RUN(test_clearing_and_repeated_frames);
    RUN(test_events_processed_on_present);
    RUN(test_invalid_init);
    RUN(test_present_failure_latches_and_closes);
    RUN(test_missing_or_resized_framebuffer);
    RUN(test_driver_without_open_close);
    RUN(test_error_strings);
}
