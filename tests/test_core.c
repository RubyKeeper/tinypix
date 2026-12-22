#define _POSIX_C_SOURCE 200809L
#undef NDEBUG
#include "app_state.h"
#include "core/crop_geom.h"
#include "core/fonts.h"
#include "core/history.h"
#include "core/image_io.h"
#include "core/image_ops.h"
#include "core/recent.h"

#include <assert.h>
#include <glib/gstdio.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static uint32_t get_pixel(cairo_surface_t *s, int x, int y) {
    cairo_surface_flush(s);
    int stride = cairo_image_surface_get_stride(s);
    const uint8_t *data = cairo_image_surface_get_data(s);
    return ((const uint32_t *)(data + y * stride))[x];
}

static void set_pixel(cairo_surface_t *s, int x, int y, uint32_t argb) {
    cairo_surface_flush(s);
    int stride = cairo_image_surface_get_stride(s);
    uint8_t *data = cairo_image_surface_get_data(s);
    ((uint32_t *)(data + y * stride))[x] = argb;
    cairo_surface_mark_dirty(s);
}

static int g_freed_snapshots = 0;

static void count_free(gpointer p) {
    g_freed_snapshots++;
    g_free(p);
}

static void test_history(void) {
    g_freed_snapshots = 0;
    HistoryStack *h = history_new(count_free);
    assert(!history_can_undo(h));
    assert(!history_can_redo(h));
    assert(history_undo(h, g_strdup("cur")) == NULL);
    assert(g_freed_snapshots == 1);

    for (int i = 0; i < HISTORY_MAX_STEPS + 5; i++) {
        history_push(h, g_strdup_printf("s%d", i));
    }
    assert(history_can_undo(h));
    assert(!history_can_redo(h));
    /* 5 oldest snapshots were evicted on overflow */
    assert(g_freed_snapshots == 1 + 5);

    char *cur = g_strdup("latest");
    char *u1 = (char *)history_undo(h, cur);
    assert(strcmp(u1, "s14") == 0);
    assert(history_can_redo(h));

    char *r1 = (char *)history_redo(h, u1);
    assert(strcmp(r1, "latest") == 0);
    g_free(r1);

    /* Pushing clears redo stack */
    u1 = (char *)history_undo(h, g_strdup("cur2"));
    assert(history_can_redo(h));
    history_push(h, u1);
    assert(!history_can_redo(h));

    history_free(h);
    assert(g_freed_snapshots == 1 + 5 + 1 + HISTORY_MAX_STEPS);
    printf("[OK] test_history\n");
}

static cairo_surface_t *naive_blur_ref(cairo_surface_t *src, int rx, int ry, int rw, int rh, int rad) {
    cairo_surface_t *dst = image_ops_clone(src);
    cairo_surface_flush(dst);
    int img_w = cairo_image_surface_get_width(dst);
    int img_h = cairo_image_surface_get_height(dst);
    int stride = cairo_image_surface_get_stride(dst);
    uint8_t *data = cairo_image_surface_get_data(dst);
    uint32_t *tmp = g_new(uint32_t, (gsize)rw * (gsize)rh);

    for (int pass = 0; pass < 2; pass++) {
        for (int y = 0; y < rh; y++) {
            int iy = ry + y;
            int y0 = MAX(0, iy - rad);
            int y1 = MIN(img_h - 1, iy + rad);
            for (int x = 0; x < rw; x++) {
                int ix = rx + x;
                int x0 = MAX(0, ix - rad);
                int x1 = MIN(img_w - 1, ix + rad);
                uint64_t sa = 0, sr = 0, sg = 0, sb = 0, cnt = 0;
                if (pass == 0) {
                    const uint32_t *row = (const uint32_t *)(data + iy * stride);
                    for (int kx = x0; kx <= x1; kx++) {
                        uint32_t p = row[kx];
                        sa += (p >> 24) & 0xff;
                        sr += (p >> 16) & 0xff;
                        sg += (p >> 8) & 0xff;
                        sb += p & 0xff;
                        cnt++;
                    }
                } else {
                    for (int ky = y0; ky <= y1; ky++) {
                        uint32_t p = ((const uint32_t *)(data + ky * stride))[ix];
                        sa += (p >> 24) & 0xff;
                        sr += (p >> 16) & 0xff;
                        sg += (p >> 8) & 0xff;
                        sb += p & 0xff;
                        cnt++;
                    }
                }
                tmp[y * rw + x] = (((uint32_t)(sa / cnt)) << 24) |
                                  (((uint32_t)(sr / cnt)) << 16) |
                                  (((uint32_t)(sg / cnt)) << 8) |
                                  ((uint32_t)(sb / cnt));
            }
        }
        for (int y = 0; y < rh; y++) {
            uint32_t *row = (uint32_t *)(data + (ry + y) * stride);
            for (int x = 0; x < rw; x++) {
                row[rx + x] = tmp[y * rw + x];
            }
        }
    }
    g_free(tmp);
    cairo_surface_mark_dirty(dst);
    return dst;
}

