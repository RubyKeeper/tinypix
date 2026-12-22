#include "ui/canvas.h"
#include "ui/window.h"
#include "ui/window_internal.h"
#include "core/crop_geom.h"
#include <pango/pangocairo.h>
#include <math.h>

#define CROP_HANDLE_HIT_PX 9.0
#define CROP_HANDLE_SIZE   8.0

static void screen_to_image_raw(const AppState *state, double sx, double sy, double *ix, double *iy) {
    *ix = (sx - state->offset_x) / state->zoom;
    *iy = (sy - state->offset_y) / state->zoom;
}

static void screen_to_image(const AppState *state, double sx, double sy, double *ix, double *iy) {
    int img_w = cairo_image_surface_get_width(state->image);
    int img_h = cairo_image_surface_get_height(state->image);

    double x, y;
    screen_to_image_raw(state, sx, sy, &x, &y);

    *ix = CLAMP(x, 0.0, (double)img_w);
    *iy = CLAMP(y, 0.0, (double)img_h);
}

void canvas_update_cursor(AppState *state, GdkCursorType cursor_type) {
    if (!state || !state->ui || !state->ui->canvas) return;
    if (state->current_cursor == cursor_type) return;
    GdkWindow *gdk_win = gtk_widget_get_window(state->ui->canvas);
    if (!gdk_win) return;

    GdkCursor *cursor = (cursor_type == GDK_LEFT_PTR)
        ? NULL
        : gdk_cursor_new_for_display(gdk_window_get_display(gdk_win), cursor_type);
    gdk_window_set_cursor(gdk_win, cursor);
    if (cursor) g_object_unref(cursor);
    state->current_cursor = cursor_type;
}

static GdkCursorType default_cursor_for_tool(const AppState *state) {
    if (state->space_down || state->panning) return GDK_FLEUR;
    switch (state->tool) {
        case TOOL_CROP:  return GDK_CROSSHAIR;
        case TOOL_TEXT:  return GDK_FLEUR;
        case TOOL_DRAW:  return GDK_CROSSHAIR;
        case TOOL_LAYER: return state->layer_crop_mode ? GDK_CROSSHAIR : GDK_LEFT_PTR;
        default:         return GDK_LEFT_PTR;
    }
}

/* --- Геометрия обрезки (Crop) --- */

static double crop_target_aspect(const AppState *state) {
    if (!state->image) return 0.0;
    int w = cairo_image_surface_get_width(state->image);
    int h = cairo_image_surface_get_height(state->image);
    switch (state->crop.aspect) {
        case CROP_ASPECT_1_1:      return 1.0;
        case CROP_ASPECT_4_3:      return 4.0 / 3.0;
        case CROP_ASPECT_16_9:     return 16.0 / 9.0;
        case CROP_ASPECT_ORIGINAL: return (h > 0) ? (double)w / (double)h : 0.0;
        default:                   return 0.0;
    }
}

static CropDragMode rect_hit_test(const AppState *state,
                                  double rx, double ry, double rw, double rh,
                                  double sx, double sy) {
    if (rw < 2.0 || rh < 2.0) {
        return CROP_DRAG_NEW;
    }

    double x0 = state->offset_x + rx * state->zoom;
    double y0 = state->offset_y + ry * state->zoom;
    double x2 = x0 + rw * state->zoom;
    double y2 = y0 + rh * state->zoom;
    double x1 = (x0 + x2) / 2.0;
    double y1 = (y0 + y2) / 2.0;

    static const struct {
        CropDragMode mode;
        double       px_sel; /* 0 = left/top, 1 = mid, 2 = right/bottom */
        double       py_sel;
    } handles[] = {
        { CROP_DRAG_NW, 0, 0 }, { CROP_DRAG_N, 1, 0 }, { CROP_DRAG_NE, 2, 0 },
        { CROP_DRAG_E,  2, 1 }, { CROP_DRAG_SE, 2, 2 }, { CROP_DRAG_S, 1, 2 },
        { CROP_DRAG_SW, 0, 2 }, { CROP_DRAG_W,  0, 1 }
    };

    double xs[3] = { x0, x1, x2 };
    double ys[3] = { y0, y1, y2 };

    for (size_t i = 0; i < G_N_ELEMENTS(handles); i++) {
        double hx = xs[(int)handles[i].px_sel];
        double hy = ys[(int)handles[i].py_sel];
        if (fabs(sx - hx) <= CROP_HANDLE_HIT_PX && fabs(sy - hy) <= CROP_HANDLE_HIT_PX) {
            return handles[i].mode;
        }
    }

    if (sx >= x0 && sx <= x2 && sy >= y0 && sy <= y2) {
        return CROP_DRAG_MOVE;
    }
    return CROP_DRAG_NEW;
}

static CropDragMode crop_hit_test(const AppState *state, double sx, double sy) {
    if (!state->crop.active) {
        return CROP_DRAG_NEW;
    }
    return rect_hit_test(state, state->crop.x, state->crop.y,
                         state->crop.width, state->crop.height, sx, sy);
}

static GdkCursorType cursor_for_crop_mode(CropDragMode mode) {
    switch (mode) {
        case CROP_DRAG_NW:   return GDK_TOP_LEFT_CORNER;
        case CROP_DRAG_NE:   return GDK_TOP_RIGHT_CORNER;
        case CROP_DRAG_SW:   return GDK_BOTTOM_LEFT_CORNER;
        case CROP_DRAG_SE:   return GDK_BOTTOM_RIGHT_CORNER;
        case CROP_DRAG_N:    return GDK_TOP_SIDE;
        case CROP_DRAG_S:    return GDK_BOTTOM_SIDE;
        case CROP_DRAG_W:    return GDK_LEFT_SIDE;
        case CROP_DRAG_E:    return GDK_RIGHT_SIDE;
        case CROP_DRAG_MOVE: return GDK_FLEUR;
        default:             return GDK_CROSSHAIR;
    }
}

