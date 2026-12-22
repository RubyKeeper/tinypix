#include "app_state.h"
#include <pango/pangocairo.h>
#include <math.h>
#include <stdlib.h>

#define PLACEHOLDER_TEXT  "Текст..."
#define DEFAULT_FONT_SIZE 32.0

/* --- Снимки для истории --- */

typedef struct {
    cairo_surface_t *image;        /* ссылка, а не копия пикселей */
    TextLayer       *layers;
    int              layer_count;
    ImageLayer      *img_layers;
    int              img_layer_count;
    uint64_t         rev;
} Snapshot;

static void text_layer_free_data(TextLayer *l) {
    g_free(l->content);
    g_free(l->font_family);
    l->content = NULL;
    l->font_family = NULL;
}

static TextLayer text_layer_copy(const TextLayer *l) {
    TextLayer c = *l;
    c.content = g_strdup(l->content);
    c.font_family = g_strdup(l->font_family);
    return c;
}

static void snapshot_free(gpointer data) {
    Snapshot *s = (Snapshot *)data;
    if (!s) return;
    if (s->image) cairo_surface_destroy(s->image);
    for (int i = 0; i < s->layer_count; i++) {
        text_layer_free_data(&s->layers[i]);
    }
    g_free(s->layers);
    for (int i = 0; i < s->img_layer_count; i++) {
        if (s->img_layers[i].surface) {
            cairo_surface_destroy(s->img_layers[i].surface);
        }
    }
    g_free(s->img_layers);
    g_free(s);
}

static Snapshot *snapshot_take(const AppState *state) {
    Snapshot *s = g_new0(Snapshot, 1);
    s->image = state->image ? cairo_surface_reference(state->image) : NULL;
    s->rev = state->rev;
    s->layer_count = state->layer_count;
    if (s->layer_count > 0) {
        s->layers = g_new(TextLayer, (gsize)s->layer_count);
        for (int i = 0; i < s->layer_count; i++) {
            s->layers[i] = text_layer_copy(&state->layers[i]);
        }
    }
    s->img_layer_count = state->img_layer_count;
    if (s->img_layer_count > 0) {
        s->img_layers = g_new(ImageLayer, (gsize)s->img_layer_count);
        for (int i = 0; i < s->img_layer_count; i++) {
            s->img_layers[i] = state->img_layers[i];
            if (s->img_layers[i].surface) {
                cairo_surface_reference(s->img_layers[i].surface);
            }
        }
    }
    return s;
}

/* Переносит данные снимка в state и освобождает сам снимок */
static void snapshot_restore(AppState *state, Snapshot *s) {
    if (state->image) cairo_surface_destroy(state->image);
    state->image = s->image;
    s->image = NULL;
    state->rev = s->rev;

    int prev_active = state->active_layer;
    app_state_clear_layers(state);
    for (int i = 0; i < s->layer_count; i++) {
        state->layers[i] = s->layers[i];   /* строки переходят во владение state */
    }
    state->layer_count = s->layer_count;
    s->layer_count = 0;

    int prev_active_img = state->active_img_layer;
    app_state_clear_img_layers(state);
    for (int i = 0; i < s->img_layer_count; i++) {
        state->img_layers[i] = s->img_layers[i]; /* ссылки переходят во владение state */
    }
    state->img_layer_count = s->img_layer_count;
    s->img_layer_count = 0;

    snapshot_free(s);

    state->active_layer = MIN(prev_active, state->layer_count - 1);
    state->active_img_layer = MIN(prev_active_img, state->img_layer_count - 1);
    state->layer_crop_mode = false;
    state->preview_layer_idx = -1;
    app_state_sync_modified(state);
}

/* --- Состояние --- */