static void test_image_ops(void) {
    assert(image_ops_create_solid(0, 10, (GdkRGBA){1, 1, 1, 1}) == NULL);
    assert(image_ops_create_solid(10, -1, (GdkRGBA){1, 1, 1, 1}) == NULL);

    cairo_surface_t *s = image_ops_create_solid(4, 3, (GdkRGBA){1.0, 0.0, 0.0, 1.0});
    assert(s != NULL);
    assert(get_pixel(s, 0, 0) == 0xffff0000u);
    assert(get_pixel(s, 3, 2) == 0xffff0000u);

    set_pixel(s, 0, 0, 0xff00ff00u); /* top-left green */
    set_pixel(s, 3, 2, 0xff0000ffu); /* bottom-right blue */

    /* Flip horizontal & vertical */
    cairo_surface_t *fh = image_ops_flip(s, true);
    assert(get_pixel(fh, 3, 0) == 0xff00ff00u);
    assert(get_pixel(fh, 0, 2) == 0xff0000ffu);
    cairo_surface_destroy(fh);

    cairo_surface_t *fv = image_ops_flip(s, false);
    assert(get_pixel(fv, 0, 2) == 0xff00ff00u);
    assert(get_pixel(fv, 3, 0) == 0xff0000ffu);
    cairo_surface_destroy(fv);

    /* Rotate 90 CW & CCW: 4x3 -> 3x4 */
    cairo_surface_t *rcw = image_ops_rotate_90(s, true);
    assert(cairo_image_surface_get_width(rcw) == 3);
    assert(cairo_image_surface_get_height(rcw) == 4);
    assert(get_pixel(rcw, 2, 0) == 0xff00ff00u);
    assert(get_pixel(rcw, 0, 3) == 0xff0000ffu);
    cairo_surface_t *rccw = image_ops_rotate_90(rcw, false);
    assert(cairo_image_surface_get_width(rccw) == 4);
    assert(cairo_image_surface_get_height(rccw) == 3);
    assert(get_pixel(rccw, 0, 0) == 0xff00ff00u);
    assert(get_pixel(rccw, 3, 2) == 0xff0000ffu);
    cairo_surface_destroy(rccw);
    cairo_surface_destroy(rcw);

    /* Canvas size: expand 4x3 to 6x5 with offset (1,1) on black bg */
    cairo_surface_t *csz = image_ops_canvas_size(s, 6, 5, 1, 1, (GdkRGBA){0.0, 0.0, 0.0, 1.0});
    assert(csz != NULL);
    assert(cairo_image_surface_get_width(csz) == 6);
    assert(cairo_image_surface_get_height(csz) == 5);
    assert(get_pixel(csz, 0, 0) == 0xff000000u);
    assert(get_pixel(csz, 1, 1) == 0xff00ff00u);
    assert(get_pixel(csz, 4, 3) == 0xff0000ffu);
    cairo_surface_destroy(csz);

    /* Canvas size: background fills margins only, preserving source transparency */
    cairo_surface_t *trans = image_ops_create_solid(2, 2, (GdkRGBA){0.0, 0.0, 0.0, 0.0});
    cairo_surface_t *tcsz = image_ops_canvas_size(trans, 4, 4, 1, 1, (GdkRGBA){1.0, 1.0, 1.0, 1.0});
    assert(tcsz != NULL);
    assert(get_pixel(tcsz, 0, 0) == 0xffffffffu); /* margin is white */
    assert(get_pixel(tcsz, 1, 1) == 0x00000000u); /* interior stays transparent */
    assert(get_pixel(tcsz, 2, 2) == 0x00000000u);
    assert(get_pixel(tcsz, 3, 3) == 0xffffffffu); /* margin is white */
    cairo_surface_destroy(tcsz);
    cairo_surface_destroy(trans);

    /* Crop */
    cairo_surface_t *crp = image_ops_crop(s, 2, 1, 2, 2);
    assert(cairo_image_surface_get_width(crp) == 2);
    assert(cairo_image_surface_get_height(crp) == 2);
    assert(get_pixel(crp, 1, 1) == 0xff0000ffu);
    cairo_surface_destroy(crp);

    /* Resize: CAIRO_EXTEND_PAD — края не смешиваются с прозрачностью за границей */
    cairo_surface_t *red = image_ops_create_solid(5, 4, (GdkRGBA){1.0, 0.0, 0.0, 1.0});
    cairo_surface_t *rsz = image_ops_resize(red, 13, 9);
    assert(cairo_image_surface_get_width(rsz) == 13);
    assert(cairo_image_surface_get_height(rsz) == 9);
    for (int y = 0; y < 9; y++) {
        for (int x = 0; x < 13; x++) {
            assert(get_pixel(rsz, x, y) == 0xffff0000u);
        }
    }
    cairo_surface_destroy(rsz);
    cairo_surface_destroy(red);

    /* Color adjust: invert, high-contrast + grayscale clamping, premultiplied alpha */
    ColorAdjustParams cap = { .invert = true };
    cairo_surface_t *inv = image_ops_color_adjust(s, &cap);
    assert(get_pixel(inv, 0, 0) == 0xffff00ffu); /* green -> magenta */
    cairo_surface_destroy(inv);

    cairo_surface_t *pure_red = image_ops_create_solid(2, 2, (GdkRGBA){1.0, 0.0, 0.0, 1.0});
    ColorAdjustParams hc_gray = { .contrast = 1.0, .grayscale = true };
    cairo_surface_t *gray_red = image_ops_color_adjust(pure_red, &hc_gray);
    uint32_t gr_px = get_pixel(gray_red, 0, 0);
    uint8_t gr_r = (uint8_t)((gr_px >> 16) & 0xff);
    uint8_t gr_g = (uint8_t)((gr_px >> 8) & 0xff);
    uint8_t gr_b = (uint8_t)(gr_px & 0xff);
    /* BT.709 luma of clamped (1,0,0) is 0.2126 * 255 ≈ 54 (not 0 from unclamped negative channels) */
    assert(gr_r == gr_g && gr_g == gr_b && gr_r >= 50 && gr_r <= 58);
    /* Color adjust: saturation -1.0 matches grayscale on opaque red */
    ColorAdjustParams desat = { .saturation = -1.0 };
    cairo_surface_t *ds_red = image_ops_color_adjust(pure_red, &desat);
    assert(get_pixel(ds_red, 0, 0) == gr_px);
    cairo_surface_destroy(ds_red);

    /* Color adjust: LUT fast path (brightness + contrast + invert) */
    ColorAdjustParams bc_inv = { .brightness = 0.5, .contrast = 0.0, .invert = true };
    cairo_surface_t *bci = image_ops_color_adjust(pure_red, &bc_inv);
    /* (1,0,0) + 0.5 -> (1, 0.5, 0.5) -> invert -> (0, 0.5, 0.5) */
    uint32_t bci_px = get_pixel(bci, 0, 0);
    assert(((bci_px >> 16) & 0xff) == 0);
    assert(((bci_px >> 8) & 0xff) >= 126 && ((bci_px >> 8) & 0xff) <= 129);
    assert((bci_px & 0xff) >= 126 && (bci_px & 0xff) <= 129);
    cairo_surface_destroy(bci);

    cairo_surface_destroy(gray_red);
    cairo_surface_destroy(pure_red);

    cairo_surface_t *semi = image_ops_create_solid(2, 2, (GdkRGBA){1.0, 0.0, 0.0, 0.5});
    cairo_surface_t *semi_inv = image_ops_color_adjust(semi, &cap);
    uint32_t si_px = get_pixel(semi_inv, 0, 0);
    assert(((si_px >> 24) & 0xff) > 120 && ((si_px >> 24) & 0xff) < 135);
    assert(((si_px >> 16) & 0xff) == 0);
    assert(((si_px >> 8) & 0xff) > 120);
    cairo_surface_destroy(semi_inv);
    cairo_surface_destroy(semi);

    /* Pixelate */
    cairo_surface_t *pix = image_ops_pixelate_rect(s, 0, 0, 2, 2, 2);
    uint32_t p00 = get_pixel(pix, 0, 0);
    assert(p00 == get_pixel(pix, 1, 0));
    assert(p00 == get_pixel(pix, 0, 1));
    assert(p00 == get_pixel(pix, 1, 1));
    assert(get_pixel(pix, 3, 2) == 0xff0000ffu);
    cairo_surface_destroy(pix);

    assert(image_ops_resize(NULL, 10, 10) == NULL);
    assert(image_ops_resize(s, 0, 10) == NULL);
    assert(image_ops_resize(s, 10, -5) == NULL);

    /* Blur matches reference bit-for-bit on varied data */
    cairo_surface_t *pat = image_ops_create_solid(17, 13, (GdkRGBA){0.2, 0.4, 0.6, 1.0});
    for (int y = 0; y < 13; y++) {
        for (int x = 0; x < 17; x++) {
            uint32_t c = 0xff000000u |
                         ((uint32_t)((x * 37 + y * 13) & 0xff) << 16) |
                         ((uint32_t)((x * 19 + y * 53) & 0xff) << 8) |
                         ((uint32_t)((x * 7 + y * 29) & 0xff));
            set_pixel(pat, x, y, c);
        }
    }
    cairo_surface_t *b_fast = image_ops_blur_rect(pat, 2, 1, 13, 10, 4);
    cairo_surface_t *b_ref  = naive_blur_ref(pat, 2, 1, 13, 10, 4);
    for (int y = 0; y < 13; y++) {
        for (int x = 0; x < 17; x++) {
            assert(get_pixel(b_fast, x, y) == get_pixel(b_ref, x, y));
        }
    }
    cairo_surface_destroy(b_fast);
    cairo_surface_destroy(b_ref);

    /* Blur with radius larger than image dimensions & out-of-bounds rects */
    cairo_surface_t *b_huge = image_ops_blur_rect(pat, -5, -5, 30, 30, 48);
    cairo_surface_t *b_huge_ref = naive_blur_ref(pat, 0, 0, 17, 13, 48);
    for (int y = 0; y < 13; y++) {
        for (int x = 0; x < 17; x++) {
            assert(get_pixel(b_huge, x, y) == get_pixel(b_huge_ref, x, y));
        }
    }
    cairo_surface_destroy(b_huge);
    cairo_surface_destroy(b_huge_ref);

    cairo_surface_t *oob_blur = image_ops_blur_rect(pat, 100, 100, 10, 10, 4);
    assert(oob_blur != NULL && get_pixel(oob_blur, 0, 0) == get_pixel(pat, 0, 0));
    cairo_surface_destroy(oob_blur);

    cairo_surface_t *oob_pix = image_ops_pixelate_rect(pat, 100, 100, 10, 10, 4);
    assert(oob_pix != NULL && get_pixel(oob_pix, 0, 0) == get_pixel(pat, 0, 0));
    cairo_surface_destroy(oob_pix);

    /* Shape rendering smoke test */
    cairo_surface_t *canvas = image_ops_create_solid(64, 64, (GdkRGBA){0.0, 0.0, 0.0, 1.0});
    cairo_t *cr = cairo_create(canvas);
    GdkRGBA white = { 1.0, 1.0, 1.0, 1.0 };
    image_ops_render_shape(cr, DRAW_LINE, 4, 4, 60, 4, white, 2.0, false);
    image_ops_render_shape(cr, DRAW_ARROW, 4, 16, 60, 16, white, 3.0, false);
    image_ops_render_shape(cr, DRAW_RECT, 8, 24, 24, 40, white, 2.0, true);
    image_ops_render_shape(cr, DRAW_RECT, 28, 24, 44, 40, white, 2.0, false);
    image_ops_render_shape(cr, DRAW_ELLIPSE, 8, 44, 24, 60, white, 2.0, true);
    image_ops_render_shape(cr, DRAW_ELLIPSE, 28, 44, 44, 60, white, 2.0, false);
    cairo_destroy(cr);
    assert(get_pixel(canvas, 16, 32) == 0xffffffffu); /* inside filled rect */
    assert(get_pixel(canvas, 16, 52) == 0xffffffffu); /* inside filled ellipse */
    cairo_surface_destroy(canvas);

    cairo_surface_destroy(pat);
    cairo_surface_destroy(s);
    printf("[OK] test_image_ops\n");
}