static void update_crop_drag(AppState *state, double ix, double iy) {
    int img_w = cairo_image_surface_get_width(state->image);
    int img_h = cairo_image_surface_get_height(state->image);
    double aspect = crop_target_aspect(state);
    CropRect *c = &state->crop;

    if (c->drag_mode == CROP_DRAG_NEW) {
        int dir_x = (ix >= c->start_x) ? 1 : -1;
        int dir_y = (iy >= c->start_y) ? 1 : -1;
        crop_geom_apply_aspect(c->start_x, c->start_y, dir_x, dir_y,
                               fabs(ix - c->start_x), fabs(iy - c->start_y),
                               aspect, img_w, img_h,
                               &c->x, &c->y, &c->width, &c->height);
        return;
    }

    if (c->drag_mode == CROP_DRAG_MOVE) {
        double nx = c->orig_x + (ix - c->start_x);
        double ny = c->orig_y + (iy - c->start_y);
        c->x = CLAMP(nx, 0.0, fmax(0.0, (double)img_w - c->orig_w));
        c->y = CLAMP(ny, 0.0, fmax(0.0, (double)img_h - c->orig_h));
        c->width = c->orig_w;
        c->height = c->orig_h;
        return;
    }

    double x0 = c->orig_x, y0 = c->orig_y;
    double x1 = c->orig_x + c->orig_w, y1 = c->orig_y + c->orig_h;
    double anchor_x = x0, anchor_y = y0;
    int dir_x = 0, dir_y = 0;

    switch (c->drag_mode) {
        case CROP_DRAG_NW: anchor_x = x1; anchor_y = y1; dir_x = -1; dir_y = -1; break;
        case CROP_DRAG_NE: anchor_x = x0; anchor_y = y1; dir_x =  1; dir_y = -1; break;
        case CROP_DRAG_SW: anchor_x = x1; anchor_y = y0; dir_x = -1; dir_y =  1; break;
        case CROP_DRAG_SE: anchor_x = x0; anchor_y = y0; dir_x =  1; dir_y =  1; break;
        case CROP_DRAG_N:  anchor_x = (x0 + x1) / 2.0; anchor_y = y1; dir_y = -1; break;
        case CROP_DRAG_S:  anchor_x = (x0 + x1) / 2.0; anchor_y = y0; dir_y =  1; break;
        case CROP_DRAG_W:  anchor_x = x1; anchor_y = (y0 + y1) / 2.0; dir_x = -1; break;
        case CROP_DRAG_E:  anchor_x = x0; anchor_y = (y0 + y1) / 2.0; dir_x =  1; break;
        default: break;
    }

    double raw_w = (dir_x < 0) ? (anchor_x - ix) : (dir_x > 0 ? (ix - anchor_x) : c->orig_w);
    double raw_h = (dir_y < 0) ? (anchor_y - iy) : (dir_y > 0 ? (iy - anchor_y) : c->orig_h);

    if (dir_x == 0 && aspect == 0.0) {
        anchor_x = x0;
        raw_w = c->orig_w;
    }
    if (dir_y == 0 && aspect == 0.0) {
        anchor_y = y0;
        raw_h = c->orig_h;
    }

    crop_geom_apply_aspect(anchor_x, anchor_y, dir_x, dir_y,
                           raw_w, raw_h, aspect, img_w, img_h,
                           &c->x, &c->y, &c->width, &c->height);
}

/* Обрезка активного слоя-изображения (ограничена границами самого слоя) */
static void update_layer_crop_drag(AppState *state, double ix, double iy) {
    if (state->active_img_layer < 0 || state->active_img_layer >= state->img_layer_count) return;
    const ImageLayer *l = &state->img_layers[state->active_img_layer];
    CropRect *c = &state->crop;

    double lx0 = l->x, ly0 = l->y;
    double lx1 = l->x + l->width, ly1 = l->y + l->height;
    ix = CLAMP(ix, lx0, lx1);
    iy = CLAMP(iy, ly0, ly1);

    if (c->drag_mode == CROP_DRAG_NEW) {
        double x0 = fmin(c->start_x, ix);
        double y0 = fmin(c->start_y, iy);
        double x1 = fmax(c->start_x, ix);
        double y1 = fmax(c->start_y, iy);
        c->x = x0;
        c->y = y0;
        c->width = x1 - x0;
        c->height = y1 - y0;
        return;
    }

    if (c->drag_mode == CROP_DRAG_MOVE) {
        double nx = c->orig_x + (ix - c->start_x);
        double ny = c->orig_y + (iy - c->start_y);
        c->x = CLAMP(nx, lx0, fmax(lx0, lx1 - c->orig_w));
        c->y = CLAMP(ny, ly0, fmax(ly0, ly1 - c->orig_h));
        c->width = c->orig_w;
        c->height = c->orig_h;
        return;
    }

    double x0 = c->orig_x, y0 = c->orig_y;
    double x1 = c->orig_x + c->orig_w, y1 = c->orig_y + c->orig_h;
    switch (c->drag_mode) {
        case CROP_DRAG_NW: x0 = fmin(ix, x1 - 2.0); y0 = fmin(iy, y1 - 2.0); break;
        case CROP_DRAG_NE: x1 = fmax(ix, x0 + 2.0); y0 = fmin(iy, y1 - 2.0); break;
        case CROP_DRAG_SW: x0 = fmin(ix, x1 - 2.0); y1 = fmax(iy, y0 + 2.0); break;
        case CROP_DRAG_SE: x1 = fmax(ix, x0 + 2.0); y1 = fmax(iy, y0 + 2.0); break;
        case CROP_DRAG_N:  y0 = fmin(iy, y1 - 2.0); break;
        case CROP_DRAG_S:  y1 = fmax(iy, y0 + 2.0); break;
        case CROP_DRAG_W:  x0 = fmin(ix, x1 - 2.0); break;
        case CROP_DRAG_E:  x1 = fmax(ix, x0 + 2.0); break;
        default: break;
    }
    c->x = CLAMP(x0, lx0, lx1);
    c->y = CLAMP(y0, ly0, ly1);
    c->width = fmax(1.0, CLAMP(x1, lx0, lx1) - c->x);
    c->height = fmax(1.0, CLAMP(y1, ly0, ly1) - c->y);
}

