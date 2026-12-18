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
    snapshot_free(s);

    state->active_layer = MIN(prev_active, state->layer_count - 1);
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
    if (kind != EDIT_NONE && state->last_edit == kind &&
        state->last_edit_layer == state->active_layer) {
        return;   /* продолжение той же правки — шаг уже записан */
    }
    app_state_checkpoint(state);
    state->last_edit = kind;
    state->last_edit_layer = state->active_layer;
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

    for (int i = 0; i < state->layer_count; i++) {
        text_layer_render(cr, &state->layers[i], false, NULL, NULL);
    }

    cairo_destroy(cr);
    return flat;
}

/* --- Слои при операциях над изображением --- */

void app_state_layers_crop(AppState *state, int x, int y) {
    if (!state) return;
    for (int i = 0; i < state->layer_count; i++) {
        state->layers[i].x -= x;
        state->layers[i].y -= y;
    }
}

void app_state_layers_scale(AppState *state, double sx, double sy) {
    if (!state) return;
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
