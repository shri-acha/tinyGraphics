#pragma once
/*
 * Portable display backend for tinyGraphics.
 *
 * This backend implements the ordinary tinyWindowBackend vtable, so the
 * renderer and the tinyWindow* API are unchanged. The only new concept is a
 * *display driver*: a tiny, synchronous "here is a finished RGB565 frame"
 * interface. Any panel (SSD1306, an SPI TFT, a capture buffer in a unit test,
 * ...) can be plugged in by filling a tinyDisplayDriver and passing it as the
 * user_data argument of tinyCreateWindow():
 *
 *     tinyDisplayDriver drv = { .ops = &my_ops, .ctx = &my_state,
 *                               .width = 128, .height = 64 };
 *     tinyWindow* win = tinyCreateWindow(tinyGetDisplayBackend(), 128, 64,
 *                                        "oled", &rc, &drv);
 *
 * This header has no SDK, OS or desktop dependency.
 *
 * Contract (see README "Display drivers"):
 *  - init validates: driver non-NULL, ops->present non-NULL, window size > 0,
 *    window size == driver size, and (if the renderContext already owns a
 *    frameBuffer) frameBuffer size == window size. Then ops->open is called
 *    (optional). If anything fails, init returns 0, nothing is leaked, the
 *    driver is NOT closed (open either succeeded fully or cleaned up after
 *    itself), and tinyCreateWindow returns NULL.
 *  - tinyWindowPresent calls ops->present synchronously, exactly once, with
 *    the renderContext's frameBuffer. The driver must not keep the pointer
 *    after present returns. After the driver call the backend processes
 *    queued events and clears the colour buffer to 0 (black), the depth
 *    buffer to INT_MAX and the scene object count to 0 -- the same per-frame
 *    clearing every other built-in backend performs. Clearing happens on
 *    success AND on failure, so a stale frame is never re-sent.
 *  - If present fails (driver returns non-zero) or the frameBuffer is missing
 *    or has the wrong size, the error is latched, the window is marked
 *    closed (tinyWindowShouldClose returns 1) and the driver is not called
 *    again. The first error is kept. There is no retry inside the backend.
 *  - tinyDestroyWindow calls ops->close exactly once if ops->open succeeded
 *    (or if there is no ops->open), regardless of any earlier error.
 *  - The driver descriptor (and ctx) is copied/borrowed: the caller keeps
 *    ownership and must keep ctx alive until tinyDestroyWindow returns.
 */
#include <stddef.h>
#include "types.h"
#include "window.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Backend error codes (returned by tinyDisplayBackendGetError). */
#define TINY_DISPLAY_OK               0
#define TINY_DISPLAY_ERR_INVALID     -1  /* NULL window / not a display-backend window / bad descriptor */
#define TINY_DISPLAY_ERR_DIMENSIONS  -2  /* window, driver and frameBuffer sizes disagree or are <= 0 */
#define TINY_DISPLAY_ERR_OPEN        -3  /* ops->open failed (reported via tinyDisplayDriver.init_error) */
#define TINY_DISPLAY_ERR_PRESENT     -4  /* ops->present returned non-zero */
#define TINY_DISPLAY_ERR_NO_FRAME    -5  /* tinyWindowPresent without a frameBuffer */
#define TINY_DISPLAY_ERR_NOMEM       -6  /* backend state allocation failed */

typedef struct tinyDisplayDriverOps {
    const char* name;
    /* Optional. Bring the device up for a width x height frame.
     * Return 0 on success. On failure, release everything acquired so far. */
    int  (*open)(void* ctx, int width, int height);
    /* Required. Send one complete RGB565 frame (fb->width * fb->height pixels,
     * row-major, stride == width). Synchronous: the frame may be overwritten
     * as soon as this returns. Return 0 on success, any non-zero driver
     * specific code on failure. */
    int  (*present)(void* ctx, const frameBuffer* fb);
    /* Optional. Release the device. Called at most once, from destroy. */
    void (*close)(void* ctx);
} tinyDisplayDriverOps;

typedef struct tinyDisplayDriver {
    const tinyDisplayDriverOps* ops;
    void* ctx;      /* driver state, owned by the caller */
    int width;      /* native panel size in pixels */
    int height;
    /* Output, written by the backend's init: TINY_DISPLAY_OK or the reason
     * tinyCreateWindow returned NULL (the window itself is already freed). */
    int init_error;
    int init_driver_code; /* raw ops->open return value when init_error == TINY_DISPLAY_ERR_OPEN */
} tinyDisplayDriver;

/* The display backend vtable. */
const tinyWindowBackend* tinyGetDisplayBackend(void);

/*
 * Returns TINY_DISPLAY_OK or the first latched TINY_DISPLAY_ERR_* code.
 * If driver_code is non-NULL it receives the raw non-zero value returned by
 * the driver (or 0 when the error did not come from the driver).
 * Returns TINY_DISPLAY_ERR_INVALID for NULL or non-display windows.
 */
int tinyDisplayBackendGetError(const tinyWindow* win, int* driver_code);

/* Number of frames the driver accepted (present returned 0). */
unsigned long tinyDisplayBackendFrameCount(const tinyWindow* win);

/* Static, human readable name for a TINY_DISPLAY_* code. */
const char* tinyDisplayErrorString(int code);

#ifdef __cplusplus
}
#endif
