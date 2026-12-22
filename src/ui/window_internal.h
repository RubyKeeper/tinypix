#ifndef TINYPIX_WINDOW_INTERNAL_H
#define TINYPIX_WINDOW_INTERNAL_H

#include <gtk/gtk.h>
#include "app_state.h"

struct WindowUi {
    GtkWidget *window;
    GtkWidget *canvas;
    GtkWidget *status_label;
    GtkWidget *btn_save;
    GtkWidget *btn_save_as;
    GtkWidget *btn_undo;
    GtkWidget *btn_redo;
    GtkWidget *btn_copy;
    GtkWidget *btn_resize;
    GtkWidget *btn_canvas_size;
    GtkWidget *btn_color_adjust;
    GtkWidget *btn_rot_l;
    GtkWidget *btn_rot_r;
    GtkWidget *btn_flip_h;
    GtkWidget *btn_flip_v;
    GtkWidget *btn_zoom_fit;
    GtkWidget *btn_zoom_100;
    GtkWidget *btn_info;
    GtkWidget *info_popover;
    GtkWidget *info_label;
    GtkWidget *btn_recent;
    GtkWidget *recent_popover;
    GtkWidget *recent_box;

    GtkWidget *btn_crop;
    GtkWidget *crop_revealer;
    GtkWidget *crop_info_label;
    GtkWidget *crop_aspect_combo;

    GtkWidget     *btn_text;
    GtkWidget     *text_revealer;
    GtkWidget     *text_view;
    GtkTextBuffer *text_buffer;
    GtkWidget     *text_font_combo;
    GtkWidget     *text_size_spin;
    GtkWidget     *text_bold_btn;
    GtkWidget     *text_italic_btn;
    GtkWidget     *text_align_left_btn;
    GtkWidget     *text_align_center_btn;
    GtkWidget     *text_align_right_btn;
    GtkWidget     *text_color_btn;
    GtkWidget     *text_outline_btn;
    GtkWidget     *text_outline_color_btn;
    GtkWidget     *text_shadow_btn;
    GtkWidget     *btn_text_up;
    GtkWidget     *btn_text_down;
    GtkWidget     *btn_text_del;

    GtkWidget *btn_draw;
    GtkWidget *draw_revealer;
    GtkWidget *draw_kind_combo;
    GtkWidget *draw_color_btn;
    GtkWidget *draw_width_spin;
    GtkWidget *draw_fill_btn;

    GtkWidget *btn_layer;
    GtkWidget *layer_revealer;
    GtkWidget *layer_combo;
    GtkWidget *btn_layer_vis;
    GtkWidget *btn_layer_up;
    GtkWidget *btn_layer_down;
    GtkWidget *btn_layer_merge;
    GtkWidget *btn_layer_del;
    GtkWidget *btn_layer_crop;
    GtkWidget *btn_layer_crop_apply;
    GtkWidget *btn_layer_crop_cancel;
    GtkWidget *btn_layer_resize;
    GtkWidget *btn_layer_rot_l;
    GtkWidget *btn_layer_rot_r;
    GtkWidget *btn_layer_flip_h;
    GtkWidget *btn_layer_flip_v;
    GtkWidget *btn_layer_color;
    GtkWidget *layer_opacity_scale;
    GtkWidget *layer_info_label;

    GtkWidget *canvas_overlay;
    GtkWidget *floating_toolbar;
    GtkWidget *floating_tools_box;
    GtkWidget *btn_toggle_tools;
    GtkWidget *float_crop_btn;
    GtkWidget *float_text_btn;
    GtkWidget *float_draw_btn;
    GtkWidget *float_layer_btn;
    GtkWidget *float_color_btn;

    /* Состояние перетаскивания плавающей панели */
    gboolean toolbar_dragging;
    gdouble  drag_start_root_x;
    gdouble  drag_start_root_y;
    gint     drag_orig_x;
    gint     drag_orig_y;
    gint     toolbar_x;
    gint     toolbar_y;
};

/* Общие действия главного окна (window.c) */
void window_show_error_for(GtkWindow *parent, const char *msg);
void window_show_error(AppState *state, const char *msg);
void window_set_tool(AppState *state, ToolMode mode);
void window_rotate_image(AppState *state, bool clockwise);
void window_resize_image(AppState *state);
void window_color_adjust(AppState *state);
void window_color_adjust_layer(AppState *state);
void window_apply_crop(AppState *state);
void window_apply_layer_crop(AppState *state);
void window_paste_as_layer(AppState *state);
void window_add_layer_from_file(AppState *state);
void window_add_layer_from_path(AppState *state, const char *filepath);

/* Сохранение и подтверждение несохранённых правок (save_dialog.c) */
bool save_dialog_run_as(AppState *state);
bool save_dialog_save_current(AppState *state);
bool save_dialog_confirm_unsaved(AppState *state);

/* Контекстная панель текстовых слоёв (text_bar.c) */
GtkWidget *text_bar_create(AppState *state);
void       text_bar_sync_ui(AppState *state);
void       text_bar_delete_active(AppState *state);

/* Контекстная панель слоёв-изображений (layer_bar.c) */
GtkWidget *layer_bar_create(AppState *state);
void       layer_bar_sync_ui(AppState *state);
void       layer_bar_delete_active(AppState *state);
void       layer_bar_resize_active(AppState *state);

/* Контекстные панели обрезки и рисования (tool_bars.c) */
GtkWidget *crop_bar_create(AppState *state);
GtkWidget *draw_bar_create(AppState *state);
void       draw_bar_sync_ui(AppState *state);

/* Плавающая панель инструментов (floating_toolbar.c) */
GtkWidget *floating_toolbar_create(AppState *state);
void       floating_toolbar_sync_color(AppState *state);
gboolean   floating_toolbar_get_child_position(GtkOverlay *overlay, GtkWidget *widget,
                                               GdkRectangle *allocation, AppState *state);

#endif /* TINYPIX_WINDOW_INTERNAL_H */
