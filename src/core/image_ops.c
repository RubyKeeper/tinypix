#include "core/image_ops.h"
#include <math.h>
#include <stdint.h>

static cairo_surface_t *create_argb32_surface(int width, int height) {
    if (width <= 0 || height <= 0) return NULL;
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
    if (cairo_surface_status(s) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(s);
        return NULL;
    }
    return s;
}

cairo_surface_t *image_ops_create_solid(int width, int height, GdkRGBA bg) {
    cairo_surface_t *dst = create_argb32_surface(width, height);
    if (!dst) return NULL;
    cairo_t *cr = cairo_create(dst);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, bg.red, bg.green, bg.blue, bg.alpha);
    cairo_paint(cr);
    cairo_destroy(cr);
    return dst;
}

cairo_surface_t *image_ops_clone(cairo_surface_t *src) {
    if (!src) return NULL;
    int w = cairo_image_surface_get_width(src);
    int h = cairo_image_surface_get_height(src);
    cairo_surface_t *dst = create_argb32_surface(w, h);
    if (!dst) return NULL;
    cairo_t *cr = cairo_create(dst);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_surface(cr, src, 0, 0);
    cairo_paint(cr);
    cairo_destroy(cr);
    return dst;
}

cairo_surface_t *image_ops_resize(cairo_surface_t *src, int new_width, int new_height) {
    if (!src || new_width <= 0 || new_height <= 0) {
        return NULL;
    }

    int old_w = cairo_image_surface_get_width(src);
    int old_h = cairo_image_surface_get_height(src);
    if (old_w <= 0 || old_h <= 0) {
        return NULL;
    }

    cairo_surface_t *dst = create_argb32_surface(new_width, new_height);
    if (!dst) return NULL;
    cairo_t *cr = cairo_create(dst);

    cairo_scale(cr, (double)new_width / old_w, (double)new_height / old_h);
    cairo_set_source_surface(cr, src, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BEST);
    /* Без PAD фильтр смешивает крайние пиксели с прозрачностью за границей —
     * получается полупрозрачная каёмка (в JPEG — светлая рамка) */
    cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_PAD);
    cairo_paint(cr);

    cairo_destroy(cr);
    return dst;
}

cairo_surface_t *image_ops_canvas_size(cairo_surface_t *src, int new_width, int new_height,
                                       int offset_x, int offset_y, GdkRGBA bg) {
    if (!src || new_width <= 0 || new_height <= 0) {
        return NULL;
    }

    int src_w = cairo_image_surface_get_width(src);
    int src_h = cairo_image_surface_get_height(src);

    cairo_surface_t *dst = create_argb32_surface(new_width, new_height);
    if (!dst) return NULL;
    cairo_t *cr = cairo_create(dst);

    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, bg.red, bg.green, bg.blue, bg.alpha);
    cairo_paint(cr);

    /* Внутри области исходного изображения сохраняем его пиксели и прозрачность как есть;
     * bg заливает только добавленные поля */
    cairo_rectangle(cr, (double)offset_x, (double)offset_y, (double)src_w, (double)src_h);
    cairo_clip(cr);
    cairo_set_source_surface(cr, src, (double)offset_x, (double)offset_y);
    cairo_paint(cr);

    cairo_destroy(cr);
    return dst;
}

cairo_surface_t *image_ops_crop(cairo_surface_t *src, int x, int y, int width, int height) {
    if (!src || width <= 0 || height <= 0) {
        return NULL;
    }

    cairo_surface_t *dst = create_argb32_surface(width, height);
    if (!dst) return NULL;
    cairo_t *cr = cairo_create(dst);

    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_surface(cr, src, -x, -y);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
    cairo_paint(cr);

    cairo_destroy(cr);
    return dst;
}