/* Перемещение и изменение размера активного слоя-изображения за 8 ручек */
static void update_layer_transform_drag(AppState *state, double ix, double iy, bool free_aspect) {
    if (state->active_img_layer < 0 || state->active_img_layer >= state->img_layer_count) return;
    ImageLayer *l = &state->img_layers[state->active_img_layer];

    if (state->layer_drag_mode == CROP_DRAG_MOVE) {
        l->x = state->layer_orig_x + (ix - state->layer_drag_start_x);
        l->y = state->layer_orig_y + (iy - state->layer_drag_start_y);
        return;
    }

    double x0 = state->layer_orig_x;
    double y0 = state->layer_orig_y;
    double x1 = state->layer_orig_x + state->layer_orig_w;
    double y1 = state->layer_orig_y + state->layer_orig_h;
    double orig_w = fmax(1.0, state->layer_orig_w);
    double orig_h = fmax(1.0, state->layer_orig_h);
    double min_w = fmin(8.0, orig_w);
    double min_h = fmin(8.0, orig_h);

    bool is_corner = (state->layer_drag_mode == CROP_DRAG_NW ||
                      state->layer_drag_mode == CROP_DRAG_NE ||
                      state->layer_drag_mode == CROP_DRAG_SW ||
                      state->layer_drag_mode == CROP_DRAG_SE);

    if (is_corner && !free_aspect) {
        int dir_x = (state->layer_drag_mode == CROP_DRAG_NW || state->layer_drag_mode == CROP_DRAG_SW) ? -1 : 1;
        int dir_y = (state->layer_drag_mode == CROP_DRAG_NW || state->layer_drag_mode == CROP_DRAG_NE) ? -1 : 1;
        double anchor_x = (dir_x < 0) ? x1 : x0;
        double anchor_y = (dir_y < 0) ? y1 : y0;

        double raw_w = fmax(1.0, (dir_x < 0) ? (anchor_x - ix) : (ix - anchor_x));
        double raw_h = fmax(1.0, (dir_y < 0) ? (anchor_y - iy) : (iy - anchor_y));

        /* Сохраняем пропорции без «скачка» на вытянутых/мелких слоях */
        double min_max_side = fmin(8.0, fmax(orig_w, orig_h));
        double min_scale = fmax(1.0 / orig_w, 1.0 / orig_h);
        min_scale = fmax(min_scale, min_max_side / fmax(orig_w, orig_h));

        double scale = fmax(raw_w / orig_w, raw_h / orig_h);
        if (scale < min_scale) scale = min_scale;

        double nw = orig_w * scale;
        double nh = orig_h * scale;
        l->width = nw;
        l->height = nh;
        l->x = (dir_x < 0) ? (anchor_x - nw) : anchor_x;
        l->y = (dir_y < 0) ? (anchor_y - nh) : anchor_y;
        return;
    }

    switch (state->layer_drag_mode) {
        case CROP_DRAG_NW: x0 = fmin(ix, x1 - min_w); y0 = fmin(iy, y1 - min_h); break;
        case CROP_DRAG_NE: x1 = fmax(ix, x0 + min_w); y0 = fmin(iy, y1 - min_h); break;
        case CROP_DRAG_SW: x0 = fmin(ix, x1 - min_w); y1 = fmax(iy, y0 + min_h); break;
        case CROP_DRAG_SE: x1 = fmax(ix, x0 + min_w); y1 = fmax(iy, y0 + min_h); break;
        case CROP_DRAG_N:  y0 = fmin(iy, y1 - min_h); break;
        case CROP_DRAG_S:  y1 = fmax(iy, y0 + min_h); break;
        case CROP_DRAG_W:  x0 = fmin(ix, x1 - min_w); break;
        case CROP_DRAG_E:  x1 = fmax(ix, x0 + min_w); break;
        default: break;
    }
    l->x = x0;
    l->y = y0;
    l->width = fmax(min_w, x1 - x0);
    l->height = fmax(min_h, y1 - y0);
}

/* --- Рисование на холсте --- */

static cairo_pattern_t *get_checkerboard_pattern(AppState *state) {
    if (state->checker_pattern) {
        return state->checker_pattern;
    }

    const int tile = 10;
    cairo_surface_t *pat_surf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, tile * 2, tile * 2);
    if (cairo_surface_status(pat_surf) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(pat_surf);
        return NULL;
    }

    cairo_t *pcr = cairo_create(pat_surf);
    cairo_set_source_rgb(pcr, 0.86, 0.86, 0.86);
    cairo_paint(pcr);
    cairo_set_source_rgb(pcr, 0.72, 0.72, 0.72);
    cairo_rectangle(pcr, tile, 0, tile, tile);
    cairo_rectangle(pcr, 0, tile, tile, tile);
    cairo_fill(pcr);
    cairo_destroy(pcr);

    state->checker_pattern = cairo_pattern_create_for_surface(pat_surf);
    cairo_surface_destroy(pat_surf);
    cairo_pattern_set_extend(state->checker_pattern, CAIRO_EXTEND_REPEAT);
    cairo_pattern_set_filter(state->checker_pattern, CAIRO_FILTER_NEAREST);
    return state->checker_pattern;
}

static void draw_checkerboard(cairo_t *cr, AppState *state, double x, double y, double w, double h) {
    cairo_pattern_t *pat = get_checkerboard_pattern(state);
    if (!pat) return;

    cairo_matrix_t mat;
    cairo_matrix_init_translate(&mat, -x, -y);
    cairo_pattern_set_matrix(pat, &mat);

    cairo_save(cr);
    cairo_rectangle(cr, x, y, w, h);
    cairo_set_source(cr, pat);
    cairo_fill(cr);
    cairo_restore(cr);
}