static void test_image_io(const char *tmpdir) {
    assert(strcmp(image_io_save_format("a.PNG"), "png") == 0);
    assert(strcmp(image_io_save_format("a.jpeg"), "jpeg") == 0);
    assert(strcmp(image_io_save_format("a.jpg"), "jpeg") == 0);
    assert(strcmp(image_io_save_format("a.webp"), "webp") == 0);
    assert(strcmp(image_io_save_format("a.bmp"), "bmp") == 0);
    assert(image_io_save_format("a.gif") == NULL);
    assert(image_io_save_format("noext") == NULL);

    bool appended = false;
    char *p = image_io_path_with_extension("/x/report.v2", "png", &appended);
    assert(strcmp(p, "/x/report.v2.png") == 0 && appended);
    g_free(p);
    p = image_io_path_with_extension("/x/photo", "jpg", &appended);
    assert(strcmp(p, "/x/photo.jpg") == 0 && appended);
    g_free(p);
    p = image_io_path_with_extension("/x/photo.JPEG", "png", &appended);
    assert(strcmp(p, "/x/photo.JPEG") == 0 && !appended);
    g_free(p);
    p = image_io_path_with_extension("/x/anim.gif", "webp", &appended);
    assert(strcmp(p, "/x/anim.gif.webp") == 0 && appended);
    g_free(p);
    p = image_io_path_with_extension("/x/.hidden", "bmp", NULL);
    assert(strcmp(p, "/x/.hidden.bmp") == 0);
    g_free(p);

    cairo_surface_t *img = image_ops_create_solid(16, 12, (GdkRGBA){0.0, 0.5, 1.0, 0.5});
    assert(image_io_surface_has_alpha(img));

    /* RGB24 surface has no alpha channel */
    cairo_surface_t *rgb24 = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 4, 4);
    assert(!image_io_surface_has_alpha(rgb24));
    cairo_surface_destroy(rgb24);

    GError *err = NULL;
    assert(image_io_load(NULL, &err) == NULL && err != NULL);
    g_clear_error(&err);

    char *png_path = g_build_filename(tmpdir, "out.png", NULL);
    char *webp_path = g_build_filename(tmpdir, "out.webp", NULL);
    char *webp_lossy = g_build_filename(tmpdir, "out_lossy.webp", NULL);
    char *jpg_path = g_build_filename(tmpdir, "out.jpg", NULL);
    char *bmp_path = g_build_filename(tmpdir, "out.bmp", NULL);
    char *gif_path = g_build_filename(tmpdir, "out.gif", NULL);

    assert(image_io_save(img, png_path, 90, &err));
    assert(err == NULL);
    cairo_surface_t *loaded_png = image_io_load(png_path, &err);
    assert(loaded_png != NULL && err == NULL);
    assert(image_io_surface_has_alpha(loaded_png));
    cairo_surface_destroy(loaded_png);

    assert(image_io_save(img, webp_path, 100, &err));
    assert(err == NULL);
    cairo_surface_t *loaded_webp = image_io_load(webp_path, &err);
    assert(loaded_webp != NULL && err == NULL);
    assert(cairo_image_surface_get_width(loaded_webp) == 16);
    assert(cairo_image_surface_get_height(loaded_webp) == 12);
    cairo_surface_destroy(loaded_webp);

    assert(image_io_save(img, webp_lossy, 80, &err));
    assert(err == NULL);
    cairo_surface_t *loaded_webp_lossy = image_io_load(webp_lossy, &err);
    assert(loaded_webp_lossy != NULL && err == NULL);
    cairo_surface_destroy(loaded_webp_lossy);

    assert(image_io_save(img, jpg_path, 92, &err));
    assert(err == NULL);
    cairo_surface_t *loaded_jpg = image_io_load(jpg_path, &err);
    assert(loaded_jpg != NULL && err == NULL);
    assert(!image_io_surface_has_alpha(loaded_jpg));
    cairo_surface_destroy(loaded_jpg);

    assert(image_io_save(img, bmp_path, 90, &err));
    assert(err == NULL);
    cairo_surface_t *loaded_bmp = image_io_load(bmp_path, &err);
    assert(loaded_bmp != NULL && err == NULL);
    assert(cairo_image_surface_get_width(loaded_bmp) == 16);
    assert(cairo_image_surface_get_height(loaded_bmp) == 12);
    cairo_surface_destroy(loaded_bmp);

    assert(!image_io_save(img, gif_path, 90, &err));
    assert(err != NULL);
    g_clear_error(&err);

    /* Nonexistent and corrupt files fail cleanly with GError */
    char *missing_path = g_build_filename(tmpdir, "does_not_exist.png", NULL);
    assert(image_io_load(missing_path, &err) == NULL && err != NULL);
    g_clear_error(&err);
    g_free(missing_path);

    char *bad_png = g_build_filename(tmpdir, "corrupt.png", NULL);
    char *bad_webp = g_build_filename(tmpdir, "corrupt.webp", NULL);
    assert(g_file_set_contents(bad_png, "not a png", 9, NULL));
    assert(g_file_set_contents(bad_webp, "not a webp", 10, NULL));
    assert(image_io_load(bad_png, &err) == NULL && err != NULL);
    g_clear_error(&err);
    assert(image_io_load(bad_webp, &err) == NULL && err != NULL);
    g_clear_error(&err);
    g_unlink(bad_png);
    g_unlink(bad_webp);
    g_free(bad_png);
    g_free(bad_webp);

    g_unlink(png_path);
    g_unlink(webp_path);
    g_unlink(webp_lossy);
    g_unlink(jpg_path);
    g_unlink(bmp_path);
    g_free(png_path);
    g_free(webp_path);
    g_free(webp_lossy);
    g_free(jpg_path);
    g_free(bmp_path);
    g_free(gif_path);
    cairo_surface_destroy(img);
    printf("[OK] test_image_io\n");
}