AppState *app_state_new(void) {
    AppState *state = calloc(1, sizeof(AppState));
    if (!state) return NULL;

    state->history = history_new(snapshot_free);
    state->save_quality = 92;
    state->zoom = 1.0;
    state->fit_to_window = true;
    state->tool = TOOL_VIEW;
    state->current_cursor = GDK_LEFT_PTR;
    state->active_layer = -1;
    state->active_img_layer = -1;
    state->preview_layer_idx = -1;
    state->rev = 1;
    state->clean_rev = 1;
    state->next_rev = 1;

    state->draw_kind = DRAW_PEN;
    state->draw_color = (GdkRGBA){ 0.92, 0.22, 0.22, 1.0 };
    state->draw_width = 4.0;
    state->draw_fill = false;

    app_state_break_edit(state);
    return state;
}

void app_state_free(AppState *state) {
    if (!state) return;
    app_state_clear_layers(state);
    app_state_clear_img_layers(state);
    /* История первой: она держит ссылки на поверхности */
    history_free(state->history);
    if (state->checker_pattern) cairo_pattern_destroy(state->checker_pattern);
    if (state->draw_overlay) cairo_surface_destroy(state->draw_overlay);
    if (state->preview_image) cairo_surface_destroy(state->preview_image);
    if (state->image) cairo_surface_destroy(state->image);
    g_free(state->filepath);
    g_free(state->ui);
    free(state);
}

void app_state_mark_clean(AppState *state) {
    if (!state) return;
    state->clean_rev = state->rev;
    state->modified = false;
    app_state_break_edit(state);
}

void app_state_sync_modified(AppState *state) {
    if (!state) return;
    state->modified = (state->rev != state->clean_rev);
}

void app_state_set_image(AppState *state, cairo_surface_t *new_img, const char *path) {
    if (!state) return;
    if (state->preview_image) {
        cairo_surface_destroy(state->preview_image);
        state->preview_image = NULL;
    }
    state->preview_layer_idx = -1;
    if (state->draw_overlay) {
        cairo_surface_destroy(state->draw_overlay);
        state->draw_overlay = NULL;
    }
    if (state->image) {
        cairo_surface_destroy(state->image);
    }
    state->image = new_img;
    app_state_break_edit(state);

    if (path) {
        g_free(state->filepath);
        state->filepath = g_strdup(path);
        history_clear(state->history);
        app_state_clear_layers(state);
        app_state_clear_img_layers(state);
        state->rev = ++state->next_rev;
        app_state_mark_clean(state);
        state->fit_to_window = true;
        state->pan_x = 0.0;
        state->pan_y = 0.0;
    }
}

void app_state_set_new_image(AppState *state, cairo_surface_t *new_img) {
    if (!state) return;
    g_free(state->filepath);
    state->filepath = NULL;
    history_clear(state->history);
    app_state_clear_layers(state);
    app_state_clear_img_layers(state);
    app_state_set_image(state, new_img, NULL);
    state->rev = ++state->next_rev;
    state->clean_rev = 0; /* Безымянное/новое изображение не сохранено */
    state->modified = true;
    state->fit_to_window = true;
    state->pan_x = 0.0;
    state->pan_y = 0.0;
}

/* --- История --- */

void app_state_break_edit(AppState *state) {
    if (!state) return;
    state->last_edit = EDIT_NONE;
    state->last_edit_layer = -1;
}

void app_state_checkpoint(AppState *state) {
    if (!state || !state->image) return;
    history_push(state->history, snapshot_take(state));
    state->rev = ++state->next_rev;
    app_state_sync_modified(state);
    app_state_break_edit(state);
}

void app_state_checkpoint_edit(AppState *state, EditKind kind) {
    if (!state) return;
    bool is_img_edit = (kind == EDIT_LAYER_OPACITY || kind == EDIT_LAYER_NUDGE);
    int cur_layer = is_img_edit ? state->active_img_layer : state->active_layer;
    if (kind != EDIT_NONE && state->last_edit == kind &&
        state->last_edit_layer == cur_layer) {
        return;   /* продолжение той же правки — шаг уже записан */
    }
    app_state_checkpoint(state);
    state->last_edit = kind;
    state->last_edit_layer = cur_layer;
}

bool app_state_undo(AppState *state) {
    if (!state || !history_can_undo(state->history)) return false;
    Snapshot *prev = history_undo(state->history, snapshot_take(state));
    if (!prev) return false;
    snapshot_restore(state, prev);
    app_state_break_edit(state);
    return true;
}

