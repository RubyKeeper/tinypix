#ifndef TINYPIX_APP_STATE_H
#define TINYPIX_APP_STATE_H

#include <gdk/gdk.h>
#include <stdbool.h>
#include <stdint.h>
#include "core/history.h"
#include "core/image_ops.h"

#define MAX_TEXT_LAYERS  32
#define MAX_IMAGE_LAYERS 32

/* Непрозрачная структура виджетов GTK (определена в src/ui/window_internal.h).
 * Ядро и тесты не зависят от конкретных виджетов интерфейса. */
typedef struct WindowUi WindowUi;

typedef enum {
    TOOL_VIEW = 0,
    TOOL_CROP,
    TOOL_TEXT,
    TOOL_DRAW,
    TOOL_LAYER
} ToolMode;

typedef enum {
    TEXT_ALIGN_LEFT = 0,
    TEXT_ALIGN_CENTER,
    TEXT_ALIGN_RIGHT
} TextAlign;

typedef enum {
    CROP_ASPECT_FREE = 0,
    CROP_ASPECT_1_1,
    CROP_ASPECT_4_3,
    CROP_ASPECT_16_9,
    CROP_ASPECT_ORIGINAL
} CropAspect;

typedef enum {
    CROP_DRAG_NONE = 0,
    CROP_DRAG_NEW,
    CROP_DRAG_MOVE,
    CROP_DRAG_NW,
    CROP_DRAG_N,
    CROP_DRAG_NE,
    CROP_DRAG_E,
    CROP_DRAG_SE,
    CROP_DRAG_S,
    CROP_DRAG_SW,
    CROP_DRAG_W
} CropDragMode;

/* Правки, которые склеиваются в один шаг истории, если идут подряд в одном слое.
 * Иначе каждая напечатанная буква была бы отдельным Undo. */
typedef enum {
    EDIT_NONE = 0,
    EDIT_TEXT,
    EDIT_FONT_FAMILY,
    EDIT_FONT_SIZE,
    EDIT_LAYER_OPACITY,
    EDIT_LAYER_NUDGE
} EditKind;

typedef struct {
    double       start_x;
    double       start_y;
    double       orig_x;
    double       orig_y;
    double       orig_w;
    double       orig_h;
    double       x;
    double       y;
    double       width;
    double       height;
    bool         active;
    bool         dragging;
    CropDragMode drag_mode;
    CropAspect   aspect;
} CropRect;

typedef struct {
    char     *content;
    char     *font_family;
    double    font_size;   /* pt; дробный, чтобы ресайз туда-обратно не копил ошибку округления */
    bool      bold;
    bool      italic;
    TextAlign align;
    bool      outline;
    bool      shadow;
    GdkRGBA   color;
    GdkRGBA   outline_color;
    double    x;           /* левый верхний угол, в пикселях изображения */
    double    y;
    double    box_w;       /* кеш размеров с последней отрисовки (для попадания мышью) */
    double    box_h;
} TextLayer;

typedef struct {
    cairo_surface_t *surface;  /* неизменяемая поверхность слоя (copy-on-write, как state->image) */
    double           x;        /* левый верхний угол на холсте, в пикселях */
    double           y;
    double           width;    /* отображаемый размер на холсте, в пикселях */
    double           height;
    double           opacity;  /* 0.0 .. 1.0 */
    bool             visible;
} ImageLayer;