static void test_app_state(void) {
    AppState *st = app_state_new();
    assert(st != NULL);

    cairo_surface_t *img = image_ops_create_solid(100, 80, (GdkRGBA){1, 1, 1, 1});
    app_state_set_image(st, img, "/tmp/fake.png");
    assert(!st->modified);

    /* Text layers & MAX_TEXT_LAYERS limit */
    for (int i = 0; i < MAX_TEXT_LAYERS; i++) {
        int idx = app_state_add_layer(st, 10.0 + i, 20.0);
        assert(idx == i);
    }
    assert(app_state_add_layer(st, 0, 0) == -1);
    assert(st->layer_count == MAX_TEXT_LAYERS);

    app_state_clear_layers(st);
    assert(st->layer_count == 0);
    assert(st->active_layer == -1);

    /* Coalescing edits and undo/redo clean_rev restoration */
    int l0 = app_state_add_layer(st, 10.0, 20.0);
    assert(l0 == 0);
    app_state_checkpoint_edit(st, EDIT_TEXT);
    g_free(st->layers[0].content);
    st->layers[0].content = g_strdup("A");
    app_state_checkpoint_edit(st, EDIT_TEXT);
    g_free(st->layers[0].content);
    st->layers[0].content = g_strdup("AB");
    assert(st->modified);

    /* Flatten renders non-empty text onto a new surface */
    cairo_surface_t *flat = app_state_flatten(st);
    assert(flat != NULL);
    cairo_surface_destroy(flat);

    assert(app_state_undo(st));
    assert(text_layer_is_empty(&st->layers[0]));
    assert(!st->modified);

    assert(app_state_redo(st));
    assert(strcmp(st->layers[0].content, "AB") == 0);
    assert(st->modified);

    /* Saving mid-edit must break coalescing so further typing marks modified again */
    app_state_checkpoint_edit(st, EDIT_TEXT);
    g_free(st->layers[0].content);
    st->layers[0].content = g_strdup("ABC");
    app_state_mark_clean(st);
    assert(!st->modified);
    app_state_checkpoint_edit(st, EDIT_TEXT);
    g_free(st->layers[0].content);
    st->layers[0].content = g_strdup("ABCD");
    assert(st->modified);
    assert(app_state_undo(st));
    assert(strcmp(st->layers[0].content, "ABC") == 0);
    assert(!st->modified);

    /* Layer ordering & removal */
    int l1 = app_state_add_layer(st, 30.0, 40.0);
    assert(l1 == 1 && st->active_layer == 1);
    g_free(st->layers[1].content);
    st->layers[1].content = g_strdup("SECOND");
    assert(app_state_move_layer(st, 1, -1));
    assert(st->active_layer == 0);
    assert(strcmp(st->layers[0].content, "SECOND") == 0);
    assert(strcmp(st->layers[1].content, "ABC") == 0);
    app_state_remove_layer(st, 0);
    assert(st->layer_count == 1 && st->active_layer == 0);
    assert(strcmp(st->layers[0].content, "ABC") == 0);

    /* Layer transforms */
    app_state_layers_crop(st, 5, 10);
    assert(fabs(st->layers[0].x - 5.0) < 1e-6);
    assert(fabs(st->layers[0].y - 10.0) < 1e-6);

    app_state_layers_scale(st, 2.0, 2.0);
    assert(fabs(st->layers[0].x - 10.0) < 1e-6);
    assert(fabs(st->layers[0].y - 20.0) < 1e-6);

    /* Rotate CW then CCW restores layer coordinates */
    double orig_x = st->layers[0].x;
    double orig_y = st->layers[0].y;
    app_state_layers_rotate_90(st, true, 100, 80);
    app_state_layers_rotate_90(st, false, 80, 100);
    assert(fabs(st->layers[0].x - orig_x) < 1e-6);
    assert(fabs(st->layers[0].y - orig_y) < 1e-6);

    /* Flip H twice and V twice restores layer coordinates */
    app_state_layers_flip(st, true, 100, 80);
    app_state_layers_flip(st, true, 100, 80);
    app_state_layers_flip(st, false, 100, 80);
    app_state_layers_flip(st, false, 100, 80);
    assert(fabs(st->layers[0].x - orig_x) < 1e-6);
    assert(fabs(st->layers[0].y - orig_y) < 1e-6);

    app_state_remove_empty_layers(st);
    assert(st->layer_count == 1);

    /* New unnamed image starts modified with clean history */
    cairo_surface_t *blank = image_ops_create_solid(32, 32, (GdkRGBA){1, 1, 1, 1});
    app_state_set_new_image(st, blank);
    assert(st->filepath == NULL);
    assert(st->modified);
    assert(st->layer_count == 0);
    assert(!history_can_undo(st->history));

    app_state_free(st);
    printf("[OK] test_app_state\n");
}

