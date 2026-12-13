/*
 * Portable display backend: forwards finished RGB565 frames to an injected
 * tinyDisplayDriver. No SDK, OS or desktop dependency. See display_backend.h
 * for the full contract.
 */
#include "../../display_backend.h"
#include "../../graphics.h"
#include "../events.h"
#include <stdlib.h>

typedef struct {
    tinyDisplayDriver driver;   /* copy of the caller's descriptor */
    int opened;                 /* ops->close is owed */
    int error;                  /* first latched TINY_DISPLAY_ERR_* */
    int driver_code;            /* raw driver return value for that error */
    unsigned long frames;       /* frames accepted by the driver */
} DisplayBackendData;

static const tinyWindowBackend g_display_backend;

static DisplayBackendData* display_data(const tinyWindow* win) {
    if (!win || win->backend != &g_display_backend) return NULL;
    return (DisplayBackendData*)win->backend_data;
}

static void display_latch(DisplayBackendData* bd, tinyWindow* win, int err, int driver_code) {
    if (bd->error == TINY_DISPLAY_OK) {
        bd->error = err;
        bd->driver_code = driver_code;
    }
    win->is_open = 0;
}

static int display_backend_init(tinyWindow* win, int width, int height, const char* title, void* user_data) {
    (void)title;
    tinyDisplayDriver* drv = (tinyDisplayDriver*)user_data;
    if (!win || !drv) return 0;
    drv->init_error = TINY_DISPLAY_OK;
    drv->init_driver_code = 0;

    if (!drv->ops || !drv->ops->present) {
        drv->init_error = TINY_DISPLAY_ERR_INVALID;
        return 0;
    }
    if (width <= 0 || height <= 0 || width != drv->width || height != drv->height) {
        drv->init_error = TINY_DISPLAY_ERR_DIMENSIONS;
        return 0;
    }
    if (win->rc && win->rc->frame_buffer) {
        const frameBuffer* fb = win->rc->frame_buffer;
        if (fb->width != width || fb->height != height || !fb->buffer) {
            drv->init_error = TINY_DISPLAY_ERR_DIMENSIONS;
            return 0;
        }
    }

    DisplayBackendData* bd = (DisplayBackendData*)calloc(1, sizeof(*bd));
    if (!bd) {
        drv->init_error = TINY_DISPLAY_ERR_NOMEM;
        return 0;
    }
    bd->driver = *drv;

    if (drv->ops->open) {
        int rc = drv->ops->open(drv->ctx, width, height);
        if (rc != 0) {
            /* open must clean up after itself; close is NOT owed. */
            drv->init_error = TINY_DISPLAY_ERR_OPEN;
            drv->init_driver_code = rc;
            free(bd);
            return 0;
        }
    }
    bd->opened = 1;
    win->backend_data = bd;
    win->is_open = 1;
    return 1;
}

static int display_backend_should_close(tinyWindow* win) {
    return win ? !win->is_open : 1;
}

static void display_backend_poll_events(tinyWindow* win) {
    if (win && win->rc && win->rc->event_handler.f) {
        processEvents(win->rc);
    }
}

static void display_backend_swap_buffers(tinyWindow* win) {
    (void)win; /* present_frame is already synchronous */
}

static void display_backend_present_frame(tinyWindow* win, frameBuffer* fb) {
    DisplayBackendData* bd = display_data(win);
    if (!bd) return;

    if (!fb || !fb->buffer) {
        display_latch(bd, win, TINY_DISPLAY_ERR_NO_FRAME, 0);
    } else if (fb->width != bd->driver.width || fb->height != bd->driver.height) {
        display_latch(bd, win, TINY_DISPLAY_ERR_DIMENSIONS, 0);
    } else if (win->is_open && bd->error == TINY_DISPLAY_OK) {
        int rc = bd->driver.ops->present(bd->driver.ctx, fb);
        if (rc != 0) {
            display_latch(bd, win, TINY_DISPLAY_ERR_PRESENT, rc);
        } else {
            bd->frames++;
        }
    }

    if (win->rc && win->rc->event_handler.f) {
        processEvents(win->rc);
    }
    if (fb && fb->buffer) {
        flushPixelBuffer(fb->buffer, fb->width, fb->height);
        if (fb->depth_buffer) {
            flushDepthBuffer(fb->depth_buffer, fb->width, fb->height);
        }
    }
    if (win->rc && win->rc->scene_context) {
        flushSceneContext(win->rc->scene_context);
    }
}

static void display_backend_destroy(tinyWindow* win) {
    if (!win) return;
    DisplayBackendData* bd = display_data(win);
    if (bd) {
        if (bd->opened && bd->driver.ops->close) {
            bd->driver.ops->close(bd->driver.ctx);
        }
        bd->opened = 0;
        free(bd);
        win->backend_data = NULL;
    }
    win->is_open = 0;
}

static const tinyWindowBackend g_display_backend = {
    .name = "Display driver",
    .init = display_backend_init,
    .should_close = display_backend_should_close,
    .poll_events = display_backend_poll_events,
    .swap_buffers = display_backend_swap_buffers,
    .present_frame = display_backend_present_frame,
    .destroy = display_backend_destroy
};

const tinyWindowBackend* tinyGetDisplayBackend(void) {
    return &g_display_backend;
}

int tinyDisplayBackendGetError(const tinyWindow* win, int* driver_code) {
    const DisplayBackendData* bd = display_data(win);
    if (driver_code) *driver_code = bd ? bd->driver_code : 0;
    return bd ? bd->error : TINY_DISPLAY_ERR_INVALID;
}

unsigned long tinyDisplayBackendFrameCount(const tinyWindow* win) {
    const DisplayBackendData* bd = display_data(win);
    return bd ? bd->frames : 0;
}

const char* tinyDisplayErrorString(int code) {
    switch (code) {
    case TINY_DISPLAY_OK:             return "ok";
    case TINY_DISPLAY_ERR_INVALID:    return "invalid window or driver descriptor";
    case TINY_DISPLAY_ERR_DIMENSIONS: return "window, driver and frameBuffer sizes disagree";
    case TINY_DISPLAY_ERR_OPEN:       return "driver open failed";
    case TINY_DISPLAY_ERR_PRESENT:    return "driver present failed";
    case TINY_DISPLAY_ERR_NO_FRAME:   return "no frameBuffer to present";
    case TINY_DISPLAY_ERR_NOMEM:      return "out of memory";
    default:                          return "unknown error";
    }
}