bool app_state_redo(AppState *state) {
    if (!state || !history_can_redo(state->history)) return false;
    Snapshot *next = history_redo(state->history, snapshot_take(state));
    if (!next) return false;
    snapshot_restore(state, next);
    app_state_break_edit(state);
    return true;
}

/* --- Текстовые слои --- */

bool text_layer_is_empty(const TextLayer *l) {
    return !(l->content && *l->content);
}

int app_state_add_layer(AppState *state, double x, double y) {
    if (!state || state->layer_count >= MAX_TEXT_LAYERS) {
        return -1;
    }

    int idx = state->layer_count++;
    TextLayer *l = &state->layers[idx];
    /* Пустой: на холсте виден плейсхолдер, в файл не попадает, пока не введён текст */
    l->content = g_strdup("");
    l->font_family = g_strdup("Sans");
    l->font_size = DEFAULT_FONT_SIZE;
    l->bold = false;
    l->italic = false;
    l->align = TEXT_ALIGN_LEFT;
    l->outline = false;
    l->shadow = false;
    l->color = (GdkRGBA){ 1.0, 1.0, 1.0, 1.0 };
    l->outline_color = (GdkRGBA){ 0.0, 0.0, 0.0, 1.0 };
    l->x = x;
    l->y = y;
    l->box_w = 0.0;
    l->box_h = 0.0;

    state->active_layer = idx;
    app_state_break_edit(state);
    return idx;
}

void app_state_remove_layer(AppState *state, int idx) {
    if (!state || idx < 0 || idx >= state->layer_count) {
        return;
    }

    text_layer_free_data(&state->layers[idx]);

    for (int i = idx + 1; i < state->layer_count; i++) {
        state->layers[i - 1] = state->layers[i];
    }
    state->layer_count--;

    if (state->active_layer > idx) {
        state->active_layer--;            /* выбранный слой съехал на одну позицию */
    } else if (state->active_layer >= state->layer_count) {
        state->active_layer = state->layer_count - 1;
    }
    app_state_break_edit(state);
}

void app_state_remove_empty_layers(AppState *state) {
    if (!state) return;
    for (int i = state->layer_count - 1; i >= 0; i--) {
        if (text_layer_is_empty(&state->layers[i])) {
            app_state_remove_layer(state, i);
        }
    }
}

void app_state_clear_layers(AppState *state) {
    if (!state) return;
    for (int i = 0; i < state->layer_count; i++) {
        text_layer_free_data(&state->layers[i]);
    }
    state->layer_count = 0;
    state->active_layer = -1;
    state->text_dragging = false;
}

bool app_state_move_layer(AppState *state, int idx, int delta) {
    if (!state || idx < 0 || idx >= state->layer_count) return false;
    int target = idx + delta;
    if (target < 0 || target >= state->layer_count || target == idx) return false;

    app_state_checkpoint(state);
    TextLayer tmp = state->layers[idx];
    state->layers[idx] = state->layers[target];
    state->layers[target] = tmp;
    if (state->active_layer == idx) state->active_layer = target;
    else if (state->active_layer == target) state->active_layer = idx;
    return true;
}

static double text_layer_font_size(const TextLayer *l) {
    return (l->font_size > 0.0) ? l->font_size : DEFAULT_FONT_SIZE;
}

static PangoLayout *text_layer_layout(cairo_t *cr, const TextLayer *l, const char *txt) {
    PangoLayout *layout = pango_cairo_create_layout(cr);
    pango_layout_set_text(layout, txt, -1);

    PangoAlignment p_align = PANGO_ALIGN_LEFT;
    if (l->align == TEXT_ALIGN_CENTER) p_align = PANGO_ALIGN_CENTER;
    else if (l->align == TEXT_ALIGN_RIGHT) p_align = PANGO_ALIGN_RIGHT;
    pango_layout_set_alignment(layout, p_align);

    PangoFontDescription *desc = pango_font_description_new();
    pango_font_description_set_family(desc, (l->font_family && *l->font_family) ? l->font_family : "Sans");
    pango_font_description_set_size(desc, (gint)lround(text_layer_font_size(l) * PANGO_SCALE));
    pango_font_description_set_weight(desc, l->bold ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL);
    pango_font_description_set_style(desc, l->italic ? PANGO_STYLE_ITALIC : PANGO_STYLE_NORMAL);
    pango_layout_set_font_description(layout, desc);
    pango_font_description_free(desc);
    return layout;
}