static void test_image_layers(void) {
    AppState *st = app_state_new();
    assert(st != NULL);

    /* Base white canvas 100x80 */
    cairo_surface_t *bg = image_ops_create_solid(100, 80, (GdkRGBA){1.0, 1.0, 1.0, 1.0});
    app_state_set_image(st, bg, "/tmp/base.png");
    assert(!st->modified);

    /* Add red 20x10 layer (fits without scaling, centered at (40, 35)) */
    cairo_surface_t *red = image_ops_create_solid(20, 10, (GdkRGBA){1.0, 0.0, 0.0, 1.0});
    set_pixel(red, 15, 5, 0xff00ff00u); /* green marker in right half for crop/merge check */
    int i0 = app_state_add_img_layer(st, red);
    assert(i0 == 0);
    assert(st->img_layer_count == 1 && st->active_img_layer == 0);
    assert(st->modified);
    assert(fabs(st->img_layers[0].x - 40.0) < 1e-6);
    assert(fabs(st->img_layers[0].y - 35.0) < 1e-6);
    assert(fabs(st->img_layers[0].width - 20.0) < 1e-6);
    assert(fabs(st->img_layers[0].height - 10.0) < 1e-6);

    /* Oversized layer auto-fits into 85% of canvas while keeping full surface */
    cairo_surface_t *big = image_ops_create_solid(400, 200, (GdkRGBA){0.0, 0.0, 1.0, 1.0});
    int i1 = app_state_add_img_layer(st, big);
    assert(i1 == 1);
    assert(cairo_image_surface_get_width(st->img_layers[1].surface) == 400);
    assert(st->img_layers[1].width <= 85.0 + 1e-6);
    assert(st->img_layers[1].height <= 68.0 + 1e-6);

    /* Z-order swap & flatten check: select red (0) and move it above blue (1) */
    st->active_img_layer = 0;
    assert(app_state_move_img_layer(st, 0, 1));
    assert(st->active_img_layer == 1);
    cairo_surface_t *flat = app_state_flatten(st);
    assert(flat != NULL);
    /* Center pixel (45, 40) is covered by top red layer */
    assert(get_pixel(flat, 45, 40) == 0xffff0000u);
    /* Corner pixel (2, 2) stays white background */
    assert(get_pixel(flat, 2, 2) == 0xffffffffu);
    cairo_surface_destroy(flat);

    /* Hiding top layer reveals blue underneath and prevents merging */
    st->img_layers[1].visible = false;
    assert(!app_state_merge_img_layer(st, 1));
    assert(st->img_layer_count == 2);
    flat = app_state_flatten(st);
    assert(get_pixel(flat, 45, 40) == 0xff0000ffu);
    cairo_surface_destroy(flat);
    st->img_layers[1].visible = true;

    /* Opacity & nudge coalescing undo */
    app_state_checkpoint_edit(st, EDIT_LAYER_OPACITY);
    st->img_layers[1].opacity = 0.7;
    app_state_checkpoint_edit(st, EDIT_LAYER_OPACITY);
    st->img_layers[1].opacity = 0.5;
    assert(app_state_undo(st));
    assert(fabs(st->img_layers[1].opacity - 1.0) < 1e-6);
    assert(app_state_redo(st));
    assert(fabs(st->img_layers[1].opacity - 0.5) < 1e-6);
    st->img_layers[1].opacity = 1.0;

    double before_nudge_x = st->img_layers[1].x;
    app_state_checkpoint_edit(st, EDIT_LAYER_NUDGE);
    st->img_layers[1].x += 1.0;
    app_state_checkpoint_edit(st, EDIT_LAYER_NUDGE);
    st->img_layers[1].x += 1.0;
    assert(app_state_undo(st));
    assert(fabs(st->img_layers[1].x - before_nudge_x) < 1e-6);

    /* Crop layer: crop right half of red layer (x=50..60, y=35..45) */
    assert(app_state_crop_img_layer(st, 1, 50.0, 35.0, 10.0, 10.0));
    assert(cairo_image_surface_get_width(st->img_layers[1].surface) == 10);
    assert(cairo_image_surface_get_height(st->img_layers[1].surface) == 10);
    assert(fabs(st->img_layers[1].x - 50.0) < 1e-6);
    assert(fabs(st->img_layers[1].width - 10.0) < 1e-6);
    assert(get_pixel(st->img_layers[1].surface, 5, 5) == 0xff00ff00u);

    /* Rotate & flip layer */
    assert(app_state_rotate_img_layer(st, 0, true));
    assert(cairo_image_surface_get_width(st->img_layers[0].surface) == 200);
    assert(cairo_image_surface_get_height(st->img_layers[0].surface) == 400);
    assert(app_state_flip_img_layer(st, 0, true));

    /* Merge active layer into background & undo */
    assert(app_state_merge_img_layer(st, 1));
    assert(st->img_layer_count == 1);
    assert(get_pixel(st->image, 55, 40) == 0xff00ff00u);
    assert(app_state_undo(st));
    assert(st->img_layer_count == 2);
    assert(get_pixel(st->image, 55, 40) == 0xffffffffu);

    /* Canvas transforms update image layers too */
    double rx = st->img_layers[1].x;
    double ry = st->img_layers[1].y;
    app_state_layers_crop(st, 5, 10);
    assert(fabs(st->img_layers[1].x - (rx - 5.0)) < 1e-6);
    assert(fabs(st->img_layers[1].y - (ry - 10.0)) < 1e-6);

    app_state_layers_scale(st, 2.0, 2.0);
    assert(fabs(st->img_layers[1].width - 20.0) < 1e-6);
    assert(fabs(st->img_layers[1].height - 20.0) < 1e-6);

    double px = st->img_layers[1].x;
    double py = st->img_layers[1].y;
    app_state_layers_rotate_90(st, true, 200, 160);
    app_state_layers_rotate_90(st, false, 160, 200);
    assert(fabs(st->img_layers[1].x - px) < 1e-6);
    assert(fabs(st->img_layers[1].y - py) < 1e-6);

    app_state_layers_flip(st, true, 200, 160);
    app_state_layers_flip(st, true, 200, 160);
    app_state_layers_flip(st, false, 200, 160);
    app_state_layers_flip(st, false, 200, 160);
    assert(fabs(st->img_layers[1].x - px) < 1e-6);
    assert(fabs(st->img_layers[1].y - py) < 1e-6);

    /* MAX_IMAGE_LAYERS limit & ownership safety when full */
    app_state_clear_img_layers(st);
    for (int i = 0; i < MAX_IMAGE_LAYERS; i++) {
        cairo_surface_t *tmp = image_ops_create_solid(4, 4, (GdkRGBA){1, 0, 0, 1});
        assert(app_state_add_img_layer(st, tmp) == i);
    }
    cairo_surface_t *extra = image_ops_create_solid(4, 4, (GdkRGBA){0, 1, 0, 1});
    assert(app_state_add_img_layer(st, extra) == -1);
    cairo_surface_destroy(extra);

    app_state_free(st);
    printf("[OK] test_image_layers\n");
}