typedef struct {
    /* Данные изображения.
     * ВАЖНО: state->image неизменяемо. Операции создают новую поверхность и заменяют
     * указатель; история хранит ссылки на те же поверхности, поэтому рисовать прямо
     * в state->image нельзя — испортятся шаги Undo. */
    cairo_surface_t *image;
    cairo_surface_t *preview_image; /* временный предпросмотр (цветокоррекция) */
    int              preview_layer_idx; /* -1 = предпросмотр фона, >= 0 = слой img_layers[idx] */
    char            *filepath;
    bool             modified;
    uint64_t         rev;
    uint64_t         clean_rev;
    uint64_t         next_rev;
    int              save_quality;
    HistoryStack    *history;
    EditKind         last_edit;     /* для склейки шагов истории */
    int              last_edit_layer;

    /* Навигация и отображение на холсте */
    double           zoom;
    double           offset_x;
    double           offset_y;
    double           pan_x;
    double           pan_y;
    bool             fit_to_window;
    bool             panning;
    double           pan_start_x;
    double           pan_start_y;
    double           pan_orig_x;
    double           pan_orig_y;
    bool             space_down;
    GdkCursorType    current_cursor;
    cairo_pattern_t *checker_pattern;

    /* Текущий инструмент */
    ToolMode tool;
    CropRect crop;

    /* Рисование и аннотации */
    DrawToolKind     draw_kind;
    GdkRGBA          draw_color;
    double           draw_width;
    bool             draw_fill;
    bool             draw_dragging;
    double           draw_start_x;
    double           draw_start_y;
    double           draw_cur_x;
    double           draw_cur_y;
    double           draw_last_x;
    double           draw_last_y;
    cairo_surface_t *draw_overlay;

    /* Текстовые слои */
    TextLayer layers[MAX_TEXT_LAYERS];
    int       layer_count;
    int       active_layer;      /* -1, если ничего не выбрано */
    bool      text_dragging;
    bool      text_drag_moved;   /* шаг истории для текущего перетаскивания уже записан */
    double    text_drag_off_x;
    double    text_drag_off_y;
    bool      ui_updating;       /* Защита от цикла сигналов при смене слоя */

    /* Слои-изображения (поверх фона, под текстовыми слоями) */
    ImageLayer   img_layers[MAX_IMAGE_LAYERS];
    int          img_layer_count;
    int          active_img_layer; /* -1, если ничего не выбрано */
    bool         layer_crop_mode;  /* true, когда включена обрезка активного слоя */
    bool         layer_dragging;
    bool         layer_drag_moved; /* шаг истории для текущего перетаскивания/ресайза уже записан */
    CropDragMode layer_drag_mode;
    double       layer_drag_start_x;
    double       layer_drag_start_y;
    double       layer_orig_x;
    double       layer_orig_y;
    double       layer_orig_w;
    double       layer_orig_h;

    /* Виджеты GTK (NULL в headless-тестах) */
    WindowUi *ui;
} AppState;

AppState        *app_state_new(void);
void             app_state_free(AppState *state);
void             app_state_set_image(AppState *state, cairo_surface_t *new_img, const char *path);
void             app_state_set_new_image(AppState *state, cairo_surface_t *new_img);
void             app_state_mark_clean(AppState *state);
void             app_state_sync_modified(AppState *state);

/* Текстовые слои. Пустой слой ни на что не влияет (не попадает в файл),
 * поэтому его добавление и удаление не помечают документ изменённым. */
int              app_state_add_layer(AppState *state, double x, double y);
void             app_state_remove_layer(AppState *state, int idx);
void             app_state_remove_empty_layers(AppState *state);
void             app_state_clear_layers(AppState *state);
bool             app_state_move_layer(AppState *state, int idx, int delta);
bool             text_layer_is_empty(const TextLayer *l);
void             text_layer_render(cairo_t *cr, const TextLayer *l, bool show_placeholder, double *out_w, double *out_h);
void             text_layer_measure(const TextLayer *l, double *out_w, double *out_h);
cairo_surface_t *app_state_flatten(const AppState *state);

/* Слои-изображения. app_state_add_img_layer забирает владение surface только при успехе (>= 0). */
int              app_state_add_img_layer(AppState *state, cairo_surface_t *surface);
void             app_state_remove_img_layer(AppState *state, int idx);
void             app_state_clear_img_layers(AppState *state);
bool             app_state_move_img_layer(AppState *state, int idx, int delta);
bool             app_state_crop_img_layer(AppState *state, int idx,
                                          double crop_x, double crop_y,
                                          double crop_w, double crop_h);
bool             app_state_rotate_img_layer(AppState *state, int idx, bool clockwise);
bool             app_state_flip_img_layer(AppState *state, int idx, bool horizontal);
bool             app_state_merge_img_layer(AppState *state, int idx);
void             image_layer_render(cairo_t *cr, const ImageLayer *l,
                                    cairo_surface_t *override_surf, bool pixel_nearest);

/* Пересчёт слоёв под операцию над изображением (вызывать после замены state->image).
 * Текст остаётся горизонтальным, на новое место переезжает центр его рамки;
 * слои-изображения поворачиваются и отражаются вместе с холстом. */
void             app_state_layers_crop(AppState *state, int x, int y);
void             app_state_layers_scale(AppState *state, double sx, double sy);
void             app_state_layers_rotate_90(AppState *state, bool clockwise, int old_w, int old_h);
void             app_state_layers_flip(AppState *state, bool horizontal, int w, int h);

/* История: снимок = изображение + все текстовые слои + номер ревизии.
 * checkpoint вызывается ПЕРЕД изменением. */
void             app_state_checkpoint(AppState *state);
void             app_state_checkpoint_edit(AppState *state, EditKind kind);
void             app_state_break_edit(AppState *state);
bool             app_state_undo(AppState *state);
bool             app_state_redo(AppState *state);

#endif /* TINYPIX_APP_STATE_H */