static void draw_image_layers(cairo_t *cr, const AppState *state, double draw_w, double draw_h) {
    if (state->img_layer_count == 0) return;

    /* Сами слои обрезаем по границам холста — точно как при сохранении (flatten) */
    cairo_save(cr);
    cairo_rectangle(cr, state->offset_x, state->offset_y, draw_w, draw_h);
    cairo_clip(cr);
    cairo_translate(cr, state->offset_x, state->offset_y);
    cairo_scale(cr, state->zoom, state->zoom);

    for (int i = 0; i < state->img_layer_count; i++) {
        cairo_surface_t *ov = (state->preview_image && state->preview_layer_idx == i)
            ? state->preview_image : NULL;
        bool nearest = (!ov && state->zoom > 2.0);
        image_layer_render(cr, &state->img_layers[i], ov, nearest);
    }
    cairo_restore(cr);

    /* Рамка и ручки активного видимого слоя (рисуем без клипа, чтобы удобно хватать даже у края) */
    if (state->tool == TOOL_LAYER &&
        state->active_img_layer >= 0 && state->active_img_layer < state->img_layer_count &&
        state->img_layers[state->active_img_layer].visible) {
        const ImageLayer *l = &state->img_layers[state->active_img_layer];
        double rx = state->offset_x + l->x * state->zoom;
        double ry = state->offset_y + l->y * state->zoom;
        double rw = l->width * state->zoom;
        double rh = l->height * state->zoom;

        if (state->layer_crop_mode) {
            /* Режим обрезки слоя: затемняем отрезаемую часть самого слоя */
            if (state->crop.active && state->crop.width >= 1.0 && state->crop.height >= 1.0) {
                double cx = state->offset_x + state->crop.x * state->zoom;
                double cy = state->offset_y + state->crop.y * state->zoom;
                double cw = state->crop.width * state->zoom;
                double ch = state->crop.height * state->zoom;

                cairo_save(cr);
                cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
                cairo_rectangle(cr, rx, ry, rw, rh);
                cairo_rectangle(cr, cx, cy, cw, ch);
                cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.6);
                cairo_fill(cr);
                cairo_restore(cr);

                cairo_save(cr);
                cairo_set_line_width(cr, 1.5);
                cairo_set_source_rgb(cr, 1.0, 0.85, 0.2);
                cairo_rectangle(cr, cx + 0.5, cy + 0.5, cw, ch);
                cairo_stroke(cr);

                const double dashes[] = { 5.0, 5.0 };
                cairo_set_dash(cr, dashes, 2, 0.0);
                cairo_set_source_rgb(cr, 0.1, 0.1, 0.1);
                cairo_rectangle(cr, cx + 0.5, cy + 0.5, cw, ch);
                cairo_stroke(cr);

                cairo_set_dash(cr, NULL, 0, 0.0);
                double hs = CROP_HANDLE_SIZE;
                double xs[3] = { cx, cx + cw / 2.0, cx + cw };
                double ys[3] = { cy, cy + ch / 2.0, cy + ch };
                for (int gy = 0; gy < 3; gy++) {
                    for (int gx = 0; gx < 3; gx++) {
                        if (gx == 1 && gy == 1) continue;
                        cairo_rectangle(cr, xs[gx] - hs / 2.0, ys[gy] - hs / 2.0, hs, hs);
                        cairo_set_source_rgb(cr, 1.0, 0.9, 0.35);
                        cairo_fill_preserve(cr);
                        cairo_set_line_width(cr, 1.2);
                        cairo_set_source_rgb(cr, 0.12, 0.12, 0.14);
                        cairo_stroke(cr);
                    }
                }
                cairo_restore(cr);
            } else {
                cairo_save(cr);
                cairo_set_line_width(cr, 1.5);
                const double dashes[] = { 5.0, 4.0 };
                cairo_set_dash(cr, dashes, 2, 0.0);
                cairo_set_source_rgba(cr, 1.0, 0.85, 0.2, 0.9);
                cairo_rectangle(cr, rx + 0.5, ry + 0.5, rw, rh);
                cairo_stroke(cr);
                cairo_restore(cr);
            }
        } else {
            /* Обычный режим выбора/трансформации слоя */
            cairo_save(cr);
            cairo_set_line_width(cr, 1.5);
            cairo_set_source_rgba(cr, 0.25, 0.65, 1.0, 0.95);
            cairo_rectangle(cr, rx + 0.5, ry + 0.5, rw, rh);
            cairo_stroke(cr);

            const double dashes[] = { 5.0, 5.0 };
            cairo_set_dash(cr, dashes, 2, 0.0);
            cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.9);
            cairo_rectangle(cr, rx + 0.5, ry + 0.5, rw, rh);
            cairo_stroke(cr);

            cairo_set_dash(cr, NULL, 0, 0.0);
            double hs = CROP_HANDLE_SIZE;
            double xs[3] = { rx, rx + rw / 2.0, rx + rw };
            double ys[3] = { ry, ry + rh / 2.0, ry + rh };
            for (int gy = 0; gy < 3; gy++) {
                for (int gx = 0; gx < 3; gx++) {
                    if (gx == 1 && gy == 1) continue;
                    cairo_rectangle(cr, xs[gx] - hs / 2.0, ys[gy] - hs / 2.0, hs, hs);
                    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
                    cairo_fill_preserve(cr);
                    cairo_set_line_width(cr, 1.3);
                    cairo_set_source_rgb(cr, 0.15, 0.5, 0.95);
                    cairo_stroke(cr);
                }
            }
            cairo_restore(cr);
        }
    }
}

static void draw_text_layers(cairo_t *cr, AppState *state) {
    if (state->layer_count == 0) return;

    cairo_save(cr);
    cairo_translate(cr, state->offset_x, state->offset_y);
    cairo_scale(cr, state->zoom, state->zoom);

    for (int i = 0; i < state->layer_count; i++) {
        TextLayer *l = &state->layers[i];
        /* Плейсхолдер пустого слоя — только в текстовом режиме */
        text_layer_render(cr, l, state->tool == TOOL_TEXT, &l->box_w, &l->box_h);

        if (state->tool == TOOL_TEXT && i == state->active_layer) {
            double pad = 4.0 / state->zoom;
            cairo_set_line_width(cr, 1.2 / state->zoom);
            const double dashes[] = { 4.0 / state->zoom, 4.0 / state->zoom };
            cairo_set_dash(cr, dashes, 2, 0.0);
            cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.9);
            cairo_rectangle(cr, l->x - pad, l->y - pad,
                            l->box_w + pad * 2.0, l->box_h + pad * 2.0);
            cairo_stroke(cr);
        }
    }

    cairo_restore(cr);
}

static void draw_crop_overlay(cairo_t *cr, const AppState *state, double draw_w, double draw_h) {
    double rx = state->offset_x + state->crop.x * state->zoom;
    double ry = state->offset_y + state->crop.y * state->zoom;
    double rw = state->crop.width * state->zoom;
    double rh = state->crop.height * state->zoom;

    cairo_save(cr);
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
    cairo_rectangle(cr, state->offset_x, state->offset_y, draw_w, draw_h);
    cairo_rectangle(cr, rx, ry, rw, rh);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.55);
    cairo_fill(cr);
    cairo_restore(cr);

    /* Сетка третей внутри рамки */
    if (rw >= 36.0 && rh >= 36.0) {
        cairo_save(cr);
        cairo_set_line_width(cr, 1.0);
        cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.35);
        for (int i = 1; i <= 2; i++) {
            double vx = rx + rw * i / 3.0;
            double hy = ry + rh * i / 3.0;
            cairo_move_to(cr, vx, ry);
            cairo_line_to(cr, vx, ry + rh);
            cairo_move_to(cr, rx, hy);
            cairo_line_to(cr, rx + rw, hy);
        }
        cairo_stroke(cr);
        cairo_restore(cr);
    }

    cairo_save(cr);
    cairo_set_line_width(cr, 1.5);
    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
    cairo_rectangle(cr, rx + 0.5, ry + 0.5, rw, rh);
    cairo_stroke(cr);

    const double dashes[] = { 5.0, 5.0 };
    cairo_set_dash(cr, dashes, 2, 0.0);
    cairo_set_source_rgb(cr, 0.1, 0.1, 0.1);
    cairo_rectangle(cr, rx + 0.5, ry + 0.5, rw, rh);
    cairo_stroke(cr);

    /* 8 ручек по углам и сторонам */
    cairo_set_dash(cr, NULL, 0, 0.0);
    double hs = CROP_HANDLE_SIZE;
    double xs[3] = { rx, rx + rw / 2.0, rx + rw };
    double ys[3] = { ry, ry + rh / 2.0, ry + rh };
    for (int gy = 0; gy < 3; gy++) {
        for (int gx = 0; gx < 3; gx++) {
            if (gx == 1 && gy == 1) continue;
            cairo_rectangle(cr, xs[gx] - hs / 2.0, ys[gy] - hs / 2.0, hs, hs);
            cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
            cairo_fill_preserve(cr);
            cairo_set_line_width(cr, 1.2);
            cairo_set_source_rgb(cr, 0.12, 0.12, 0.14);
            cairo_stroke(cr);
        }
    }
    cairo_restore(cr);
}

static double draw_stroke_alpha(const AppState *state) {
    if (state->draw_kind == DRAW_HIGHLIGHTER) {
        return fmin(state->draw_color.alpha, 0.42);
    }
    return state->draw_color.alpha;
}