void text_layer_measure(const TextLayer *l, double *out_w, double *out_h) {
    /* Меряем на обычной поверхности без масштаба — как при сохранении (flatten) */
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
    cairo_t *cr = cairo_create(s);
    PangoLayout *layout = text_layer_layout(cr, l, text_layer_is_empty(l) ? PLACEHOLDER_TEXT : l->content);

    int tw = 0, th = 0;
    pango_layout_get_pixel_size(layout, &tw, &th);
    if (out_w) *out_w = (double)tw;
    if (out_h) *out_h = (double)th;

    g_object_unref(layout);
    cairo_destroy(cr);
    cairo_surface_destroy(s);
}

void text_layer_render(cairo_t *cr, const TextLayer *l, bool show_placeholder, double *out_w, double *out_h) {
    bool is_empty = text_layer_is_empty(l);
    if (is_empty && !show_placeholder) {
        return;
    }

    double fsize = text_layer_font_size(l);
    PangoLayout *layout = text_layer_layout(cr, l, is_empty ? PLACEHOLDER_TEXT : l->content);

    int tw = 0, th = 0;
    pango_layout_get_pixel_size(layout, &tw, &th);
    if (out_w) *out_w = (double)tw;
    if (out_h) *out_h = (double)th;

    double alpha_mul = is_empty ? 0.4 : 1.0;

    cairo_save(cr);

    /* 1. Тень */
    if (l->shadow) {
        double off = fmax(1.5, fsize * 0.06);
        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.55 * alpha_mul);
        cairo_move_to(cr, l->x + off, l->y + off);
        pango_cairo_show_layout(cr, layout);
    }

    /* 2. Обводка + основной текст */
    if (l->outline) {
        double stroke_w = fmax(2.0, fsize * 0.12);
        cairo_new_path(cr);
        cairo_move_to(cr, l->x, l->y);
        pango_cairo_layout_path(cr, layout);

        cairo_set_line_width(cr, stroke_w);
        cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
        cairo_set_source_rgba(cr, l->outline_color.red, l->outline_color.green,
                              l->outline_color.blue, l->outline_color.alpha * alpha_mul);
        cairo_stroke_preserve(cr);

        cairo_set_source_rgba(cr, l->color.red, l->color.green,
                              l->color.blue, l->color.alpha * alpha_mul);
        cairo_fill(cr);
    } else {
        cairo_set_source_rgba(cr, l->color.red, l->color.green,
                              l->color.blue, l->color.alpha * alpha_mul);
        cairo_move_to(cr, l->x, l->y);
        pango_cairo_show_layout(cr, layout);
    }

    cairo_restore(cr);
    g_object_unref(layout);
}

/* --- Слои-изображения --- */

int app_state_add_img_layer(AppState *state, cairo_surface_t *surface) {
    if (!state || !state->image || !surface || state->img_layer_count >= MAX_IMAGE_LAYERS) {
        return -1;
    }
    int sw = cairo_image_surface_get_width(surface);
    int sh = cairo_image_surface_get_height(surface);
    if (sw <= 0 || sh <= 0) {
        return -1;
    }

    app_state_checkpoint(state);

    int cw = cairo_image_surface_get_width(state->image);
    int ch = cairo_image_surface_get_height(state->image);
    double dw = (double)sw;
    double dh = (double)sh;

    /* Если накладываемая картинка крупнее холста — мягко вписываем в 85% холста,
     * сохраняя исходное разрешение поверхности для качественного ресайза. */
    if (dw > cw * 0.85 || dh > ch * 0.85) {
        double scale = fmin((cw * 0.85) / dw, (ch * 0.85) / dh);
        dw = fmax(1.0, round(dw * scale));
        dh = fmax(1.0, round(dh * scale));
    }

    int idx = state->img_layer_count++;
    ImageLayer *l = &state->img_layers[idx];
    l->surface = surface;
    l->width = dw;
    l->height = dh;
    l->x = floor(((double)cw - dw) / 2.0);
    l->y = floor(((double)ch - dh) / 2.0);
    l->opacity = 1.0;
    l->visible = true;

    state->active_img_layer = idx;
    state->layer_crop_mode = false;
    app_state_break_edit(state);
    return idx;
}