static void test_recent(const char *tmpdir, const char *cfgdir) {
    /* Reading before any save must not create config dir */
    char *tinypix_cfg = g_build_filename(cfgdir, "tinypix", NULL);
    GPtrArray *init_arr = recent_files_load();
    assert(init_arr->len == 0);
    assert(!g_file_test(tinypix_cfg, G_FILE_TEST_EXISTS));
    g_ptr_array_unref(init_arr);
    g_free(tinypix_cfg);

    char *f1 = g_build_filename(tmpdir, "one.png", NULL);
    char *f2 = g_build_filename(tmpdir, "two.png", NULL);
    assert(g_file_set_contents(f1, "x", 1, NULL));
    assert(g_file_set_contents(f2, "y", 1, NULL));

    recent_files_clear();
    recent_files_add(f1);
    recent_files_add(f2);
    recent_files_add(f1); /* deduplicate & move to front */

    GPtrArray *arr = recent_files_load();
    assert(arr->len == 2);
    assert(strcmp((const char *)g_ptr_array_index(arr, 0), f1) == 0);
    assert(strcmp((const char *)g_ptr_array_index(arr, 1), f2) == 0);
    g_ptr_array_unref(arr);

    recent_files_clear();
    arr = recent_files_load();
    assert(arr->len == 0);
    g_ptr_array_unref(arr);

    g_unlink(f1);
    g_unlink(f2);
    g_free(f1);
    g_free(f2);
    printf("[OK] test_recent\n");
}