static void draw_stroke_segment(cairo_surface_t *overlay, DrawToolKind kind,
                                double x1, double y1, double x2, double y2,
                                GdkRGBA color, double width) {
    /* Рисуем на временный слой непрозрачно, а альфу применяем один раз при наложении:
     * так стыки и самопересечения не темнеют и не «проедают» сглаженные края. */
    cairo_t *cr = cairo_create(overlay);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    cairo_set_source_rgb(cr, color.red, color.green, color.blue);
    cairo_set_line_width(cr, (kind == DRAW_HIGHLIGHTER) ? fmax(12.0, width * 3.0) : width);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    cairo_move_to(cr, x1, y1);
    cairo_line_to(cr, x2, y2);
    cairo_stroke(cr);
    cairo_destroy(cr);
}

static void draw_annotation_preview(cairo_t *cr, const AppState *state) {
    if (state->tool != TOOL_DRAW) return;

    if (state->draw_overlay) {
        cairo_save(cr);
        cairo_translate(cr, state->offset_x, state->offset_y);
        cairo_scale(cr, state->zoom, state->zoom);
        cairo_set_source_surface(cr, state->draw_overlay, 0, 0);
        cairo_paint_with_alpha(cr, draw_stroke_alpha(state));
        cairo_restore(cr);
    }

    if (!state->draw_dragging) return;

    if (state->draw_kind == DRAW_LINE || state->draw_kind == DRAW_ARROW ||
        state->draw_kind == DRAW_RECT || state->draw_kind == DRAW_ELLIPSE) {
        cairo_save(cr);
        cairo_translate(cr, state->offset_x, state->offset_y);
        cairo_scale(cr, state->zoom, state->zoom);
        image_ops_render_shape(cr, state->draw_kind,
                               state->draw_start_x, state->draw_start_y,
                               state->draw_cur_x, state->draw_cur_y,
                               state->draw_color, state->draw_width, state->draw_fill);
        cairo_restore(cr);
    } else if (state->draw_kind == DRAW_PIXELATE || state->draw_kind == DRAW_BLUR) {
        double x0 = state->offset_x + fmin(state->draw_start_x, state->draw_cur_x) * state->zoom;
        double y0 = state->offset_y + fmin(state->draw_start_y, state->draw_cur_y) * state->zoom;
        double rw = fabs(state->draw_cur_x - state->draw_start_x) * state->zoom;
        double rh = fabs(state->draw_cur_y - state->draw_start_y) * state->zoom;
        cairo_save(cr);
        cairo_set_line_width(cr, 1.5);
        const double dashes[] = { 5.0, 4.0 };
        cairo_set_dash(cr, dashes, 2, 0.0);
        cairo_set_source_rgba(cr, 1.0, 0.85, 0.2, 0.95);
        cairo_rectangle(cr, x0 + 0.5, y0 + 0.5, rw, rh);
        cairo_stroke(cr);
        cairo_restore(cr);
    }
}

static bool canvas_update_fit_zoom(AppState *state, int view_w, int view_h) {
    if (!state->image || view_w <= 0 || view_h <= 0) return false;
    int img_w = cairo_image_surface_get_width(state->image);
    int img_h = cairo_image_surface_get_height(state->image);
    if (img_w <= 0 || img_h <= 0) return false;

    double pad = 24.0;
    double sx = (view_w - pad) / (double)img_w;
    double sy = (view_h - pad) / (double)img_h;
    double new_zoom = fmax(0.05, fmin(1.0, fmin(sx, sy)));
    bool changed = fabs(new_zoom - state->zoom) > 1e-4;
    state->zoom = new_zoom;
    state->pan_x = 0.0;
    state->pan_y = 0.0;
    return changed;
}

static gboolean on_canvas_draw(GtkWidget *widget, cairo_t *cr, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    int view_w = gtk_widget_get_allocated_width(widget);
    int view_h = gtk_widget_get_allocated_height(widget);

    cairo_set_source_rgb(cr, 0.16, 0.16, 0.18);
    cairo_paint(cr);

    if (!state->image) {
        cairo_set_source_rgb(cr, 0.65, 0.65, 0.68);
        PangoLayout *layout = pango_cairo_create_layout(cr);
        pango_layout_set_text(layout,
                              "Перетащите изображение сюда, нажмите Ctrl+O, Ctrl+N или Ctrl+V", -1);
        pango_layout_set_alignment(layout, PANGO_ALIGN_CENTER);
        int max_w = MAX(100, view_w - 40);
        pango_layout_set_width(layout, max_w * PANGO_SCALE);
        pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);

        PangoFontDescription *desc = pango_font_description_from_string("Sans 12");
        pango_layout_set_font_description(layout, desc);
        pango_font_description_free(desc);

        int tw = 0, th = 0;
        pango_layout_get_pixel_size(layout, &tw, &th);
        cairo_move_to(cr, (view_w - max_w) / 2.0, (view_h - th) / 2.0);
        pango_cairo_show_layout(cr, layout);
        g_object_unref(layout);
        return FALSE;
    }

    cairo_surface_t *disp = (state->preview_image && state->preview_layer_idx < 0)
        ? state->preview_image : state->image;
    int img_w = cairo_image_surface_get_width(state->image);
    int img_h = cairo_image_surface_get_height(state->image);
    int disp_w = cairo_image_surface_get_width(disp);
    int disp_h = cairo_image_surface_get_height(disp);

    if (state->fit_to_window) {
        canvas_update_fit_zoom(state, view_w, view_h);
    }

    double draw_w = img_w * state->zoom;
    double draw_h = img_h * state->zoom;
    state->offset_x = (view_w - draw_w) / 2.0 + state->pan_x;
    state->offset_y = (view_h - draw_h) / 2.0 + state->pan_y;

    draw_checkerboard(cr, state, state->offset_x, state->offset_y, draw_w, draw_h);

    cairo_save(cr);
    cairo_translate(cr, state->offset_x, state->offset_y);
    cairo_scale(cr, draw_w / (double)disp_w, draw_h / (double)disp_h);
    cairo_set_source_surface(cr, disp, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr),
                             (disp == state->image && state->zoom > 2.0)
                                 ? CAIRO_FILTER_NEAREST
                                 : CAIRO_FILTER_BILINEAR);
    cairo_paint(cr);
    cairo_restore(cr);

    draw_annotation_preview(cr, state);
    draw_image_layers(cr, state, draw_w, draw_h);
    draw_text_layers(cr, state);

    if (state->tool == TOOL_CROP && state->crop.active &&
        state->crop.width >= 1.0 && state->crop.height >= 1.0) {
        draw_crop_overlay(cr, state, draw_w, draw_h);
    }

    return FALSE;
}

/* --- Обработка мыши --- */