void app_state_remove_img_layer(AppState *state, int idx) {
    if (!state || idx < 0 || idx >= state->img_layer_count) {
        return;
    }

    if (state->img_layers[idx].surface) {
        cairo_surface_destroy(state->img_layers[idx].surface);
    }

    for (int i = idx + 1; i < state->img_layer_count; i++) {
        state->img_layers[i - 1] = state->img_layers[i];
    }
    state->img_layer_count--;

    if (state->active_img_layer > idx) {
        state->active_img_layer--;
    } else if (state->active_img_layer >= state->img_layer_count) {
        state->active_img_layer = state->img_layer_count - 1;
    }
    state->layer_crop_mode = false;
    state->layer_dragging = false;
    app_state_break_edit(state);
}

void app_state_clear_img_layers(AppState *state) {
    if (!state) return;
    for (int i = 0; i < state->img_layer_count; i++) {
        if (state->img_layers[i].surface) {
            cairo_surface_destroy(state->img_layers[i].surface);
            state->img_layers[i].surface = NULL;
        }
    }
    state->img_layer_count = 0;
    state->active_img_layer = -1;
    state->layer_crop_mode = false;
    state->layer_dragging = false;
    state->layer_drag_moved = false;
}

bool app_state_move_img_layer(AppState *state, int idx, int delta) {
    if (!state || idx < 0 || idx >= state->img_layer_count) return false;
    int target = idx + delta;
    if (target < 0 || target >= state->img_layer_count || target == idx) return false;

    app_state_checkpoint(state);
    ImageLayer tmp = state->img_layers[idx];
    state->img_layers[idx] = state->img_layers[target];
    state->img_layers[target] = tmp;
    if (state->active_img_layer == idx) state->active_img_layer = target;
    else if (state->active_img_layer == target) state->active_img_layer = idx;
    return true;
}

void image_layer_render(cairo_t *cr, const ImageLayer *l,
                        cairo_surface_t *override_surf, bool pixel_nearest) {
    if (!cr || !l || !l->visible || l->opacity <= 0.0) return;
    cairo_surface_t *surf = override_surf ? override_surf : l->surface;
    if (!surf || l->width <= 0.0 || l->height <= 0.0) return;

    int sw = cairo_image_surface_get_width(surf);
    int sh = cairo_image_surface_get_height(surf);
    if (sw <= 0 || sh <= 0) return;

    cairo_save(cr);
    cairo_rectangle(cr, l->x, l->y, l->width, l->height);
    cairo_clip(cr);

    cairo_translate(cr, l->x, l->y);
    cairo_scale(cr, l->width / (double)sw, l->height / (double)sh);
    cairo_set_source_surface(cr, surf, 0, 0);
    cairo_pattern_t *pat = cairo_get_source(cr);
    cairo_pattern_set_extend(pat, CAIRO_EXTEND_PAD);
    cairo_pattern_set_filter(pat, pixel_nearest ? CAIRO_FILTER_NEAREST : CAIRO_FILTER_BILINEAR);

    if (l->opacity >= 1.0 - 1e-6) {
        cairo_paint(cr);
    } else {
        cairo_paint_with_alpha(cr, l->opacity);
    }
    cairo_restore(cr);
}

