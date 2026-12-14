#include "fixtures.h"
#include <string.h>

/* ---- capture driver ---------------------------------------------------- */
static int cap_open(void* ctx, int w, int h) {
    CaptureDriver* c = (CaptureDriver*)ctx;
    c->open_calls++;
    c->open_w = w; c->open_h = h;
    return c->fail_open;
}

static int cap_present(void* ctx, const frameBuffer* fb) {
    CaptureDriver* c = (CaptureDriver*)ctx;
    c->present_calls++;
    if (c->fail_present_at && c->present_calls == c->fail_present_at) return c->fail_code;
    if (fb->width * fb->height > CAPTURE_MAX_PIXELS) return -999;
    c->last_w = fb->width; c->last_h = fb->height;
    for (int i = 0; i < fb->width * fb->height; i++) c->last[i] = fb->buffer[i].color.literal;
    return 0;
}

static void cap_close(void* ctx) {
    ((CaptureDriver*)ctx)->close_calls++;
}

static const tinyDisplayDriverOps g_capture_ops = {
    .name = "capture", .open = cap_open, .present = cap_present, .close = cap_close,
};

const tinyDisplayDriverOps* capture_ops(void) { return &g_capture_ops; }

tinyDisplayDriver capture_descriptor(CaptureDriver* cap, int w, int h) {
    tinyDisplayDriver d;
    memset(&d, 0, sizeof(d));
    d.ops = &g_capture_ops; d.ctx = cap; d.width = w; d.height = h;
    return d;
}

/* ---- fake transport ---------------------------------------------------- */
int fake_write(void* ctx, const uint8_t* bytes, size_t len) {
    FakeTransport* ft = (FakeTransport*)ctx;
    int n = ++ft->writes;
    if (ft->fail_at && n == ft->fail_at) return ft->fail_code ? ft->fail_code : 7;
    if (n > FAKE_MAX_WRITES || ft->used + len > FAKE_MAX_BYTES) return -1000;
    ft->off[n - 1] = ft->used;
    ft->len[n - 1] = len;
    memcpy(ft->bytes + ft->used, bytes, len);
    ft->used += len;
    return 0;
}

tinySsd1306Transport fake_transport(FakeTransport* ft) {
    tinySsd1306Transport t = { fake_write, ft };
    return t;
}

const uint8_t* fake_bytes(const FakeTransport* ft, int i) {
    return ft->bytes + ft->off[i];
}

/* ---- render helpers ---------------------------------------------------- */
renderContext* make_rc(int w, int h) {
    renderContext* rc = (renderContext*)calloc(1, sizeof(renderContext));
    if (!rc) return NULL;
    rc->frame_buffer = createFrameBuffer(w, h);
    rc->render_mode = FILLED;
    rc->scene_context = newSceneContext();
    initEventContext(rc);
    return rc;
}

void free_rc(renderContext* rc) { destroyContext(rc); }

void draw_scene(renderContext* rc, int frame) {
    Color white = { RGB565_WHITE };
    Color green = { RGB565_GREEN };
    renderHorizontalLine2D(rc, 0, 127, 0, white);           /* top border  */
    renderCircle2D(rc, (Point2){ .x = 32 + frame, .y = 32 }, 12, white);
    Point2 a = { .x = 80, .y = 10 }, b = { .x = 120, .y = 50 }, c = { .x = 70, .y = 55 };
    Point2* tri[3] = { &a, &b, &c };
    renderTriangle2D(rc, tri, green);
    renderLine2D(rc, (Point2){ .x = 0, .y = 63 }, (Point2){ .x = 127, .y = 40 }, white);
}