/* Возвращает false, если применить рисунок не удалось (не хватило памяти) */
static bool commit_draw_operation(AppState *state) {
    if (!state->image) return true;

    int img_w = cairo_image_surface_get_width(state->image);
    int img_h = cairo_image_surface_get_height(state->image);
    cairo_surface_t *result = NULL;
    bool attempted = false;

    if (state->draw_kind == DRAW_PEN || state->draw_kind == DRAW_HIGHLIGHTER) {
        if (state->draw_overlay) {
            attempted = true;
            result = image_ops_clone(state->image);
            if (result) {
                cairo_t *cr = cairo_create(result);
                cairo_set_source_surface(cr, state->draw_overlay, 0, 0);
                cairo_paint_with_alpha(cr, draw_stroke_alpha(state));
                cairo_destroy(cr);
            }
            cairo_surface_destroy(state->draw_overlay);
            state->draw_overlay = NULL;
        }
    } else if (state->draw_kind == DRAW_PIXELATE || state->draw_kind == DRAW_BLUR) {
        int rx = (int)floor(fmin(state->draw_start_x, state->draw_cur_x));
        int ry = (int)floor(fmin(state->draw_start_y, state->draw_cur_y));
        int rw = (int)ceil(fabs(state->draw_cur_x - state->draw_start_x));
        int rh = (int)ceil(fabs(state->draw_cur_y - state->draw_start_y));
        if (rw >= 2 && rh >= 2) {
            attempted = true;
            if (state->draw_kind == DRAW_PIXELATE) {
                int bs = MAX(4, (int)round(state->draw_width * 2.0));
                result = image_ops_pixelate_rect(state->image, rx, ry, rw, rh, bs);
            } else {
                int rad = CLAMP((int)round(state->draw_width * 1.5), 2, 32);
                result = image_ops_blur_rect(state->image, rx, ry, rw, rh, rad);
            }
        }
    } else {
        double dist = hypot(state->draw_cur_x - state->draw_start_x,
                            state->draw_cur_y - state->draw_start_y);
        if (dist >= 1.5) {
            attempted = true;
            result = image_ops_clone(state->image);
            if (result) {
                cairo_t *cr = cairo_create(result);
                cairo_rectangle(cr, 0, 0, img_w, img_h);
                cairo_clip(cr);
                image_ops_render_shape(cr, state->draw_kind,
                                       state->draw_start_x, state->draw_start_y,
                                       state->draw_cur_x, state->draw_cur_y,
                                       state->draw_color, state->draw_width, state->draw_fill);
                cairo_destroy(cr);
            }
        }
    }

    if (result) {
        app_state_checkpoint(state);
        cairo_surface_destroy(state->image);
        state->image = result;
    }
    return result || !attempted;
}

static gboolean on_button_press(GtkWidget *widget, GdkEventButton *ev, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (!state->image) return FALSE;

    bool start_pan = (ev->button == GDK_BUTTON_MIDDLE) ||
                     (ev->button == GDK_BUTTON_PRIMARY && (state->space_down || state->tool == TOOL_VIEW));
    if (start_pan) {
        state->panning = true;
        state->pan_start_x = ev->x;
        state->pan_start_y = ev->y;
        state->pan_orig_x = state->pan_x;
        state->pan_orig_y = state->pan_y;
        canvas_update_cursor(state, GDK_FLEUR);
        return TRUE;
    }

    if (ev->button != GDK_BUTTON_PRIMARY) {
        return FALSE;
    }

    double ix, iy;
    screen_to_image(state, ev->x, ev->y, &ix, &iy);

    if (state->tool == TOOL_CROP) {
        CropDragMode mode = crop_hit_test(state, ev->x, ev->y);
        state->crop.drag_mode = mode;
        state->crop.start_x = ix;
        state->crop.start_y = iy;
        state->crop.dragging = true;

        if (mode == CROP_DRAG_NEW) {
            state->crop.x = ix;
            state->crop.y = iy;
            state->crop.width = 0.0;
            state->crop.height = 0.0;
            state->crop.active = true;
        } else {
            state->crop.orig_x = state->crop.x;
            state->crop.orig_y = state->crop.y;
            state->crop.orig_w = state->crop.width;
            state->crop.orig_h = state->crop.height;
        }

        canvas_update_cursor(state, cursor_for_crop_mode(mode));
        gtk_widget_queue_draw(widget);
        window_update_ui(state);
        return TRUE;
    }

    if (state->tool == TOOL_DRAW) {
        state->draw_dragging = true;
        state->draw_start_x = ix;
        state->draw_start_y = iy;
        state->draw_cur_x = ix;
        state->draw_cur_y = iy;
        state->draw_last_x = ix;
        state->draw_last_y = iy;

        if (state->draw_kind == DRAW_PEN || state->draw_kind == DRAW_HIGHLIGHTER) {
            int w = cairo_image_surface_get_width(state->image);
            int h = cairo_image_surface_get_height(state->image);
            if (state->draw_overlay) cairo_surface_destroy(state->draw_overlay);
            state->draw_overlay = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
            if (cairo_surface_status(state->draw_overlay) != CAIRO_STATUS_SUCCESS) {
                cairo_surface_destroy(state->draw_overlay);
                state->draw_overlay = NULL;
                state->draw_dragging = false;
                return FALSE;
            }
            draw_stroke_segment(state->draw_overlay, state->draw_kind,
                                ix, iy, ix, iy, state->draw_color, state->draw_width);
        }

        gtk_widget_queue_draw(widget);
        return TRUE;
    }

    if (state->tool == TOOL_TEXT) {
        int hit = -1;
        for (int i = state->layer_count - 1; i >= 0; i--) {
            TextLayer *l = &state->layers[i];
            if (ix >= l->x && ix <= l->x + l->box_w &&
                iy >= l->y && iy <= l->y + l->box_h) {
                hit = i;
                break;
            }
        }

        state->active_layer = hit;
        app_state_break_edit(state);   /* новый выбор — новые шаги истории */
        state->text_drag_moved = false;
        if (hit >= 0) {
            TextLayer *l = &state->layers[hit];
            state->text_drag_off_x = ix - l->x;
            state->text_drag_off_y = iy - l->y;
            state->text_dragging = true;
        } else {
            state->text_dragging = false;
        }

        window_sync_text_ui(state);
        gtk_widget_queue_draw(widget);
        return TRUE;
    }

    if (state->tool == TOOL_LAYER) {
        double rix, riy;
        screen_to_image_raw(state, ev->x, ev->y, &rix, &riy);

        if (state->layer_crop_mode &&
            state->active_img_layer >= 0 && state->active_img_layer < state->img_layer_count) {
            const ImageLayer *l = &state->img_layers[state->active_img_layer];
            double clx = CLAMP(rix, l->x, l->x + l->width);
            double cly = CLAMP(riy, l->y, l->y + l->height);

            CropDragMode mode = crop_hit_test(state, ev->x, ev->y);
            state->crop.drag_mode = mode;
            state->crop.start_x = clx;
            state->crop.start_y = cly;
            state->crop.dragging = true;

            if (mode == CROP_DRAG_NEW) {
                state->crop.x = clx;
                state->crop.y = cly;
                state->crop.width = 0.0;
                state->crop.height = 0.0;
                state->crop.active = true;
            } else {
                state->crop.orig_x = state->crop.x;
                state->crop.orig_y = state->crop.y;
                state->crop.orig_w = state->crop.width;
                state->crop.orig_h = state->crop.height;
            }

            canvas_update_cursor(state, cursor_for_crop_mode(mode));
            gtk_widget_queue_draw(widget);
            layer_bar_sync_ui(state);
            return TRUE;
        }

        /* 1. Проверяем попадание в ручки активного видимого слоя */
        if (state->active_img_layer >= 0 && state->active_img_layer < state->img_layer_count &&
            state->img_layers[state->active_img_layer].visible) {
            ImageLayer *al = &state->img_layers[state->active_img_layer];
            CropDragMode hmode = rect_hit_test(state, al->x, al->y, al->width, al->height, ev->x, ev->y);
            if (hmode != CROP_DRAG_NEW && hmode != CROP_DRAG_MOVE) {
                state->layer_dragging = true;
                state->layer_drag_moved = false;
                state->layer_drag_mode = hmode;
                state->layer_drag_start_x = rix;
                state->layer_drag_start_y = riy;
                state->layer_orig_x = al->x;
                state->layer_orig_y = al->y;
                state->layer_orig_w = al->width;
                state->layer_orig_h = al->height;
                app_state_break_edit(state);
                canvas_update_cursor(state, cursor_for_crop_mode(hmode));
                gtk_widget_queue_draw(widget);
                return TRUE;
            }
        }

        /* 2. Иначе ищем верхний видимый слой под курсором */
        int hit = -1;
        for (int i = state->img_layer_count - 1; i >= 0; i--) {
            const ImageLayer *l = &state->img_layers[i];
            if (!l->visible) continue;
            if (rix >= l->x && rix <= l->x + l->width &&
                riy >= l->y && riy <= l->y + l->height) {
                hit = i;
                break;
            }
        }

        state->active_img_layer = hit;
        app_state_break_edit(state);
        state->layer_drag_moved = false;
        if (hit >= 0) {
            ImageLayer *l = &state->img_layers[hit];
            state->layer_dragging = true;
            state->layer_drag_mode = CROP_DRAG_MOVE;
            state->layer_drag_start_x = rix;
            state->layer_drag_start_y = riy;
            state->layer_orig_x = l->x;
            state->layer_orig_y = l->y;
            state->layer_orig_w = l->width;
            state->layer_orig_h = l->height;
            canvas_update_cursor(state, GDK_FLEUR);
        } else {
            state->layer_dragging = false;
            state->layer_drag_mode = CROP_DRAG_NONE;
            canvas_update_cursor(state, GDK_LEFT_PTR);
        }

        layer_bar_sync_ui(state);
        gtk_widget_queue_draw(widget);
        return TRUE;
    }

    return FALSE;
}