bool app_state_crop_img_layer(AppState *state, int idx,
                              double crop_x, double crop_y,
                              double crop_w, double crop_h) {
    if (!state || idx < 0 || idx >= state->img_layer_count) return false;
    ImageLayer *l = &state->img_layers[idx];
    if (!l->surface || l->width <= 0.0 || l->height <= 0.0) return false;

    double x0 = fmax(l->x, crop_x);
    double y0 = fmax(l->y, crop_y);
    double x1 = fmin(l->x + l->width, crop_x + crop_w);
    double y1 = fmin(l->y + l->height, crop_y + crop_h);
    if (x1 - x0 < 1.0 || y1 - y0 < 1.0) return false;

    int sw = cairo_image_surface_get_width(l->surface);
    int sh = cairo_image_surface_get_height(l->surface);
    double sx = (double)sw / l->width;
    double sy = (double)sh / l->height;

    int src_x0 = CLAMP((int)lround((x0 - l->x) * sx), 0, sw - 1);
    int src_y0 = CLAMP((int)lround((y0 - l->y) * sy), 0, sh - 1);
    int src_x1 = CLAMP((int)lround((x1 - l->x) * sx), src_x0 + 1, sw);
    int src_y1 = CLAMP((int)lround((y1 - l->y) * sy), src_y0 + 1, sh);
    int src_w = src_x1 - src_x0;
    int src_h = src_y1 - src_y0;

    cairo_surface_t *cropped = image_ops_crop(l->surface, src_x0, src_y0, src_w, src_h);
    if (!cropped) return false;

    app_state_checkpoint(state);
    cairo_surface_destroy(l->surface);
    l->surface = cropped;
    l->x += (double)src_x0 / sx;
    l->y += (double)src_y0 / sy;
    l->width = fmax(1.0, (double)src_w / sx);
    l->height = fmax(1.0, (double)src_h / sy);
    state->layer_crop_mode = false;
    return true;
}

bool app_state_rotate_img_layer(AppState *state, int idx, bool clockwise) {
    if (!state || idx < 0 || idx >= state->img_layer_count) return false;
    ImageLayer *l = &state->img_layers[idx];
    if (!l->surface) return false;

    cairo_surface_t *rot = image_ops_rotate_90(l->surface, clockwise);
    if (!rot) return false;

    app_state_checkpoint(state);
    double cx = l->x + l->width / 2.0;
    double cy = l->y + l->height / 2.0;
    double new_w = l->height;
    double new_h = l->width;

    cairo_surface_destroy(l->surface);
    l->surface = rot;
    l->width = new_w;
    l->height = new_h;
    l->x = cx - new_w / 2.0;
    l->y = cy - new_h / 2.0;
    state->layer_crop_mode = false;
    return true;
}

bool app_state_flip_img_layer(AppState *state, int idx, bool horizontal) {
    if (!state || idx < 0 || idx >= state->img_layer_count) return false;
    ImageLayer *l = &state->img_layers[idx];
    if (!l->surface) return false;

    cairo_surface_t *flipped = image_ops_flip(l->surface, horizontal);
    if (!flipped) return false;

    app_state_checkpoint(state);
    cairo_surface_destroy(l->surface);
    l->surface = flipped;
    return true;
}

bool app_state_merge_img_layer(AppState *state, int idx) {
    if (!state || !state->image || idx < 0 || idx >= state->img_layer_count) return false;
    ImageLayer *l = &state->img_layers[idx];
    if (!l->visible) return false;

    cairo_surface_t *merged = image_ops_clone(state->image);
    if (!merged) return false;

    cairo_t *cr = cairo_create(merged);
    image_layer_render(cr, l, NULL, false);
    cairo_destroy(cr);

    app_state_checkpoint(state);
    cairo_surface_destroy(state->image);
    state->image = merged;
    app_state_remove_img_layer(state, idx);
    return true;
}