static void test_crop_geom(void) {
    double x, y, w, h;

    /* Free aspect clamped to image right/bottom edge */
    crop_geom_apply_aspect(80.0, 60.0, 1, 1, 500.0, 500.0, 0.0, 100, 80, &x, &y, &w, &h);
    assert(fabs(x - 80.0) < 1e-6 && fabs(y - 60.0) < 1e-6);
    assert(fabs(w - 20.0) < 1e-6 && fabs(h - 20.0) < 1e-6);

    /* 1:1 dragging SE clamped by height */
    crop_geom_apply_aspect(10.0, 50.0, 1, 1, 80.0, 80.0, 1.0, 200, 80, &x, &y, &w, &h);
    assert(fabs(x - 10.0) < 1e-6 && fabs(y - 50.0) < 1e-6);
    assert(fabs(w - 30.0) < 1e-6 && fabs(h - 30.0) < 1e-6);

    /* 16:9 dragging NW from anchor (160, 90) */
    crop_geom_apply_aspect(160.0, 90.0, -1, -1, 160.0, 50.0, 16.0 / 9.0, 200, 120, &x, &y, &w, &h);
    assert(fabs(w - 160.0) < 1e-6 && fabs(h - 90.0) < 1e-6);
    assert(fabs(x - 0.0) < 1e-6 && fabs(y - 0.0) < 1e-6);

    /* 1:1 dragging East handle centers vertically */
    crop_geom_apply_aspect(20.0, 50.0, 1, 0, 40.0, 10.0, 1.0, 100, 100, &x, &y, &w, &h);
    assert(fabs(x - 20.0) < 1e-6 && fabs(y - 30.0) < 1e-6);
    assert(fabs(w - 40.0) < 1e-6 && fabs(h - 40.0) < 1e-6);

    /* Zero image size handled safely */
    crop_geom_apply_aspect(10.0, 10.0, 1, 1, 20.0, 20.0, 1.0, 0, 0, &x, &y, &w, &h);
    assert(w == 0.0 && h == 0.0);

    /* Refit existing 200x100 rect around its center to 1:1 -> 100x100 */
    x = 100.0; y = 100.0; w = 200.0; h = 100.0;
    crop_geom_refit_aspect(&x, &y, &w, &h, 1.0, 400, 300);
    assert(fabs(w - 100.0) < 1e-6 && fabs(h - 100.0) < 1e-6);
    assert(fabs(x - 150.0) < 1e-6 && fabs(y - 100.0) < 1e-6);

    /* Refit near border stays inside image bounds with requested aspect */
    x = 0.0; y = 0.0; w = 160.0; h = 160.0;
    crop_geom_refit_aspect(&x, &y, &w, &h, 16.0 / 9.0, 200, 200);
    assert(x >= 0.0 && y >= 0.0 && x + w <= 200.0 + 1e-6 && y + h <= 200.0 + 1e-6);
    assert(fabs((w / h) - (16.0 / 9.0)) < 1e-5);

    printf("[OK] test_crop_geom\n");
}