static gboolean on_motion_notify(GtkWidget *widget, GdkEventMotion *ev, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (!state->image) return FALSE;

    if (state->panning) {
        state->fit_to_window = false;
        state->pan_x = state->pan_orig_x + (ev->x - state->pan_start_x);
        state->pan_y = state->pan_orig_y + (ev->y - state->pan_start_y);
        gtk_widget_queue_draw(widget);
        return TRUE;
    }

    double ix, iy;
    screen_to_image(state, ev->x, ev->y, &ix, &iy);

    if (state->tool == TOOL_CROP) {
        if (state->crop.dragging) {
            update_crop_drag(state, ix, iy);
            gtk_widget_queue_draw(widget);
            window_update_ui(state);
            return TRUE;
        }
        CropDragMode hover = crop_hit_test(state, ev->x, ev->y);
        canvas_update_cursor(state, cursor_for_crop_mode(hover));
        return FALSE;
    }

    if (state->tool == TOOL_DRAW && state->draw_dragging) {
        state->draw_cur_x = ix;
        state->draw_cur_y = iy;
        if ((state->draw_kind == DRAW_PEN || state->draw_kind == DRAW_HIGHLIGHTER) &&
            state->draw_overlay) {
            draw_stroke_segment(state->draw_overlay, state->draw_kind,
                                state->draw_last_x, state->draw_last_y, ix, iy,
                                state->draw_color, state->draw_width);
            state->draw_last_x = ix;
            state->draw_last_y = iy;
        }
        gtk_widget_queue_draw(widget);
        return TRUE;
    }

    if (state->tool == TOOL_TEXT && state->text_dragging && state->active_layer >= 0) {
        TextLayer *l = &state->layers[state->active_layer];
        if (!state->text_drag_moved) {
            /* Записываем шаг только при реальном сдвиге непустого слоя */
            if (!text_layer_is_empty(l)) {
                app_state_checkpoint(state);
                window_update_ui(state);
            }
            state->text_drag_moved = true;
        }
        l->x = ix - state->text_drag_off_x;
        l->y = iy - state->text_drag_off_y;
        gtk_widget_queue_draw(widget);
        return TRUE;
    }

    if (state->tool == TOOL_LAYER) {
        double rix, riy;
        screen_to_image_raw(state, ev->x, ev->y, &rix, &riy);

        if (state->layer_crop_mode) {
            if (state->crop.dragging) {
                update_layer_crop_drag(state, rix, riy);
                gtk_widget_queue_draw(widget);
                layer_bar_sync_ui(state);
                return TRUE;
            }
            CropDragMode hover = crop_hit_test(state, ev->x, ev->y);
            canvas_update_cursor(state, cursor_for_crop_mode(hover));
            return FALSE;
        }

        if (state->layer_dragging &&
            state->active_img_layer >= 0 && state->active_img_layer < state->img_layer_count) {
            if (!state->layer_drag_moved) {
                app_state_checkpoint(state);
                window_update_ui(state);
                state->layer_drag_moved = true;
            }
            bool free_aspect = (ev->state & GDK_SHIFT_MASK) != 0;
            update_layer_transform_drag(state, rix, riy, free_aspect);
            gtk_widget_queue_draw(widget);
            layer_bar_sync_ui(state);
            return TRUE;
        }

        /* Подсказка курсором при наведении на ручки или слои */
        if (state->active_img_layer >= 0 && state->active_img_layer < state->img_layer_count &&
            state->img_layers[state->active_img_layer].visible) {
            const ImageLayer *al = &state->img_layers[state->active_img_layer];
            CropDragMode hover = rect_hit_test(state, al->x, al->y, al->width, al->height, ev->x, ev->y);
            if (hover != CROP_DRAG_NEW) {
                canvas_update_cursor(state, cursor_for_crop_mode(hover));
                return FALSE;
            }
        }
        bool over_any = false;
        for (int i = state->img_layer_count - 1; i >= 0; i--) {
            const ImageLayer *l = &state->img_layers[i];
            if (l->visible && rix >= l->x && rix <= l->x + l->width &&
                riy >= l->y && riy <= l->y + l->height) {
                over_any = true;
                break;
            }
        }
        canvas_update_cursor(state, over_any ? GDK_FLEUR : GDK_LEFT_PTR);
        return FALSE;
    }

    return FALSE;
}