cairo_surface_t *image_ops_rotate_90(cairo_surface_t *src, bool clockwise) {
    if (!src) return NULL;

    int w = cairo_image_surface_get_width(src);
    int h = cairo_image_surface_get_height(src);

    cairo_surface_t *dst = create_argb32_surface(h, w);
    if (!dst) return NULL;
    cairo_t *cr = cairo_create(dst);

    if (clockwise) {
        cairo_translate(cr, (double)h, 0.0);
        cairo_rotate(cr, G_PI_2);
    } else {
        cairo_translate(cr, 0.0, (double)w);
        cairo_rotate(cr, -G_PI_2);
    }

    cairo_set_source_surface(cr, src, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
    cairo_paint(cr);

    cairo_destroy(cr);
    return dst;
}

cairo_surface_t *image_ops_flip(cairo_surface_t *src, bool horizontal) {
    if (!src) return NULL;

    int w = cairo_image_surface_get_width(src);
    int h = cairo_image_surface_get_height(src);

    cairo_surface_t *dst = create_argb32_surface(w, h);
    if (!dst) return NULL;
    cairo_t *cr = cairo_create(dst);

    if (horizontal) {
        cairo_translate(cr, (double)w, 0.0);
        cairo_scale(cr, -1.0, 1.0);
    } else {
        cairo_translate(cr, 0.0, (double)h);
        cairo_scale(cr, 1.0, -1.0);
    }

    cairo_set_source_surface(cr, src, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
    cairo_paint(cr);

    cairo_destroy(cr);
    return dst;
}

cairo_surface_t *image_ops_color_adjust(cairo_surface_t *src, const ColorAdjustParams *params) {
    if (!src || !params) return NULL;

    cairo_surface_flush(src);
    int w = cairo_image_surface_get_width(src);
    int h = cairo_image_surface_get_height(src);
    int src_stride = cairo_image_surface_get_stride(src);
    const uint8_t *src_data = cairo_image_surface_get_data(src);
    if (!src_data || w <= 0 || h <= 0) return NULL;

    cairo_surface_t *dst = create_argb32_surface(w, h);
    if (!dst) return NULL;
    cairo_surface_flush(dst);
    int dst_stride = cairo_image_surface_get_stride(dst);
    uint8_t *dst_data = cairo_image_surface_get_data(dst);

    /* Контраст: плавная кривая от 0 до ~4x */
    double contrast_factor = (params->contrast >= 0.0)
        ? 1.0 + params->contrast * 3.0
        : 1.0 + params->contrast * 0.9;
    float sat_factor = (float)(1.0 + params->saturation);
    bool use_sat = !params->grayscale && fabs(params->saturation) > 1e-4;
    bool simple_lut = !params->grayscale && !use_sat;

    /* Предвычисленная таблица яркости/контраста для 8-битных каналов */
    float bc_lut[256];
    uint8_t simple_u8[256];
    for (int i = 0; i < 256; i++) {
        double v = ((double)i / 255.0 - 0.5) * contrast_factor + 0.5 + params->brightness;
        v = CLAMP(v, 0.0, 1.0);
        bc_lut[i] = (float)v;
        double sv = params->invert ? (1.0 - v) : v;
        simple_u8[i] = (uint8_t)(sv * 255.0 + 0.5);
    }

    for (int y = 0; y < h; y++) {
        const uint32_t *srow = (const uint32_t *)(src_data + (size_t)y * (size_t)src_stride);
        uint32_t *drow = (uint32_t *)(dst_data + (size_t)y * (size_t)dst_stride);

        for (int x = 0; x < w; x++) {
            uint32_t p = srow[x];
            uint8_t a = (uint8_t)((p >> 24) & 0xff);
            if (a == 0) {
                drow[x] = 0;
                continue;
            }

            uint8_t ri = (uint8_t)((p >> 16) & 0xff);
            uint8_t gi = (uint8_t)((p >> 8) & 0xff);
            uint8_t bi = (uint8_t)(p & 0xff);

            /* Быстрый путь для непрозрачных пикселей без ЧБ/насыщенности: 3 обращения к LUT */
            if (a == 255 && simple_lut) {
                drow[x] = 0xff000000u |
                          ((uint32_t)simple_u8[ri] << 16) |
                          ((uint32_t)simple_u8[gi] << 8) |
                          (uint32_t)simple_u8[bi];
                continue;
            }

            float r, g, b;
            if (a == 255) {
                r = bc_lut[ri];
                g = bc_lut[gi];
                b = bc_lut[bi];
            } else {
                double inv_a = 1.0 / (double)a;
                double dr = fmin(1.0, (double)ri * inv_a);
                double dg = fmin(1.0, (double)gi * inv_a);
                double db = fmin(1.0, (double)bi * inv_a);
                r = (float)CLAMP((dr - 0.5) * contrast_factor + 0.5 + params->brightness, 0.0, 1.0);
                g = (float)CLAMP((dg - 0.5) * contrast_factor + 0.5 + params->brightness, 0.0, 1.0);
                b = (float)CLAMP((db - 0.5) * contrast_factor + 0.5 + params->brightness, 0.0, 1.0);
            }

            /* Насыщенность / ЧБ (BT.709) */
            if (params->grayscale) {
                float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
                r = g = b = luma;
            } else if (use_sat) {
                float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
                r = CLAMP(luma + (r - luma) * sat_factor, 0.0f, 1.0f);
                g = CLAMP(luma + (g - luma) * sat_factor, 0.0f, 1.0f);
                b = CLAMP(luma + (b - luma) * sat_factor, 0.0f, 1.0f);
            }

            if (params->invert) {
                r = 1.0f - r;
                g = 1.0f - g;
                b = 1.0f - b;
            }

            r = CLAMP(r, 0.0f, 1.0f);
            g = CLAMP(g, 0.0f, 1.0f);
            b = CLAMP(b, 0.0f, 1.0f);

            float af = (float)a;
            uint32_t out_r = (uint32_t)(r * af + 0.5f);
            uint32_t out_g = (uint32_t)(g * af + 0.5f);
            uint32_t out_b = (uint32_t)(b * af + 0.5f);
            drow[x] = ((uint32_t)a << 24) | (out_r << 16) | (out_g << 8) | out_b;
        }
    }

    cairo_surface_mark_dirty(dst);
    return dst;
}

static bool clamp_rect_to_image(cairo_surface_t *src, int *rx, int *ry, int *rw, int *rh) {
    int w = cairo_image_surface_get_width(src);
    int h = cairo_image_surface_get_height(src);
    int x0 = CLAMP(*rx, 0, w);
    int y0 = CLAMP(*ry, 0, h);
    int x1 = CLAMP(*rx + *rw, 0, w);
    int y1 = CLAMP(*ry + *rh, 0, h);
    *rx = x0;
    *ry = y0;
    *rw = x1 - x0;
    *rh = y1 - y0;
    return (*rw > 0 && *rh > 0);
}

cairo_surface_t *image_ops_pixelate_rect(cairo_surface_t *src, int rx, int ry, int rw, int rh, int block_size) {
    if (!src) return NULL;
    cairo_surface_t *dst = image_ops_clone(src);
    if (!dst) return NULL;
    if (!clamp_rect_to_image(dst, &rx, &ry, &rw, &rh)) {
        return dst;
    }

    int bs = MAX(2, block_size);
    cairo_surface_flush(dst);
    int stride = cairo_image_surface_get_stride(dst);
    uint8_t *data = cairo_image_surface_get_data(dst);

    for (int by = ry; by < ry + rh; by += bs) {
        int bh = MIN(bs, ry + rh - by);
        for (int bx = rx; bx < rx + rw; bx += bs) {
            int bw = MIN(bs, rx + rw - bx);
            uint64_t sum_a = 0, sum_r = 0, sum_g = 0, sum_b = 0;
            int count = bw * bh;

            for (int y = by; y < by + bh; y++) {
                const uint32_t *row = (const uint32_t *)(data + (size_t)y * (size_t)stride);
                for (int x = bx; x < bx + bw; x++) {
                    uint32_t p = row[x];
                    sum_a += (p >> 24) & 0xff;
                    sum_r += (p >> 16) & 0xff;
                    sum_g += (p >> 8) & 0xff;
                    sum_b += p & 0xff;
                }
            }

            uint32_t avg = (((uint32_t)(sum_a / (uint64_t)count)) << 24) |
                           (((uint32_t)(sum_r / (uint64_t)count)) << 16) |
                           (((uint32_t)(sum_g / (uint64_t)count)) << 8) |
                           ((uint32_t)(sum_b / (uint64_t)count));

            for (int y = by; y < by + bh; y++) {
                uint32_t *row = (uint32_t *)(data + (size_t)y * (size_t)stride);
                for (int x = bx; x < bx + bw; x++) {
                    row[x] = avg;
                }
            }
        }
    }

    cairo_surface_mark_dirty(dst);
    return dst;
}

static inline uint32_t avg_argb(uint64_t sa, uint64_t sr, uint64_t sg, uint64_t sb, uint64_t cnt) {
    return (((uint32_t)(sa / cnt)) << 24) |
           (((uint32_t)(sr / cnt)) << 16) |
           (((uint32_t)(sg / cnt)) << 8) |
           ((uint32_t)(sb / cnt));
}

cairo_surface_t *image_ops_blur_rect(cairo_surface_t *src, int rx, int ry, int rw, int rh, int radius) {
    if (!src) return NULL;
    cairo_surface_t *dst = image_ops_clone(src);
    if (!dst) return NULL;
    if (!clamp_rect_to_image(dst, &rx, &ry, &rw, &rh)) {
        return dst;
    }

    int rad = CLAMP(radius, 1, 48);
    cairo_surface_flush(dst);
    int img_w = cairo_image_surface_get_width(dst);
    int img_h = cairo_image_surface_get_height(dst);
    int stride = cairo_image_surface_get_stride(dst);
    uint8_t *data = cairo_image_surface_get_data(dst);

    uint32_t *tmp = g_try_new(uint32_t, (gsize)rw * (gsize)rh);
    if (!tmp) {
        cairo_surface_destroy(dst);
        return NULL;
    }

    /* Размытие в 2 прохода (горизонтальный + вертикальный) со скользящим окном O(rw * rh) */
    for (int y = 0; y < rh; y++) {
        const uint32_t *row = (const uint32_t *)(data + (size_t)(ry + y) * (size_t)stride);
        int x0 = MAX(0, rx - rad);
        int x1 = MIN(img_w - 1, rx + rad);
        uint64_t sa = 0, sr = 0, sg = 0, sb = 0;
        uint64_t cnt = (uint64_t)(x1 - x0 + 1);
        for (int kx = x0; kx <= x1; kx++) {
            uint32_t p = row[kx];
            sa += (p >> 24) & 0xff;
            sr += (p >> 16) & 0xff;
            sg += (p >> 8) & 0xff;
            sb += p & 0xff;
        }
        tmp[(size_t)y * (size_t)rw] = avg_argb(sa, sr, sg, sb, cnt);

        for (int x = 1; x < rw; x++) {
            int ix = rx + x;
            int nx0 = MAX(0, ix - rad);
            int nx1 = MIN(img_w - 1, ix + rad);
            if (nx0 > x0) {
                uint32_t p = row[x0];
                sa -= (p >> 24) & 0xff;
                sr -= (p >> 16) & 0xff;
                sg -= (p >> 8) & 0xff;
                sb -= p & 0xff;
                cnt--;
                x0 = nx0;
            }
            if (nx1 > x1) {
                x1 = nx1;
                uint32_t p = row[x1];
                sa += (p >> 24) & 0xff;
                sr += (p >> 16) & 0xff;
                sg += (p >> 8) & 0xff;
                sb += p & 0xff;
                cnt++;
            }
            tmp[(size_t)y * (size_t)rw + (size_t)x] = avg_argb(sa, sr, sg, sb, cnt);
        }
    }
    for (int y = 0; y < rh; y++) {
        uint32_t *row = (uint32_t *)(data + (size_t)(ry + y) * (size_t)stride);
        for (int x = 0; x < rw; x++) {
            row[rx + x] = tmp[(size_t)y * (size_t)rw + (size_t)x];
        }
    }

    for (int x = 0; x < rw; x++) {
        int ix = rx + x;
        int y0 = MAX(0, ry - rad);
        int y1 = MIN(img_h - 1, ry + rad);
        uint64_t sa = 0, sr = 0, sg = 0, sb = 0;
        uint64_t cnt = (uint64_t)(y1 - y0 + 1);
        for (int ky = y0; ky <= y1; ky++) {
            uint32_t p = ((const uint32_t *)(data + (size_t)ky * (size_t)stride))[ix];
            sa += (p >> 24) & 0xff;
            sr += (p >> 16) & 0xff;
            sg += (p >> 8) & 0xff;
            sb += p & 0xff;
        }
        tmp[x] = avg_argb(sa, sr, sg, sb, cnt);

        for (int y = 1; y < rh; y++) {
            int iy = ry + y;
            int ny0 = MAX(0, iy - rad);
            int ny1 = MIN(img_h - 1, iy + rad);
            if (ny0 > y0) {
                uint32_t p = ((const uint32_t *)(data + (size_t)y0 * (size_t)stride))[ix];
                sa -= (p >> 24) & 0xff;
                sr -= (p >> 16) & 0xff;
                sg -= (p >> 8) & 0xff;
                sb -= p & 0xff;
                cnt--;
                y0 = ny0;
            }
            if (ny1 > y1) {
                y1 = ny1;
                uint32_t p = ((const uint32_t *)(data + (size_t)y1 * (size_t)stride))[ix];
                sa += (p >> 24) & 0xff;
                sr += (p >> 16) & 0xff;
                sg += (p >> 8) & 0xff;
                sb += p & 0xff;
                cnt++;
            }
            tmp[(size_t)y * (size_t)rw + (size_t)x] = avg_argb(sa, sr, sg, sb, cnt);
        }
    }
    for (int y = 0; y < rh; y++) {
        uint32_t *row = (uint32_t *)(data + (size_t)(ry + y) * (size_t)stride);
        for (int x = 0; x < rw; x++) {
            row[rx + x] = tmp[(size_t)y * (size_t)rw + (size_t)x];
        }
    }

    g_free(tmp);
    cairo_surface_mark_dirty(dst);
    return dst;
}

void image_ops_render_shape(cairo_t *cr, DrawToolKind kind,
                            double x1, double y1, double x2, double y2,
                            GdkRGBA color, double line_width, bool fill) {
    cairo_save(cr);
    cairo_set_source_rgba(cr, color.red, color.green, color.blue, color.alpha);
    cairo_set_line_width(cr, line_width);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);

    switch (kind) {
        case DRAW_LINE:
            cairo_move_to(cr, x1, y1);
            cairo_line_to(cr, x2, y2);
            cairo_stroke(cr);
            break;

        case DRAW_ARROW: {
            double dx = x2 - x1;
            double dy = y2 - y1;
            double len = hypot(dx, dy);
            double head = fmax(10.0, line_width * 3.2);
            if (len < 1.0) break;

            double angle = atan2(dy, dx);
            double shorten = fmin(len * 0.4, head * 0.65);
            double sx = x2 - cos(angle) * shorten;
            double sy = y2 - sin(angle) * shorten;

            cairo_move_to(cr, x1, y1);
            cairo_line_to(cr, sx, sy);
            cairo_stroke(cr);

            double a1 = angle + G_PI - 0.45;
            double a2 = angle + G_PI + 0.45;
            cairo_move_to(cr, x2, y2);
            cairo_line_to(cr, x2 + cos(a1) * head, y2 + sin(a1) * head);
            cairo_line_to(cr, x2 + cos(a2) * head, y2 + sin(a2) * head);
            cairo_close_path(cr);
            cairo_fill(cr);
            break;
        }

        case DRAW_RECT: {
            double rx = fmin(x1, x2);
            double ry = fmin(y1, y2);
            double rw = fabs(x2 - x1);
            double rh = fabs(y2 - y1);
            cairo_rectangle(cr, rx, ry, rw, rh);
            if (fill) cairo_fill(cr);
            else cairo_stroke(cr);
            break;
        }

        case DRAW_ELLIPSE: {
            double cx = (x1 + x2) / 2.0;
            double cy = (y1 + y2) / 2.0;
            double rx = fabs(x2 - x1) / 2.0;
            double ry = fabs(y2 - y1) / 2.0;
            if (rx < 0.5 || ry < 0.5) break;
            cairo_save(cr);
            cairo_translate(cr, cx, cy);
            cairo_scale(cr, rx, ry);
            cairo_arc(cr, 0.0, 0.0, 1.0, 0.0, 2.0 * G_PI);
            cairo_restore(cr);
            if (fill) cairo_fill(cr);
            else cairo_stroke(cr);
            break;
        }

        default:
            break;
    }

    cairo_restore(cr);
}