static void test_fonts(const char *tmpdir) {
    char *pdir = fonts_get_portable_dir();
    assert(pdir != NULL && g_str_has_suffix(pdir, "/fonts"));
    g_free(pdir);

    assert(!fonts_add_dir(NULL));
    assert(!fonts_add_dir("/nonexistent-tinypix-fonts-dir-xyz"));
    assert(fonts_add_dir(tmpdir));
    printf("[OK] test_fonts\n");
}

int main(void) {
    GError *err = NULL;
    char *tmpdir = g_dir_make_tmp("tinypix-test-XXXXXX", &err);
    assert(tmpdir != NULL && err == NULL);

    char *cfgdir = g_build_filename(tmpdir, "cfg", NULL);
    g_mkdir_with_parents(cfgdir, 0755);
    g_setenv("XDG_CONFIG_HOME", cfgdir, TRUE);

    test_history();
    test_image_ops();
    test_image_io(tmpdir);
    test_app_state();
    test_image_layers();
    test_recent(tmpdir, cfgdir);
    test_crop_geom();
    test_fonts(tmpdir);

    char *recent_ini = g_build_filename(cfgdir, "tinypix", "recent.ini", NULL);
    char *recent_dir = g_build_filename(cfgdir, "tinypix", NULL);
    g_unlink(recent_ini);
    g_rmdir(recent_dir);
    g_rmdir(cfgdir);
    g_rmdir(tmpdir);
    g_free(recent_ini);
    g_free(recent_dir);
    g_free(cfgdir);
    g_free(tmpdir);

    printf("All TinyPix tests passed!\n");
    return 0;
}