static gboolean on_button_release(GtkWidget *widget, GdkEventButton *ev, gpointer user_data) {
    AppState *state = (AppState *)user_data;

    if (state->panning && (ev->button == GDK_BUTTON_MIDDLE || ev->button == GDK_BUTTON_PRIMARY)) {
        state->panning = false;
        canvas_update_cursor(state, default_cursor_for_tool(state));
        return TRUE;
    }

    if (ev->button != GDK_BUTTON_PRIMARY) return FALSE;

    if (state->tool == TOOL_CROP && state->crop.dragging) {
        state->crop.dragging = false;
        state->crop.drag_mode = CROP_DRAG_NONE;
        if (state->crop.width < 2.0 || state->crop.height < 2.0) {
            state->crop.active = false;
        }
        gtk_widget_queue_draw(widget);
        window_update_ui(state);
        return TRUE;
    }

    if (state->tool == TOOL_DRAW && state->draw_dragging) {
        state->draw_dragging = false;
        bool ok = commit_draw_operation(state);
        gtk_widget_queue_draw(widget);
        window_update_ui(state);
        if (!ok) {
            gtk_label_set_text(GTK_LABEL(state->ui->status_label),
                               "Недостаточно памяти: рисунок не применён");
        }
        return TRUE;
    }

    if (state->tool == TOOL_TEXT && state->text_dragging) {
        state->text_dragging = false;
        window_update_ui(state);
        return TRUE;
    }

    if (state->tool == TOOL_LAYER) {
        if (state->layer_crop_mode && state->crop.dragging) {
            state->crop.dragging = false;
            state->crop.drag_mode = CROP_DRAG_NONE;
            if (state->crop.width < 2.0 || state->crop.height < 2.0) {
                state->crop.active = false;
            }
            gtk_widget_queue_draw(widget);
            layer_bar_sync_ui(state);
            return TRUE;
        }
        if (state->layer_dragging) {
            state->layer_dragging = false;
            state->layer_drag_mode = CROP_DRAG_NONE;
            canvas_update_cursor(state, default_cursor_for_tool(state));
            layer_bar_sync_ui(state);
            window_update_ui(state);
            return TRUE;
        }
    }

    return FALSE;
}

static gboolean on_canvas_scroll(GtkWidget *widget, GdkEventScroll *event, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (!state->image || !(event->state & GDK_CONTROL_MASK)) {
        return FALSE;
    }

    double factor = 1.0;
    if (event->direction == GDK_SCROLL_UP) {
        factor = 1.15;
    } else if (event->direction == GDK_SCROLL_DOWN) {
        factor = 1.0 / 1.15;
    } else if (event->direction == GDK_SCROLL_SMOOTH) {
        if (fabs(event->delta_y) < 1e-6) {
            return FALSE;
        }
        factor = pow(1.15, -event->delta_y);
    } else {
        return FALSE;
    }

    double ix = (event->x - state->offset_x) / state->zoom;
    double iy = (event->y - state->offset_y) / state->zoom;

    state->fit_to_window = false;
    state->zoom = CLAMP(state->zoom * factor, 0.05, 8.0);

    int view_w = gtk_widget_get_allocated_width(widget);
    int view_h = gtk_widget_get_allocated_height(widget);
    int img_w = cairo_image_surface_get_width(state->image);
    int img_h = cairo_image_surface_get_height(state->image);

    state->pan_x = event->x - ix * state->zoom - (view_w - img_w * state->zoom) / 2.0;
    state->pan_y = event->y - iy * state->zoom - (view_h - img_h * state->zoom) / 2.0;

    gtk_widget_queue_draw(widget);
    window_update_ui(state);
    return TRUE;
}

static void on_canvas_size_allocate(GtkWidget *widget, GtkAllocation *alloc, gpointer user_data) {
    (void)widget;
    AppState *state = (AppState *)user_data;
    if (state->fit_to_window && state->image) {
        if (canvas_update_fit_zoom(state, alloc->width, alloc->height)) {
            window_update_ui(state);
        }
    }
}

GtkWidget *canvas_create(AppState *state) {
    GtkWidget *area = gtk_drawing_area_new();
    gtk_widget_set_hexpand(area, TRUE);
    gtk_widget_set_vexpand(area, TRUE);
    gtk_widget_add_events(area, GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK |
                                GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK |
                                GDK_POINTER_MOTION_MASK);

    g_signal_connect(area, "draw", G_CALLBACK(on_canvas_draw), state);
    g_signal_connect(area, "size-allocate", G_CALLBACK(on_canvas_size_allocate), state);
    g_signal_connect(area, "scroll-event", G_CALLBACK(on_canvas_scroll), state);
    g_signal_connect(area, "button-press-event", G_CALLBACK(on_button_press), state);
    g_signal_connect(area, "motion-notify-event", G_CALLBACK(on_motion_notify), state);
    g_signal_connect(area, "button-release-event", G_CALLBACK(on_button_release), state);
    return area;
}

void canvas_fit_to_window(AppState *state) {
    if (!state || !state->ui || !state->ui->canvas) return;
    state->fit_to_window = true;
    state->pan_x = 0.0;
    state->pan_y = 0.0;
    canvas_update_fit_zoom(state,
                           gtk_widget_get_allocated_width(state->ui->canvas),
                           gtk_widget_get_allocated_height(state->ui->canvas));
    gtk_widget_queue_draw(state->ui->canvas);
}

void canvas_reset_zoom(AppState *state, double zoom) {
    if (!state || !state->ui || !state->ui->canvas) return;
    state->fit_to_window = false;
    state->zoom = CLAMP(zoom, 0.05, 8.0);
    state->pan_x = 0.0;
    state->pan_y = 0.0;
    gtk_widget_queue_draw(state->ui->canvas);
}

void canvas_crop_apply_aspect(AppState *state) {
    if (!state || !state->image || state->tool != TOOL_CROP || !state->crop.active) {
        return;
    }
    double aspect = crop_target_aspect(state);
    if (aspect <= 0.0) {
        return;
    }

    int img_w = cairo_image_surface_get_width(state->image);
    int img_h = cairo_image_surface_get_height(state->image);
    CropRect *c = &state->crop;
    crop_geom_refit_aspect(&c->x, &c->y, &c->width, &c->height, aspect, img_w, img_h);

    if (state->ui && state->ui->canvas) {
        gtk_widget_queue_draw(state->ui->canvas);
    }
    window_update_ui(state);
}
