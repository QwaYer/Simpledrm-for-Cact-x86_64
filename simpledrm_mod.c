/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Boot framebuffer KMS. fb_init and pat_enable_wc_for_framebuffer already
 * mapped the full pitch * height aperture at screen.base. Never alias it. */
#include "bootfb.h"
#include "drm_drv.h"
#include "klib.h"
static struct bootfb_info screen;

static const uint32_t formats[] = {
    DRM_FORMAT_XRGB8888, DRM_FORMAT_ARGB8888, DRM_FORMAT_BGRX8888,
};

static int load(struct drm_device *dev) {
    if (bootfb_get_info(&screen) || screen.width > UINT16_MAX - 160 ||
        screen.height > UINT16_MAX - 45) return -19;
    if (drm_mode_crtc_init(dev, 0, "boot-crtc") ||
        drm_mode_encoder_init(dev, 0, DRM_MODE_ENCODER_NONE, 1, 0) ||
        drm_mode_connector_init(dev, 0, DRM_MODE_CONNECTOR_Unknown, 1) ||
        drm_mode_plane_init(dev, 0, DRM_PLANE_TYPE_PRIMARY, 1, formats,
                            sizeof(formats) / sizeof(formats[0]), 0))
        return -12;
    struct drm_connector *conn = drm_connector_find(dev, 1);
    struct drm_encoder *enc = drm_encoder_find(dev, 1);
    struct drm_crtc *crtc = drm_crtc_find(dev, 1);
    if (!conn || !enc || !crtc) return -12;
    conn->status = DRM_MODE_CONNECTED;
    drm_connector_attach_encoder(conn, enc);
    drm_encoder_attach_crtc(enc, crtc);

    struct drm_display_mode mode = {
        .hdisplay = screen.width, .hsync_start = screen.width + 8,
        .hsync_end = screen.width + 16, .htotal = screen.width + 160,
        .vdisplay = screen.height, .vsync_start = screen.height + 4,
        .vsync_end = screen.height + 9, .vtotal = screen.height + 45,
        .vscan = 60, .type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED,
    };
    mode.clock = ((uint64_t)mode.htotal * mode.vtotal * 60 + 500) / 1000;
    snprintf(mode.name, sizeof(mode.name), "%ux%u", screen.width, screen.height);
    drm_connector_add_mode(conn, &mode);
    return conn->count_modes == 1 ? 0 : -12;
}

/* GEM pages need not be adjacent. Resolve them outside console_lock, then
 * serialize each short write with the console handoff. */
static int present(struct drm_framebuffer *fb) {
    if (!fb || !fb->obj || fb->modifier || fb->width != screen.width ||
        fb->height != screen.height || fb->pitch < screen.width * 4 ||
        ((fb->offset | fb->pitch) & 3) ||
        (uint64_t)fb->offset + (uint64_t)(screen.height - 1) * fb->pitch +
            screen.width * 4 > fb->obj->size)
        return -22;
    int bgrx = fb->format == DRM_FORMAT_BGRX8888;
    if (!bgrx && fb->format != DRM_FORMAT_XRGB8888 &&
        fb->format != DRM_FORMAT_ARGB8888) return -22;
    int native = !bgrx && screen.native_xrgb;
    for (uint32_t y = 0; y < screen.height; ++y) {
        uint32_t off = fb->offset + y * fb->pitch;
        uint8_t *dst = (uint8_t *)screen.base + (size_t)y * screen.pitch;
        for (uint32_t left = screen.width; left; ) {
            uint32_t n = (4096 - (off & 4095)) / 4;
            if (n > left) n = left;
            const uint32_t *src = drm_gem_vaddr(fb->obj, off);
            if (!src) return -12;
            if (!bootfb_begin_write()) return -13;
            if (native) {
                memcpy(dst, src, n * 4);
            } else {
                for (uint32_t i = 0; i < n; ++i) {
                    uint32_t rgb = bgrx ? __builtin_bswap32(src[i]) : src[i];
                    uint32_t pixel = fb_pack_color(rgb);
                    for (unsigned j = 0; j < screen.bytespp; ++j)
                        dst[i * screen.bytespp + j] = pixel >> (8 * j);
                }
            }
            bootfb_end_write();
            dst += n * screen.bytespp;
            off += n * 4;
            left -= n;
        }
    }
    __asm__ volatile ("sfence" ::: "memory");
    return 0; /* KMS queues FLIP_COMPLETE on successful return. */
}

static int set_config(struct drm_device *dev, struct drm_mode_set *set) {
    (void)dev;
    if (!set || !set->crtc) return -22;
    if (!set->fb) return 0;
    if (set->x || set->y || set->mode.hdisplay != screen.width ||
        set->mode.vdisplay != screen.height) return -22;
    return present(set->fb);
}

static int flip(struct drm_crtc *crtc, struct drm_framebuffer *fb,
                uint32_t flags, void *data) {
    (void)crtc;
    (void)flags;
    (void)data;
    return present(fb);
}

const drm_driver_ops_t cact_drm_fallback_ops = {
    .name = "simpledrm", .desc = "Boot framebuffer", .major = 1,
    .load = load, .set_config = set_config, .page_flip = flip,
};