cairo_surface_t *app_state_flatten(const AppState *state) {
    if (!state || !state->image) return NULL;

    int w = cairo_image_surface_get_width(state->image);
    int h = cairo_image_surface_get_height(state->image);

    cairo_surface_t *flat = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    if (cairo_surface_status(flat) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(flat);
        return NULL;
    }
    cairo_t *cr = cairo_create(flat);

    cairo_set_source_surface(cr, state->image, 0, 0);
    cairo_paint(cr);

    for (int i = 0; i < state->img_layer_count; i++) {
        image_layer_render(cr, &state->img_layers[i], NULL, false);
    }

    for (int i = 0; i < state->layer_count; i++) {
        text_layer_render(cr, &state->layers[i], false, NULL, NULL);
    }

    cairo_destroy(cr);
    return flat;
}

/* --- Слои при операциях над изображением --- */

void app_state_layers_crop(AppState *state, int x, int y) {
    if (!state) return;
    for (int i = 0; i < state->img_layer_count; i++) {
        state->img_layers[i].x -= x;
        state->img_layers[i].y -= y;
    }
    for (int i = 0; i < state->layer_count; i++) {
        state->layers[i].x -= x;
        state->layers[i].y -= y;
    }
}

void app_state_layers_scale(AppState *state, double sx, double sy) {
    if (!state) return;
    for (int i = 0; i < state->img_layer_count; i++) {
        ImageLayer *l = &state->img_layers[i];
        l->x *= sx;
        l->y *= sy;
        l->width = fmax(1.0, l->width * sx);
        l->height = fmax(1.0, l->height * sy);
    }
    /* При непропорциональном ресайзе шрифт масштабируем по среднему геометрическому */
    double fscale = sqrt(sx * sy);
    for (int i = 0; i < state->layer_count; i++) {
        TextLayer *l = &state->layers[i];
        l->x *= sx;
        l->y *= sy;
        l->font_size = fmax(1.0, text_layer_font_size(l) * fscale);
    }
}

void app_state_layers_rotate_90(AppState *state, bool clockwise, int old_w, int old_h) {
    if (!state) return;
    for (int i = 0; i < state->img_layer_count; i++) {
        ImageLayer *l = &state->img_layers[i];
        cairo_surface_t *rot = l->surface ? image_ops_rotate_90(l->surface, clockwise) : NULL;
        double cx = l->x + l->width / 2.0;
        double cy = l->y + l->height / 2.0;
        double ncx = clockwise ? old_h - cy : cy;
        double ncy = clockwise ? cx : old_w - cx;
        if (rot) {
            cairo_surface_destroy(l->surface);
            l->surface = rot;
            double new_w = l->height;
            double new_h = l->width;
            l->width = new_w;
            l->height = new_h;
        }
        l->x = ncx - l->width / 2.0;
        l->y = ncy - l->height / 2.0;
    }
    for (int i = 0; i < state->layer_count; i++) {
        TextLayer *l = &state->layers[i];
        double bw, bh;
        text_layer_measure(l, &bw, &bh);
        double cx = l->x + bw / 2.0;
        double cy = l->y + bh / 2.0;

        /* Те же формулы, что у image_ops_rotate_90 */
        double ncx = clockwise ? old_h - cy : cy;
        double ncy = clockwise ? cx : old_w - cx;

        l->x = ncx - bw / 2.0;
        l->y = ncy - bh / 2.0;
    }
}

void app_state_layers_flip(AppState *state, bool horizontal, int w, int h) {
    if (!state) return;
    for (int i = 0; i < state->img_layer_count; i++) {
        ImageLayer *l = &state->img_layers[i];
        cairo_surface_t *flipped = l->surface ? image_ops_flip(l->surface, horizontal) : NULL;
        if (flipped) {
            cairo_surface_destroy(l->surface);
            l->surface = flipped;
        }
        if (horizontal) {
            l->x = w - (l->x + l->width);
        } else {
            l->y = h - (l->y + l->height);
        }
    }
    for (int i = 0; i < state->layer_count; i++) {
        TextLayer *l = &state->layers[i];
        double bw, bh;
        text_layer_measure(l, &bw, &bh);
        if (horizontal) {
            l->x = w - (l->x + bw);
        } else {
            l->y = h - (l->y + bh);
        }
    }
}
