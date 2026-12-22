#include "ui/window.h"
#include "ui/window_internal.h"
#include "ui/canvas.h"
#include "ui/dialogs.h"
#include "core/image_io.h"
#include "core/image_ops.h"
#include "core/recent.h"
#include <math.h>
#include <string.h>

GtkWidget *window_get_widget(const AppState *state) {
    return (state && state->ui) ? state->ui->window : NULL;
}

void window_show_error_for(GtkWindow *parent, const char *msg) {
    GtkWidget *dlg = gtk_message_dialog_new(
        parent,
        GTK_DIALOG_MODAL,
        GTK_MESSAGE_ERROR,
        GTK_BUTTONS_CLOSE,
        "%s", msg
    );
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

void window_show_error(AppState *state, const char *msg) {
    window_show_error_for(GTK_WINDOW(state->ui->window), msg);
}

void window_sync_text_ui(AppState *state) {
    text_bar_sync_ui(state);
}

/* --- Информация о файле и обновление интерфейса --- */

static void update_info_popover(AppState *state) {
    WindowUi *ui = state->ui;
    if (!ui || !ui->info_label) return;
    if (!state->image) {
        gtk_label_set_text(GTK_LABEL(ui->info_label), "Нет открытого изображения");
        return;
    }

    int w = cairo_image_surface_get_width(state->image);
    int h = cairo_image_surface_get_height(state->image);
    double mp = ((double)w * (double)h) / 1000000.0;
    bool alpha = image_io_surface_has_alpha(state->image);

    const char *fmt = state->filepath ? image_io_save_format(state->filepath) : NULL;
    const char *fmt_str = fmt ? fmt : "растровое изображение";

    char *size_str = g_strdup("не сохранён");
    if (state->filepath) {
        GFile *gf = g_file_new_for_path(state->filepath);
        GFileInfo *fi = g_file_query_info(gf, G_FILE_ATTRIBUTE_STANDARD_SIZE,
                                          G_FILE_QUERY_INFO_NONE, NULL, NULL);
        if (fi) {
            goffset bytes = g_file_info_get_size(fi);
            g_free(size_str);
            size_str = g_format_size((guint64)bytes);
            g_object_unref(fi);
        }
        g_object_unref(gf);
    }

    char *txt = g_strdup_printf(
        "Путь: %s\nРазрешение: %d × %d px (%.2f Мп)\nФормат: %s\nАльфа-канал: %s\nРазмер на диске: %s\nСлоёв-изображений: %d\nСлоёв текста: %d",
        state->filepath ? state->filepath : "Безымянное",
        w, h, mp, fmt_str,
        alpha ? "да (прозрачность)" : "нет",
        size_str,
        state->img_layer_count,
        state->layer_count
    );
    gtk_label_set_text(GTK_LABEL(ui->info_label), txt);
    g_free(txt);
    g_free(size_str);
}

void window_update_ui(AppState *state) {
    WindowUi *ui = state->ui;
    if (!ui || !ui->window) return;

    GtkHeaderBar *hb = GTK_HEADER_BAR(gtk_window_get_titlebar(GTK_WINDOW(ui->window)));

    if (state->filepath) {
        char *base = g_path_get_basename(state->filepath);
        char *title = g_strdup_printf("%s%s — TinyPix", state->modified ? "*" : "", base);
        gtk_header_bar_set_title(hb, title);
        g_free(base);
        g_free(title);
    } else if (state->image) {
        gtk_header_bar_set_title(hb, state->modified ? "*Безымянное — TinyPix" : "Безымянное — TinyPix");
    } else {
        gtk_header_bar_set_title(hb, "TinyPix");
    }

    if (state->image) {
        int w = cairo_image_surface_get_width(state->image);
        int h = cairo_image_surface_get_height(state->image);
        char *status = g_strdup_printf("%d × %d px  |  %.0f%%  |  Слоёв: %d  |  Текст: %d",
                                       w, h, state->zoom * 100.0,
                                       state->img_layer_count, state->layer_count);
        gtk_label_set_text(GTK_LABEL(ui->status_label), status);
        g_free(status);
    } else {
        gtk_label_set_text(GTK_LABEL(ui->status_label), "Нет изображения");
    }

    if (state->tool == TOOL_CROP && state->crop.active) {
        char *info = g_strdup_printf("Обрезка: (%d, %d) — %d × %d px",
                                     (int)round(state->crop.x),
                                     (int)round(state->crop.y),
                                     (int)round(state->crop.width),
                                     (int)round(state->crop.height));
        gtk_label_set_text(GTK_LABEL(ui->crop_info_label), info);
        g_free(info);
    } else {
        gtk_label_set_text(GTK_LABEL(ui->crop_info_label),
                           "Выделите область или потяните за ручки (Enter — применить, Esc — отмена)");
    }

    bool has_img = (state->image != NULL);
    gtk_widget_set_sensitive(ui->btn_save, has_img);
    gtk_widget_set_sensitive(ui->btn_save_as, has_img);
    gtk_widget_set_sensitive(ui->btn_copy, has_img);
    gtk_widget_set_sensitive(ui->btn_crop, has_img);
    gtk_widget_set_sensitive(ui->btn_text, has_img);
    gtk_widget_set_sensitive(ui->btn_draw, has_img);
    gtk_widget_set_sensitive(ui->btn_layer, has_img);
    gtk_widget_set_sensitive(ui->btn_resize, has_img);
    gtk_widget_set_sensitive(ui->btn_canvas_size, has_img);
    gtk_widget_set_sensitive(ui->btn_color_adjust, has_img);
    gtk_widget_set_sensitive(ui->btn_rot_l, has_img);
    gtk_widget_set_sensitive(ui->btn_rot_r, has_img);
    gtk_widget_set_sensitive(ui->btn_flip_h, has_img);
    gtk_widget_set_sensitive(ui->btn_flip_v, has_img);
    gtk_widget_set_sensitive(ui->btn_zoom_fit, has_img);
    gtk_widget_set_sensitive(ui->btn_zoom_100, has_img);
    gtk_widget_set_sensitive(ui->btn_info, has_img);
    if (ui->floating_tools_box) {
        gtk_widget_set_sensitive(ui->floating_tools_box, has_img);
    }
    gtk_widget_set_sensitive(ui->btn_undo, history_can_undo(state->history));
    gtk_widget_set_sensitive(ui->btn_redo, history_can_redo(state->history));
}

void window_set_tool(AppState *state, ToolMode mode) {
    WindowUi *ui = state->ui;
    if (!state->image && mode != TOOL_VIEW) {
        mode = TOOL_VIEW;
    }

    /* Пустые слои (с плейсхолдером «Текст...») при выходе из инструмента не нужны */
    if (state->tool == TOOL_TEXT && mode != TOOL_TEXT) {
        app_state_remove_empty_layers(state);
    }

    if (state->draw_overlay) {
        cairo_surface_destroy(state->draw_overlay);
        state->draw_overlay = NULL;
    }

    app_state_break_edit(state);
    state->tool = mode;
    state->crop.active = false;
    state->crop.dragging = false;
    state->crop.drag_mode = CROP_DRAG_NONE;
    state->text_dragging = false;
    state->draw_dragging = false;
    state->layer_crop_mode = false;
    state->layer_dragging = false;
    state->layer_drag_moved = false;
    state->layer_drag_mode = CROP_DRAG_NONE;

    if (mode == TOOL_TEXT && state->image) {
        if (state->layer_count == 0) {
            double x = cairo_image_surface_get_width(state->image) * 0.1;
            double y = cairo_image_surface_get_height(state->image) * 0.1;
            app_state_add_layer(state, x, y);
        } else if (state->active_layer < 0) {
            state->active_layer = state->layer_count - 1;
        }
        text_bar_sync_ui(state);
        gtk_widget_grab_focus(ui->text_view);
    } else if (mode == TOOL_DRAW) {
        draw_bar_sync_ui(state);
    } else if (mode == TOOL_LAYER) {
        if (state->img_layer_count > 0 && state->active_img_layer < 0) {
            state->active_img_layer = state->img_layer_count - 1;
        }
        layer_bar_sync_ui(state);
    }

    state->ui_updating = true;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->btn_crop), mode == TOOL_CROP);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->btn_text), mode == TOOL_TEXT);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->btn_draw), mode == TOOL_DRAW);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->btn_layer), mode == TOOL_LAYER);
    if (ui->float_crop_btn) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->float_crop_btn), mode == TOOL_CROP);
    }
    if (ui->float_text_btn) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->float_text_btn), mode == TOOL_TEXT);
    }
    if (ui->float_draw_btn) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->float_draw_btn), mode == TOOL_DRAW);
    }
    if (ui->float_layer_btn) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->float_layer_btn), mode == TOOL_LAYER);
    }
    state->ui_updating = false;

    gtk_revealer_set_reveal_child(GTK_REVEALER(ui->crop_revealer), mode == TOOL_CROP);
    gtk_revealer_set_reveal_child(GTK_REVEALER(ui->text_revealer), mode == TOOL_TEXT);
    gtk_revealer_set_reveal_child(GTK_REVEALER(ui->draw_revealer), mode == TOOL_DRAW);
    gtk_revealer_set_reveal_child(GTK_REVEALER(ui->layer_revealer), mode == TOOL_LAYER);

    GdkCursorType cur = GDK_LEFT_PTR;
    if (mode == TOOL_CROP || mode == TOOL_DRAW) cur = GDK_CROSSHAIR;
    else if (mode == TOOL_TEXT) cur = GDK_FLEUR;
    canvas_update_cursor(state, cur);

    gtk_widget_queue_draw(ui->canvas);
    window_update_ui(state);
}

/* --- Открытие, новый холст, недавние файлы и буфер обмена --- */

void window_open_file(AppState *state, const char *filepath) {
    GError *err = NULL;
    cairo_surface_t *img = image_io_load(filepath, &err);
    if (!img) {
        window_show_error(state, err ? err->message : "Не удалось открыть файл");
        g_clear_error(&err);
        return;
    }

    app_state_set_image(state, img, filepath);
    recent_files_add(filepath);
    canvas_fit_to_window(state);
    window_set_tool(state, TOOL_VIEW);
    text_bar_sync_ui(state);
    layer_bar_sync_ui(state);
}

bool window_request_open(AppState *state, const char *filepath) {
    if (!save_dialog_confirm_unsaved(state)) {
        return false;
    }
    window_open_file(state, filepath);
    return true;
}

static void on_new_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    AppState *state = (AppState *)user_data;
    if (!save_dialog_confirm_unsaved(state)) {
        return;
    }

    int nw = 1280, nh = 720;
    GdkRGBA bg = { 1.0, 1.0, 1.0, 1.0 };
    if (!dialogs_show_new_image(GTK_WINDOW(state->ui->window), &nw, &nh, &bg)) {
        return;
    }

    cairo_surface_t *surf = image_ops_create_solid(nw, nh, bg);
    if (!surf) return;

    app_state_set_new_image(state, surf);
    canvas_fit_to_window(state);
    window_set_tool(state, TOOL_VIEW);
    text_bar_sync_ui(state);
    layer_bar_sync_ui(state);
}

static GtkFileFilter *create_image_file_filter(void) {
    GtkFileFilter *filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "Изображения (PNG, JPEG, WebP, BMP, GIF)");
    gtk_file_filter_add_pixbuf_formats(filter);
    gtk_file_filter_add_pattern(filter, "*.webp");
    gtk_file_filter_add_pattern(filter, "*.WEBP");
    return filter;
}

static cairo_surface_t *pixbuf_to_surface(GdkPixbuf *pixbuf) {
    if (!pixbuf) return NULL;
    int w = gdk_pixbuf_get_width(pixbuf);
    int h = gdk_pixbuf_get_height(pixbuf);
    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    if (cairo_surface_status(surf) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(surf);
        return NULL;
    }
    cairo_t *cr = cairo_create(surf);
    gdk_cairo_set_source_pixbuf(cr, pixbuf, 0, 0);
    cairo_paint(cr);
    cairo_destroy(cr);
    return surf;
}

static void on_open_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    AppState *state = (AppState *)user_data;

    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        "Открыть изображение",
        GTK_WINDOW(state->ui->window),
        GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Отмена", GTK_RESPONSE_CANCEL,
        "_Открыть", GTK_RESPONSE_ACCEPT,
        NULL
    );

    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), create_image_file_filter());

    char *chosen_path = NULL;
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        chosen_path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
    }
    gtk_widget_destroy(dlg);

    if (chosen_path) {
        window_request_open(state, chosen_path);
        g_free(chosen_path);
    }
}

static void populate_recent_popover(AppState *state);

static void on_recent_item_clicked(GtkButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    const char *path = (const char *)g_object_get_data(G_OBJECT(btn), "recent-path");
    gtk_popover_popdown(GTK_POPOVER(state->ui->recent_popover));
    if (path) {
        window_request_open(state, path);
    }
}

static void on_recent_clear_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    AppState *state = (AppState *)user_data;
    recent_files_clear();
    populate_recent_popover(state);
    gtk_popover_popdown(GTK_POPOVER(state->ui->recent_popover));
}

static void populate_recent_popover(AppState *state) {
    WindowUi *ui = state->ui;
    if (!ui || !ui->recent_box) return;

    GList *children = gtk_container_get_children(GTK_CONTAINER(ui->recent_box));
    for (GList *l = children; l; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(children);

    GPtrArray *items = recent_files_load();
    if (items->len == 0) {
        GtkWidget *empty = gtk_label_new("Список недавних файлов пуст");
        gtk_widget_set_margin_start(empty, 8);
        gtk_widget_set_margin_end(empty, 8);
        gtk_widget_set_margin_top(empty, 6);
        gtk_widget_set_margin_bottom(empty, 6);
        gtk_style_context_add_class(gtk_widget_get_style_context(empty), "dim-label");
        gtk_box_pack_start(GTK_BOX(ui->recent_box), empty, FALSE, FALSE, 0);
    } else {
        for (guint i = 0; i < items->len; i++) {
            const char *path = (const char *)g_ptr_array_index(items, i);
            char *base = g_path_get_basename(path);
            GtkWidget *btn = gtk_button_new_with_label(base);
            g_free(base);
            gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
            gtk_widget_set_halign(gtk_bin_get_child(GTK_BIN(btn)), GTK_ALIGN_START);
            gtk_widget_set_tooltip_text(btn, path);
            g_object_set_data_full(G_OBJECT(btn), "recent-path", g_strdup(path), g_free);
            g_signal_connect(btn, "clicked", G_CALLBACK(on_recent_item_clicked), state);
            gtk_box_pack_start(GTK_BOX(ui->recent_box), btn, FALSE, FALSE, 0);
        }

        gtk_box_pack_start(GTK_BOX(ui->recent_box),
                           gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 2);
        GtkWidget *btn_clr = gtk_button_new_with_label("Очистить список");
        gtk_button_set_relief(GTK_BUTTON(btn_clr), GTK_RELIEF_NONE);
        g_signal_connect(btn_clr, "clicked", G_CALLBACK(on_recent_clear_clicked), state);
        gtk_box_pack_start(GTK_BOX(ui->recent_box), btn_clr, FALSE, FALSE, 0);
    }

    g_ptr_array_unref(items);
    gtk_widget_show_all(ui->recent_box);
}

static void on_recent_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (gtk_toggle_button_get_active(btn)) {
        populate_recent_popover(state);
    }
}

static void on_save_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    save_dialog_save_current((AppState *)user_data);
}

static void on_save_as_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    save_dialog_run_as((AppState *)user_data);
}

static void copy_to_clipboard(AppState *state) {
    if (!state->image) return;

    cairo_surface_t *flat = app_state_flatten(state);
    if (!flat) return;

    int w = cairo_image_surface_get_width(flat);
    int h = cairo_image_surface_get_height(flat);
    GdkPixbuf *pixbuf = gdk_pixbuf_get_from_surface(flat, 0, 0, w, h);
    cairo_surface_destroy(flat);

    if (!pixbuf) return;

    GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    gtk_clipboard_set_image(cb, pixbuf);
    gtk_clipboard_store(cb);

    g_object_unref(pixbuf);
    gtk_label_set_text(GTK_LABEL(state->ui->status_label), "Изображение скопировано в буфер обмена");
}

static void paste_from_clipboard(AppState *state) {
    GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    GdkPixbuf *pixbuf = gtk_clipboard_wait_for_image(cb);
    if (!pixbuf) {
        gtk_label_set_text(GTK_LABEL(state->ui->status_label), "В буфере обмена нет изображения");
        return;
    }

    if (!save_dialog_confirm_unsaved(state)) {
        g_object_unref(pixbuf);
        return;
    }

    cairo_surface_t *surf = pixbuf_to_surface(pixbuf);
    g_object_unref(pixbuf);
    if (!surf) {
        window_show_error(state, "Недостаточно памяти для вставки изображения");
        return;
    }

    app_state_set_new_image(state, surf);
    canvas_fit_to_window(state);
    window_set_tool(state, TOOL_VIEW);
    text_bar_sync_ui(state);
    layer_bar_sync_ui(state);
}

void window_add_layer_from_path(AppState *state, const char *filepath) {
    if (!state || !filepath) return;
    if (!state->image) {
        window_request_open(state, filepath);
        return;
    }

    GError *err = NULL;
    cairo_surface_t *img = image_io_load(filepath, &err);
    if (!img) {
        window_show_error(state, err ? err->message : "Не удалось открыть файл");
        g_clear_error(&err);
        return;
    }

    if (app_state_add_img_layer(state, img) < 0) {
        cairo_surface_destroy(img);
        gtk_label_set_text(GTK_LABEL(state->ui->status_label),
                           "Достигнут лимит слоёв-изображений");
        return;
    }

    if (state->tool != TOOL_LAYER) {
        window_set_tool(state, TOOL_LAYER);
    } else {
        layer_bar_sync_ui(state);
        gtk_widget_queue_draw(state->ui->canvas);
        window_update_ui(state);
    }
}

void window_add_layer_from_file(AppState *state) {
    if (!state || !state->image) return;

    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        "Добавить слой из файла",
        GTK_WINDOW(state->ui->window),
        GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Отмена", GTK_RESPONSE_CANCEL,
        "_Добавить", GTK_RESPONSE_ACCEPT,
        NULL
    );

    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), create_image_file_filter());

    char *chosen_path = NULL;
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        chosen_path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
    }
    gtk_widget_destroy(dlg);

    if (chosen_path) {
        window_add_layer_from_path(state, chosen_path);
        g_free(chosen_path);
    }
}

void window_paste_as_layer(AppState *state) {
    if (!state) return;
    if (!state->image) {
        paste_from_clipboard(state);
        return;
    }

    GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    GdkPixbuf *pixbuf = gtk_clipboard_wait_for_image(cb);
    if (!pixbuf) {
        gtk_label_set_text(GTK_LABEL(state->ui->status_label), "В буфере обмена нет изображения");
        return;
    }

    cairo_surface_t *surf = pixbuf_to_surface(pixbuf);
    g_object_unref(pixbuf);
    if (!surf) {
        window_show_error(state, "Недостаточно памяти для вставки слоя");
        return;
    }

    if (app_state_add_img_layer(state, surf) < 0) {
        cairo_surface_destroy(surf);
        gtk_label_set_text(GTK_LABEL(state->ui->status_label),
                           "Достигнут лимит слоёв-изображений");
        return;
    }

    if (state->tool != TOOL_LAYER) {
        window_set_tool(state, TOOL_LAYER);
    } else {
        layer_bar_sync_ui(state);
        gtk_widget_queue_draw(state->ui->canvas);
        window_update_ui(state);
    }
}

static void on_copy_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    copy_to_clipboard((AppState *)user_data);
}

static void on_paste_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    window_paste_as_layer((AppState *)user_data);
}

/* --- Undo / Redo и операции над изображением --- */

static void refresh_after_history(AppState *state) {
    state->crop.active = false;
    state->crop.dragging = false;
    state->crop.drag_mode = CROP_DRAG_NONE;
    state->draw_dragging = false;
    state->text_dragging = false;
    state->text_drag_moved = false;
    state->layer_crop_mode = false;
    state->layer_dragging = false;
    state->layer_drag_moved = false;
    state->layer_drag_mode = CROP_DRAG_NONE;
    state->preview_layer_idx = -1;
    if (state->draw_overlay) {
        cairo_surface_destroy(state->draw_overlay);
        state->draw_overlay = NULL;
    }
    if (state->fit_to_window) {
        canvas_fit_to_window(state);
    }
    text_bar_sync_ui(state);
    layer_bar_sync_ui(state);
    gtk_widget_queue_draw(state->ui->canvas);
    window_update_ui(state);
}

static void on_undo_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    AppState *state = (AppState *)user_data;
    if (app_state_undo(state)) {
        refresh_after_history(state);
    }
}

static void on_redo_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    AppState *state = (AppState *)user_data;
    if (app_state_redo(state)) {
        refresh_after_history(state);
    }
}

/* Записывает шаг истории и подменяет изображение. После true вызывающий
 * обязан пересчитать слои соответствующей app_state_layers_*() */
static bool apply_transform(AppState *state, cairo_surface_t *transformed) {
    if (!transformed) {
        gtk_label_set_text(GTK_LABEL(state->ui->status_label),
                           "Недостаточно памяти: операция не выполнена");
        return false;
    }

    if (state->tool != TOOL_VIEW) {
        window_set_tool(state, TOOL_VIEW);
    }

    app_state_checkpoint(state);
    cairo_surface_destroy(state->image);   /* снимок в истории держит свою ссылку */
    state->image = transformed;

    if (state->fit_to_window) {
        canvas_fit_to_window(state);
    }
    gtk_widget_queue_draw(state->ui->canvas);
    window_update_ui(state);
    return true;
}

void window_rotate_image(AppState *state, bool clockwise) {
    if (!state->image) return;
    int w = cairo_image_surface_get_width(state->image);
    int h = cairo_image_surface_get_height(state->image);
    if (apply_transform(state, image_ops_rotate_90(state->image, clockwise))) {
        app_state_layers_rotate_90(state, clockwise, w, h);
    }
}

static void flip_image(AppState *state, bool horizontal) {
    if (!state->image) return;
    int w = cairo_image_surface_get_width(state->image);
    int h = cairo_image_surface_get_height(state->image);
    if (apply_transform(state, image_ops_flip(state->image, horizontal))) {
        app_state_layers_flip(state, horizontal, w, h);
    }
}

void window_resize_image(AppState *state) {
    if (!state->image) return;

    if (state->tool != TOOL_VIEW) {
        window_set_tool(state, TOOL_VIEW);
    }

    int old_w = cairo_image_surface_get_width(state->image);
    int old_h = cairo_image_surface_get_height(state->image);
    int new_w = old_w;
    int new_h = old_h;

    if (!dialogs_show_resize(GTK_WINDOW(state->ui->window), old_w, old_h, &new_w, &new_h)) {
        return;
    }
    if (new_w == old_w && new_h == old_h) {
        return;
    }

    if (apply_transform(state, image_ops_resize(state->image, new_w, new_h))) {
        app_state_layers_scale(state, (double)new_w / old_w, (double)new_h / old_h);
    }
}

static void on_canvas_size_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    AppState *state = (AppState *)user_data;
    if (!state->image) return;

    if (state->tool != TOOL_VIEW) {
        window_set_tool(state, TOOL_VIEW);
    }

    int old_w = cairo_image_surface_get_width(state->image);
    int old_h = cairo_image_surface_get_height(state->image);
    int new_w = old_w, new_h = old_h;
    int off_x = 0, off_y = 0;
    GdkRGBA bg = { 0.0, 0.0, 0.0, 0.0 };

    if (!dialogs_show_canvas_size(GTK_WINDOW(state->ui->window), old_w, old_h,
                                  &new_w, &new_h, &off_x, &off_y, &bg)) {
        return;
    }
    if (new_w == old_w && new_h == old_h && off_x == 0 && off_y == 0) {
        return;
    }

    if (apply_transform(state, image_ops_canvas_size(state->image, new_w, new_h, off_x, off_y, bg))) {
        app_state_layers_crop(state, -off_x, -off_y);
    }
}

typedef struct {
    AppState         *state;
    cairo_surface_t  *src;
    bool              full_res;
    bool              valid;
    ColorAdjustParams params;
} ColorPreviewCtx;

static bool color_params_equal(const ColorAdjustParams *a, const ColorAdjustParams *b) {
    return fabs(a->brightness - b->brightness) < 1e-6 &&
           fabs(a->contrast   - b->contrast)   < 1e-6 &&
           fabs(a->saturation - b->saturation) < 1e-6 &&
           a->grayscale == b->grayscale &&
           a->invert    == b->invert;
}

static void on_color_preview(const ColorAdjustParams *params, gpointer user_data) {
    ColorPreviewCtx *ctx = (ColorPreviewCtx *)user_data;
    AppState *state = ctx->state;
    if (!ctx->src) return;
    if (state->preview_image) {
        cairo_surface_destroy(state->preview_image);
        state->preview_image = NULL;
    }
    state->preview_image = image_ops_color_adjust(ctx->src, params);
    ctx->params = *params;
    ctx->valid = (state->preview_image != NULL);
    gtk_widget_queue_draw(state->ui->canvas);
}

/* Общий диалог цветокоррекции с живым предпросмотром:
 * layer_idx < 0 — фон (state->image), layer_idx >= 0 — слой img_layers[layer_idx]. */
static void run_color_adjust_surface(AppState *state, cairo_surface_t *src, int layer_idx) {
    if (!state || !src) return;

    int w = cairo_image_surface_get_width(src);
    int h = cairo_image_surface_get_height(src);
    cairo_surface_t *preview_src = src;
    bool full_res = true;
    const int max_preview_dim = 1280;
    if ((int64_t)w * (int64_t)h > (int64_t)max_preview_dim * max_preview_dim) {
        double scale = (double)max_preview_dim / (double)MAX(w, h);
        int pw = MAX(1, (int)lround(w * scale));
        int ph = MAX(1, (int)lround(h * scale));
        cairo_surface_t *scaled = image_ops_resize(src, pw, ph);
        if (scaled) {
            preview_src = scaled;
            full_res = false;
        }
    }

    state->preview_layer_idx = layer_idx;

    ColorPreviewCtx pctx = {
        .state = state,
        .src = preview_src,
        .full_res = full_res,
        .valid = false,
        .params = { 0.0, 0.0, 0.0, false, false }
    };

    ColorAdjustParams params = { 0.0, 0.0, 0.0, false, false };
    bool accepted = dialogs_show_color_adjust(GTK_WINDOW(state->ui->window), &params,
                                              on_color_preview, &pctx);

    if (!full_res) {
        cairo_surface_destroy(preview_src);
    }

    if (accepted) {
        bool changed = (fabs(params.brightness) > 1e-4 || fabs(params.contrast) > 1e-4 ||
                        fabs(params.saturation) > 1e-4 || params.grayscale || params.invert);
        if (changed) {
            cairo_surface_t *result = NULL;
            if (pctx.valid && pctx.full_res && state->preview_image &&
                color_params_equal(&pctx.params, &params)) {
                result = state->preview_image;
                state->preview_image = NULL;
            } else {
                if (state->preview_image) {
                    cairo_surface_destroy(state->preview_image);
                    state->preview_image = NULL;
                }
                result = image_ops_color_adjust(src, &params);
            }

            if (layer_idx < 0) {
                apply_transform(state, result);
            } else if (result) {
                ImageLayer *l = &state->img_layers[layer_idx];
                app_state_checkpoint(state);
                cairo_surface_destroy(l->surface);
                l->surface = result;
                window_update_ui(state);
            } else {
                gtk_label_set_text(GTK_LABEL(state->ui->status_label),
                                   "Недостаточно памяти: операция не выполнена");
            }
        }
    }

    if (state->preview_image) {
        cairo_surface_destroy(state->preview_image);
        state->preview_image = NULL;
    }
    state->preview_layer_idx = -1;
    gtk_widget_queue_draw(state->ui->canvas);
}

void window_color_adjust(AppState *state) {
    if (!state || !state->image) return;
    if (state->tool != TOOL_VIEW) {
        window_set_tool(state, TOOL_VIEW);
    }
    run_color_adjust_surface(state, state->image, -1);
}

void window_color_adjust_layer(AppState *state) {
    if (!state || !state->image ||
        state->active_img_layer < 0 || state->active_img_layer >= state->img_layer_count) {
        return;
    }
    ImageLayer *l = &state->img_layers[state->active_img_layer];
    if (!l->surface || !l->visible) return;
    run_color_adjust_surface(state, l->surface, state->active_img_layer);
}

void window_apply_layer_crop(AppState *state) {
    if (!state || !state->image || state->tool != TOOL_LAYER ||
        !state->layer_crop_mode || !state->crop.active ||
        state->active_img_layer < 0 || state->active_img_layer >= state->img_layer_count) {
        return;
    }

    bool ok = app_state_crop_img_layer(state, state->active_img_layer,
                                       state->crop.x, state->crop.y,
                                       state->crop.width, state->crop.height);
    state->crop.active = false;
    state->crop.dragging = false;
    state->crop.drag_mode = CROP_DRAG_NONE;
    state->layer_crop_mode = false;
    canvas_update_cursor(state, GDK_LEFT_PTR);

    if (!ok) {
        gtk_label_set_text(GTK_LABEL(state->ui->status_label),
                           "Не удалось обрезать слой");
    }
    layer_bar_sync_ui(state);
    gtk_widget_queue_draw(state->ui->canvas);
    window_update_ui(state);
}

void window_apply_crop(AppState *state) {
    if (!state->image || state->tool != TOOL_CROP || !state->crop.active) {
        return;
    }

    int img_w = cairo_image_surface_get_width(state->image);
    int img_h = cairo_image_surface_get_height(state->image);

    int x = CLAMP((int)round(state->crop.x), 0, img_w - 1);
    int y = CLAMP((int)round(state->crop.y), 0, img_h - 1);
    int w = CLAMP((int)round(state->crop.width), 1, img_w - x);
    int h = CLAMP((int)round(state->crop.height), 1, img_h - y);

    if (apply_transform(state, image_ops_crop(state->image, x, y, w, h))) {
        app_state_layers_crop(state, x, y);
    }
}

/* --- Обработчики кнопок верхней и нижней панелей --- */

static void on_rotate_left_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    window_rotate_image((AppState *)user_data, false);
}

static void on_rotate_right_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    window_rotate_image((AppState *)user_data, true);
}

static void on_flip_h_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    flip_image((AppState *)user_data, true);
}

static void on_flip_v_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    flip_image((AppState *)user_data, false);
}

static void on_resize_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    window_resize_image((AppState *)user_data);
}

static void on_color_adjust_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    window_color_adjust((AppState *)user_data);
}

static void on_crop_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating) return;
    window_set_tool(state, gtk_toggle_button_get_active(btn) ? TOOL_CROP : TOOL_VIEW);
}

static void on_text_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating) return;
    window_set_tool(state, gtk_toggle_button_get_active(btn) ? TOOL_TEXT : TOOL_VIEW);
}

static void on_draw_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating) return;
    window_set_tool(state, gtk_toggle_button_get_active(btn) ? TOOL_DRAW : TOOL_VIEW);
}

static void on_layer_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating) return;
    window_set_tool(state, gtk_toggle_button_get_active(btn) ? TOOL_LAYER : TOOL_VIEW);
}

static void on_toggle_tools_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    gboolean visible = gtk_toggle_button_get_active(btn);
    gtk_widget_set_visible(state->ui->floating_toolbar, visible);
}

static void on_fit_zoom_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    AppState *state = (AppState *)user_data;
    if (!state->image) return;
    canvas_fit_to_window(state);
    window_update_ui(state);
}

static void on_one_to_one_zoom_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    AppState *state = (AppState *)user_data;
    if (!state->image) return;
    canvas_reset_zoom(state, 1.0);
    window_update_ui(state);
}

static void on_info_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (gtk_toggle_button_get_active(btn)) {
        update_info_popover(state);
    }
}

/* --- Drag-and-Drop, закрытие окна и горячие клавиши --- */

static void on_drag_data_received(
    GtkWidget *widget, GdkDragContext *ctx, gint x, gint y,
    GtkSelectionData *data, guint info, guint time, gpointer user_data
) {
    (void)widget; (void)x; (void)y; (void)info;
    AppState *state = (AppState *)user_data;
    gboolean ok = FALSE;

    gchar **uris = gtk_selection_data_get_uris(data);
    if (uris && uris[0]) {
        for (int i = 0; uris[i] != NULL; i++) {
            gchar *path = g_filename_from_uri(uris[i], NULL, NULL);
            if (!path) continue;
            if (state->image) {
                window_add_layer_from_path(state, path);
                ok = TRUE;
            } else {
                ok = window_request_open(state, path);
                if (!ok) {
                    g_free(path);
                    break;
                }
            }
            g_free(path);
        }
        g_strfreev(uris);
    }
    gtk_drag_finish(ctx, ok, FALSE, time);
}

static gboolean on_window_delete_event(GtkWidget *widget, GdkEvent *event, gpointer user_data) {
    (void)widget;
    (void)event;
    AppState *state = (AppState *)user_data;
    return !save_dialog_confirm_unsaved(state);
}

/* Возвращает латинский keyval для той же физической клавиши, чтобы горячие клавиши
 * работали и на русской (или любой нелатинской) раскладке: «С» → c, «Х» → bracketleft. */
static guint layout_independent_keyval(GtkWidget *widget, const GdkEventKey *ev) {
    guint kv = ev->keyval;
    if (gdk_keyval_to_unicode(kv) <= 0x7f) {
        return kv;
    }

    GdkKeymap *keymap = gdk_keymap_get_for_display(gtk_widget_get_display(widget));
    GdkKeymapKey *keys = NULL;
    guint *keyvals = NULL;
    gint n = 0;
    if (!gdk_keymap_get_entries_for_keycode(keymap, ev->hardware_keycode, &keys, &keyvals, &n)) {
        return kv;
    }

    for (gint i = 0; i < n; i++) {
        if (keys[i].level == 0 && keyvals[i] >= 0x20 && keyvals[i] < 0x7f) {
            kv = keyvals[i];
            break;
        }
    }
    g_free(keys);
    g_free(keyvals);
    return kv;
}

static gboolean on_key_press(GtkWidget *widget, GdkEventKey *ev, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    WindowUi *ui = state->ui;

    bool text_input_focused =
        (ui->text_view && gtk_widget_has_focus(ui->text_view)) ||
        (ui->text_size_spin && gtk_widget_has_focus(ui->text_size_spin)) ||
        (ui->draw_width_spin && gtk_widget_has_focus(ui->draw_width_spin));

    bool ctrl = (ev->state & GDK_CONTROL_MASK) != 0;
    bool shift = (ev->state & GDK_SHIFT_MASK) != 0;
    guint key = layout_independent_keyval(widget, ev);

    if (text_input_focused) {
        if (ev->keyval == GDK_KEY_Escape) {
            window_set_tool(state, TOOL_VIEW);
            return TRUE;
        }
        if (ctrl) {
            switch (key) {
                case GDK_KEY_n: case GDK_KEY_N:
                    on_new_clicked(NULL, state);
                    return TRUE;
                case GDK_KEY_o: case GDK_KEY_O:
                    on_open_clicked(NULL, state);
                    return TRUE;
                case GDK_KEY_s: case GDK_KEY_S:
                    if (shift) save_dialog_run_as(state);
                    else save_dialog_save_current(state);
                    return TRUE;
                case GDK_KEY_z: case GDK_KEY_Z:
                    if (shift) on_redo_clicked(NULL, state);
                    else on_undo_clicked(NULL, state);
                    return TRUE;
                case GDK_KEY_y: case GDK_KEY_Y:
                    on_redo_clicked(NULL, state);
                    return TRUE;
                case GDK_KEY_q: case GDK_KEY_Q:
                    gtk_window_close(GTK_WINDOW(ui->window));
                    return TRUE;
                default:
                    break;
            }
        }
        return FALSE;
    }

    if (ev->keyval == GDK_KEY_space && state->image && !state->space_down) {
        state->space_down = true;
        canvas_update_cursor(state, GDK_FLEUR);
        return TRUE;
    }

    if (ctrl) {
        switch (key) {
            case GDK_KEY_n: case GDK_KEY_N:
                on_new_clicked(NULL, state);
                return TRUE;
            case GDK_KEY_o: case GDK_KEY_O:
                on_open_clicked(NULL, state);
                return TRUE;
            case GDK_KEY_s: case GDK_KEY_S:
                if (shift) save_dialog_run_as(state);
                else save_dialog_save_current(state);
                return TRUE;
            case GDK_KEY_z: case GDK_KEY_Z:
                if (shift) on_redo_clicked(NULL, state);
                else on_undo_clicked(NULL, state);
                return TRUE;
            case GDK_KEY_y: case GDK_KEY_Y:
                on_redo_clicked(NULL, state);
                return TRUE;
            case GDK_KEY_c: case GDK_KEY_C:
                copy_to_clipboard(state);
                return TRUE;
            case GDK_KEY_v: case GDK_KEY_V:
                if (shift) {
                    paste_from_clipboard(state);
                } else {
                    window_paste_as_layer(state);
                }
                return TRUE;
            case GDK_KEY_0:
                canvas_fit_to_window(state);
                window_update_ui(state);
                return TRUE;
            case GDK_KEY_q: case GDK_KEY_Q:
                gtk_window_close(GTK_WINDOW(ui->window));
                return TRUE;
            default:
                break;
        }
    } else if (state->image && !(ev->state & GDK_MOD1_MASK)) {
        switch (key) {
            case GDK_KEY_1:
                canvas_reset_zoom(state, 1.0);
                window_update_ui(state);
                return TRUE;
            case GDK_KEY_c: case GDK_KEY_C:
                window_set_tool(state, state->tool == TOOL_CROP ? TOOL_VIEW : TOOL_CROP);
                return TRUE;
            case GDK_KEY_r: case GDK_KEY_R:
                if (state->tool == TOOL_LAYER && !state->layer_crop_mode &&
                    state->active_img_layer >= 0 && state->active_img_layer < state->img_layer_count) {
                    layer_bar_resize_active(state);
                } else {
                    window_resize_image(state);
                }
                return TRUE;
            case GDK_KEY_t: case GDK_KEY_T:
                window_set_tool(state, state->tool == TOOL_TEXT ? TOOL_VIEW : TOOL_TEXT);
                return TRUE;
            case GDK_KEY_b: case GDK_KEY_B:
                window_set_tool(state, state->tool == TOOL_DRAW ? TOOL_VIEW : TOOL_DRAW);
                return TRUE;
            case GDK_KEY_l: case GDK_KEY_L:
                window_set_tool(state, state->tool == TOOL_LAYER ? TOOL_VIEW : TOOL_LAYER);
                return TRUE;
            case GDK_KEY_a: case GDK_KEY_A:
                if (state->tool == TOOL_LAYER && !state->layer_crop_mode &&
                    state->active_img_layer >= 0 && state->active_img_layer < state->img_layer_count) {
                    window_color_adjust_layer(state);
                } else {
                    window_color_adjust(state);
                }
                return TRUE;
            case GDK_KEY_bracketleft:
                if (state->tool == TOOL_LAYER && !state->layer_crop_mode &&
                    state->active_img_layer >= 0 && state->active_img_layer < state->img_layer_count) {
                    if (app_state_rotate_img_layer(state, state->active_img_layer, false)) {
                        layer_bar_sync_ui(state);
                        gtk_widget_queue_draw(ui->canvas);
                        window_update_ui(state);
                    }
                } else {
                    window_rotate_image(state, false);
                }
                return TRUE;
            case GDK_KEY_bracketright:
                if (state->tool == TOOL_LAYER && !state->layer_crop_mode &&
                    state->active_img_layer >= 0 && state->active_img_layer < state->img_layer_count) {
                    if (app_state_rotate_img_layer(state, state->active_img_layer, true)) {
                        layer_bar_sync_ui(state);
                        gtk_widget_queue_draw(ui->canvas);
                        window_update_ui(state);
                    }
                } else {
                    window_rotate_image(state, true);
                }
                return TRUE;
            case GDK_KEY_h: case GDK_KEY_H:
                if (state->tool == TOOL_LAYER && !state->layer_crop_mode &&
                    state->active_img_layer >= 0 && state->active_img_layer < state->img_layer_count) {
                    if (app_state_flip_img_layer(state, state->active_img_layer, true)) {
                        gtk_widget_queue_draw(ui->canvas);
                        window_update_ui(state);
                    }
                } else {
                    flip_image(state, true);
                }
                return TRUE;
            case GDK_KEY_v: case GDK_KEY_V:
                if (state->tool == TOOL_LAYER && !state->layer_crop_mode &&
                    state->active_img_layer >= 0 && state->active_img_layer < state->img_layer_count) {
                    if (app_state_flip_img_layer(state, state->active_img_layer, false)) {
                        gtk_widget_queue_draw(ui->canvas);
                        window_update_ui(state);
                    }
                } else {
                    flip_image(state, false);
                }
                return TRUE;
            case GDK_KEY_Return: case GDK_KEY_KP_Enter:
                if (state->tool == TOOL_CROP) {
                    window_apply_crop(state);
                    return TRUE;
                }
                if (state->tool == TOOL_LAYER && state->layer_crop_mode) {
                    window_apply_layer_crop(state);
                    return TRUE;
                }
                break;
            case GDK_KEY_Delete:
                if (state->tool == TOOL_TEXT && state->active_layer >= 0) {
                    text_bar_delete_active(state);
                    return TRUE;
                }
                if (state->tool == TOOL_LAYER && !state->layer_crop_mode &&
                    state->active_img_layer >= 0) {
                    layer_bar_delete_active(state);
                    return TRUE;
                }
                break;
            case GDK_KEY_Left:
            case GDK_KEY_Right:
            case GDK_KEY_Up:
            case GDK_KEY_Down:
                if (state->tool == TOOL_LAYER && !state->layer_crop_mode &&
                    state->active_img_layer >= 0 && state->active_img_layer < state->img_layer_count &&
                    state->img_layers[state->active_img_layer].visible) {
                    GtkWidget *fw = gtk_window_get_focus(GTK_WINDOW(ui->window));
                    bool ctrl_focused = fw && (
                        GTK_IS_RANGE(fw) ||
                        (ui->layer_combo && (fw == ui->layer_combo ||
                                             gtk_widget_is_ancestor(fw, ui->layer_combo)))
                    );
                    if (ctrl_focused) {
                        return FALSE;
                    }
                    double step = shift ? 10.0 : 1.0;
                    double dx = (key == GDK_KEY_Left) ? -step : (key == GDK_KEY_Right ? step : 0.0);
                    double dy = (key == GDK_KEY_Up) ? -step : (key == GDK_KEY_Down ? step : 0.0);
                    app_state_checkpoint_edit(state, EDIT_LAYER_NUDGE);
                    state->img_layers[state->active_img_layer].x += dx;
                    state->img_layers[state->active_img_layer].y += dy;
                    gtk_widget_queue_draw(ui->canvas);
                    window_update_ui(state);
                    return TRUE;
                }
                break;
            case GDK_KEY_Escape:
                if (state->tool == TOOL_LAYER && state->layer_crop_mode) {
                    state->layer_crop_mode = false;
                    state->crop.active = false;
                    state->crop.dragging = false;
                    canvas_update_cursor(state, GDK_LEFT_PTR);
                    layer_bar_sync_ui(state);
                    gtk_widget_queue_draw(ui->canvas);
                    return TRUE;
                }
                if (state->tool != TOOL_VIEW) {
                    window_set_tool(state, TOOL_VIEW);
                    return TRUE;
                }
                break;
            default:
                break;
        }
    }

    return FALSE;
}

static void release_space_pan(AppState *state) {
    state->space_down = false;
    if (!state->panning) {
        GdkCursorType cur = GDK_LEFT_PTR;
        if (state->tool == TOOL_CROP || state->tool == TOOL_DRAW ||
            (state->tool == TOOL_LAYER && state->layer_crop_mode)) cur = GDK_CROSSHAIR;
        else if (state->tool == TOOL_TEXT) cur = GDK_FLEUR;
        canvas_update_cursor(state, cur);
    }
}

static gboolean on_key_release(GtkWidget *widget, GdkEventKey *ev, gpointer user_data) {
    (void)widget;
    AppState *state = (AppState *)user_data;
    if (ev->keyval == GDK_KEY_space && state->space_down) {
        release_space_pan(state);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_window_focus_out(GtkWidget *widget, GdkEventFocus *ev, gpointer user_data) {
    (void)widget;
    (void)ev;
    AppState *state = (AppState *)user_data;
    if (state->space_down) {
        release_space_pan(state);
    }
    return FALSE;
}

/* --- Создание главного окна --- */

static GtkWidget *create_header_bar(AppState *state) {
    WindowUi *ui = state->ui;

    GtkWidget *hb = gtk_header_bar_new();
    gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(hb), TRUE);
    gtk_header_bar_set_title(GTK_HEADER_BAR(hb), "TinyPix");

    /* Левая группа: Файл, Сохранение, История, Буфер, Плавающая панель */
    GtkWidget *file_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(file_box), "linked");

    GtkWidget *btn_new  = gtk_button_new_from_icon_name("document-new-symbolic", GTK_ICON_SIZE_BUTTON);
    GtkWidget *btn_open = gtk_button_new_from_icon_name("document-open-symbolic", GTK_ICON_SIZE_BUTTON);
    ui->btn_recent      = gtk_menu_button_new();
    gtk_button_set_image(GTK_BUTTON(ui->btn_recent),
                         gtk_image_new_from_icon_name("pan-down-symbolic", GTK_ICON_SIZE_BUTTON));
    gtk_widget_set_tooltip_text(btn_new, "Новый холст (Ctrl+N)");
    gtk_widget_set_tooltip_text(btn_open, "Открыть (Ctrl+O)");
    gtk_widget_set_tooltip_text(ui->btn_recent, "Недавние файлы");

    ui->recent_popover = gtk_popover_new(ui->btn_recent);
    ui->recent_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_margin_start(ui->recent_box, 6);
    gtk_widget_set_margin_end(ui->recent_box, 6);
    gtk_widget_set_margin_top(ui->recent_box, 6);
    gtk_widget_set_margin_bottom(ui->recent_box, 6);
    gtk_container_add(GTK_CONTAINER(ui->recent_popover), ui->recent_box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(ui->btn_recent), ui->recent_popover);
    g_signal_connect(ui->btn_recent, "toggled", G_CALLBACK(on_recent_toggled), state);

    gtk_box_pack_start(GTK_BOX(file_box), btn_new, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(file_box), btn_open, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(file_box), ui->btn_recent, FALSE, FALSE, 0);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(hb), file_box);

    GtkWidget *save_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(save_box), "linked");
    ui->btn_save    = gtk_button_new_from_icon_name("document-save-symbolic", GTK_ICON_SIZE_BUTTON);
    ui->btn_save_as = gtk_button_new_from_icon_name("document-save-as-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(ui->btn_save, "Сохранить (Ctrl+S)");
    gtk_widget_set_tooltip_text(ui->btn_save_as, "Сохранить как... (Ctrl+Shift+S)");
    gtk_box_pack_start(GTK_BOX(save_box), ui->btn_save, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(save_box), ui->btn_save_as, FALSE, FALSE, 0);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(hb), save_box);

    GtkWidget *hist_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(hist_box), "linked");
    ui->btn_undo = gtk_button_new_from_icon_name("edit-undo-symbolic", GTK_ICON_SIZE_BUTTON);
    ui->btn_redo = gtk_button_new_from_icon_name("edit-redo-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(ui->btn_undo, "Отменить (Ctrl+Z)");
    gtk_widget_set_tooltip_text(ui->btn_redo, "Повторить (Ctrl+Shift+Z)");
    gtk_box_pack_start(GTK_BOX(hist_box), ui->btn_undo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hist_box), ui->btn_redo, FALSE, FALSE, 0);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(hb), hist_box);

    GtkWidget *clip_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(clip_box), "linked");
    ui->btn_copy = gtk_button_new_from_icon_name("edit-copy-symbolic", GTK_ICON_SIZE_BUTTON);
    GtkWidget *btn_paste = gtk_button_new_from_icon_name("edit-paste-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(ui->btn_copy, "Копировать в буфер (Ctrl+C)");
    gtk_widget_set_tooltip_text(btn_paste, "Вставить из буфера как слой (Ctrl+V; новый холст — Ctrl+Shift+V)");
    gtk_box_pack_start(GTK_BOX(clip_box), ui->btn_copy, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(clip_box), btn_paste, FALSE, FALSE, 0);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(hb), clip_box);

    ui->btn_toggle_tools = gtk_toggle_button_new();
    gtk_button_set_image(GTK_BUTTON(ui->btn_toggle_tools),
                         gtk_image_new_from_icon_name("applications-graphics-symbolic", GTK_ICON_SIZE_BUTTON));
    gtk_widget_set_tooltip_text(ui->btn_toggle_tools, "Плавающая панель инструментов");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->btn_toggle_tools), TRUE);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(hb), ui->btn_toggle_tools);
    g_signal_connect(ui->btn_toggle_tools, "toggled", G_CALLBACK(on_toggle_tools_toggled), state);

    g_signal_connect(btn_new, "clicked", G_CALLBACK(on_new_clicked), state);
    g_signal_connect(btn_open, "clicked", G_CALLBACK(on_open_clicked), state);
    g_signal_connect(ui->btn_save, "clicked", G_CALLBACK(on_save_clicked), state);
    g_signal_connect(ui->btn_save_as, "clicked", G_CALLBACK(on_save_as_clicked), state);
    g_signal_connect(ui->btn_undo, "clicked", G_CALLBACK(on_undo_clicked), state);
    g_signal_connect(ui->btn_redo, "clicked", G_CALLBACK(on_redo_clicked), state);
    g_signal_connect(ui->btn_copy, "clicked", G_CALLBACK(on_copy_clicked), state);
    g_signal_connect(btn_paste, "clicked", G_CALLBACK(on_paste_clicked), state);

    /* Правая группа: Слои, Текст, Рисование, Цвет, Размер/Холст, Обрезка, Поворот/Отражение */
    ui->btn_layer = gtk_toggle_button_new();
    gtk_button_set_image(GTK_BUTTON(ui->btn_layer),
                         gtk_image_new_from_icon_name("insert-image-symbolic", GTK_ICON_SIZE_BUTTON));
    gtk_widget_set_tooltip_text(ui->btn_layer, "Слои-изображения (L)");
    gtk_header_bar_pack_end(GTK_HEADER_BAR(hb), ui->btn_layer);
    g_signal_connect(ui->btn_layer, "toggled", G_CALLBACK(on_layer_toggled), state);

    ui->btn_text = gtk_toggle_button_new();
    gtk_button_set_image(GTK_BUTTON(ui->btn_text),
                         gtk_image_new_from_icon_name("insert-text-symbolic", GTK_ICON_SIZE_BUTTON));
    gtk_widget_set_tooltip_text(ui->btn_text, "Текстовые слои (T)");
    gtk_header_bar_pack_end(GTK_HEADER_BAR(hb), ui->btn_text);
    g_signal_connect(ui->btn_text, "toggled", G_CALLBACK(on_text_toggled), state);

    ui->btn_draw = gtk_toggle_button_new();
    gtk_button_set_image(GTK_BUTTON(ui->btn_draw),
                         gtk_image_new_from_icon_name("document-edit-symbolic", GTK_ICON_SIZE_BUTTON));
    gtk_widget_set_tooltip_text(ui->btn_draw, "Рисование и аннотации (B)");
    gtk_header_bar_pack_end(GTK_HEADER_BAR(hb), ui->btn_draw);
    g_signal_connect(ui->btn_draw, "toggled", G_CALLBACK(on_draw_toggled), state);

    ui->btn_color_adjust = gtk_button_new_from_icon_name("preferences-color-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(ui->btn_color_adjust, "Цветокоррекция (A)");
    gtk_header_bar_pack_end(GTK_HEADER_BAR(hb), ui->btn_color_adjust);
    g_signal_connect(ui->btn_color_adjust, "clicked", G_CALLBACK(on_color_adjust_clicked), state);

    GtkWidget *size_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(size_box), "linked");
    ui->btn_resize = gtk_button_new_from_icon_name("tinypix-resize-symbolic", GTK_ICON_SIZE_BUTTON);
    ui->btn_canvas_size = gtk_button_new_with_label("Холст");
    gtk_widget_set_tooltip_text(ui->btn_resize, "Изменить размер изображения (R)");
    gtk_widget_set_tooltip_text(ui->btn_canvas_size, "Размер холста (расширить / обрезать поля)");
    gtk_box_pack_start(GTK_BOX(size_box), ui->btn_resize, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(size_box), ui->btn_canvas_size, FALSE, FALSE, 0);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(hb), size_box);
    g_signal_connect(ui->btn_resize, "clicked", G_CALLBACK(on_resize_clicked), state);
    g_signal_connect(ui->btn_canvas_size, "clicked", G_CALLBACK(on_canvas_size_clicked), state);

    ui->btn_crop = gtk_toggle_button_new();
    gtk_button_set_image(GTK_BUTTON(ui->btn_crop),
                         gtk_image_new_from_icon_name("image-crop-symbolic", GTK_ICON_SIZE_BUTTON));
    gtk_widget_set_tooltip_text(ui->btn_crop, "Обрезать (C)");
    gtk_header_bar_pack_end(GTK_HEADER_BAR(hb), ui->btn_crop);
    g_signal_connect(ui->btn_crop, "toggled", G_CALLBACK(on_crop_toggled), state);

    GtkWidget *transform_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(transform_box), "linked");

    ui->btn_rot_l  = gtk_button_new_from_icon_name("object-rotate-left-symbolic", GTK_ICON_SIZE_BUTTON);
    ui->btn_rot_r  = gtk_button_new_from_icon_name("object-rotate-right-symbolic", GTK_ICON_SIZE_BUTTON);
    ui->btn_flip_h = gtk_button_new_from_icon_name("object-flip-horizontal-symbolic", GTK_ICON_SIZE_BUTTON);
    ui->btn_flip_v = gtk_button_new_from_icon_name("object-flip-vertical-symbolic", GTK_ICON_SIZE_BUTTON);

    gtk_widget_set_tooltip_text(ui->btn_rot_l,  "Повернуть на 90° влево ([)");
    gtk_widget_set_tooltip_text(ui->btn_rot_r,  "Повернуть на 90° вправо (])");
    gtk_widget_set_tooltip_text(ui->btn_flip_h, "Отразить по горизонтали (H)");
    gtk_widget_set_tooltip_text(ui->btn_flip_v, "Отразить по вертикали (V)");

    gtk_box_pack_start(GTK_BOX(transform_box), ui->btn_rot_l,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(transform_box), ui->btn_rot_r,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(transform_box), ui->btn_flip_h, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(transform_box), ui->btn_flip_v, FALSE, FALSE, 0);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(hb), transform_box);

    g_signal_connect(ui->btn_rot_l,  "clicked", G_CALLBACK(on_rotate_left_clicked), state);
    g_signal_connect(ui->btn_rot_r,  "clicked", G_CALLBACK(on_rotate_right_clicked), state);
    g_signal_connect(ui->btn_flip_h, "clicked", G_CALLBACK(on_flip_h_clicked), state);
    g_signal_connect(ui->btn_flip_v, "clicked", G_CALLBACK(on_flip_v_clicked), state);

    return hb;
}

static GtkWidget *create_status_bar(AppState *state) {
    WindowUi *ui = state->ui;

    GtkWidget *status_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(status_bar, 10);
    gtk_widget_set_margin_end(status_bar, 8);
    gtk_widget_set_margin_top(status_bar, 3);
    gtk_widget_set_margin_bottom(status_bar, 3);

    ui->status_label = gtk_label_new("Нет изображения");
    gtk_widget_set_halign(ui->status_label, GTK_ALIGN_START);

    ui->btn_zoom_fit = gtk_button_new_with_label("Вписать");
    ui->btn_zoom_100 = gtk_button_new_with_label("100%");
    gtk_button_set_relief(GTK_BUTTON(ui->btn_zoom_fit), GTK_RELIEF_NONE);
    gtk_button_set_relief(GTK_BUTTON(ui->btn_zoom_100), GTK_RELIEF_NONE);
    gtk_widget_set_tooltip_text(ui->btn_zoom_fit, "Вписать в окно (Ctrl+0)");
    gtk_widget_set_tooltip_text(ui->btn_zoom_100, "Реальный размер 100% (1)");
    g_signal_connect(ui->btn_zoom_fit, "clicked", G_CALLBACK(on_fit_zoom_clicked), state);
    g_signal_connect(ui->btn_zoom_100, "clicked", G_CALLBACK(on_one_to_one_zoom_clicked), state);

    ui->btn_info = gtk_menu_button_new();
    gtk_button_set_image(GTK_BUTTON(ui->btn_info),
                         gtk_image_new_from_icon_name("document-properties-symbolic", GTK_ICON_SIZE_MENU));
    gtk_button_set_relief(GTK_BUTTON(ui->btn_info), GTK_RELIEF_NONE);
    gtk_widget_set_tooltip_text(ui->btn_info, "Свойства и метаданные изображения");

    ui->info_popover = gtk_popover_new(ui->btn_info);
    ui->info_label = gtk_label_new("");
    gtk_label_set_selectable(GTK_LABEL(ui->info_label), TRUE);
    gtk_widget_set_margin_start(ui->info_label, 12);
    gtk_widget_set_margin_end(ui->info_label, 12);
    gtk_widget_set_margin_top(ui->info_label, 10);
    gtk_widget_set_margin_bottom(ui->info_label, 10);
    gtk_container_add(GTK_CONTAINER(ui->info_popover), ui->info_label);
    gtk_widget_show(ui->info_label);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(ui->btn_info), ui->info_popover);
    g_signal_connect(ui->btn_info, "toggled", G_CALLBACK(on_info_toggled), state);

    gtk_box_pack_start(GTK_BOX(status_bar), ui->status_label, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(status_bar), ui->btn_info, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(status_bar), ui->btn_zoom_100, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(status_bar), ui->btn_zoom_fit, FALSE, FALSE, 0);

    return status_bar;
}

GtkWidget *window_create(GtkApplication *app, AppState *state) {
    if (!state->ui) {
        state->ui = g_new0(WindowUi, 1);
    }
    WindowUi *ui = state->ui;

    GtkWidget *win = gtk_application_window_new(app);
    gtk_window_set_default_size(GTK_WINDOW(win), 1140, 740);
    ui->window = win;

    gtk_window_set_titlebar(GTK_WINDOW(win), create_header_bar(state));

    /* Основной вертикальный контейнер */
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_pack_start(GTK_BOX(vbox), crop_bar_create(state), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), draw_bar_create(state), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), text_bar_create(state), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), layer_bar_create(state), FALSE, FALSE, 0);

    /* Холст в GtkOverlay + плавающая панель */
    ui->canvas = canvas_create(state);
    ui->canvas_overlay = gtk_overlay_new();
    gtk_container_add(GTK_CONTAINER(ui->canvas_overlay), ui->canvas);
    ui->floating_toolbar = floating_toolbar_create(state);
    gtk_overlay_add_overlay(GTK_OVERLAY(ui->canvas_overlay), ui->floating_toolbar);
    g_signal_connect(ui->canvas_overlay, "get-child-position",
                     G_CALLBACK(floating_toolbar_get_child_position), state);

    gtk_box_pack_start(GTK_BOX(vbox), ui->canvas_overlay, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), create_status_bar(state), FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(win), vbox);

    /* Drag-and-Drop и события окна */
    static const GtkTargetEntry targets[] = { { "text/uri-list", 0, 0 } };
    gtk_drag_dest_set(win, GTK_DEST_DEFAULT_ALL, targets, G_N_ELEMENTS(targets), GDK_ACTION_COPY);
    g_signal_connect(win, "drag-data-received", G_CALLBACK(on_drag_data_received), state);
    g_signal_connect(win, "delete-event", G_CALLBACK(on_window_delete_event), state);
    g_signal_connect(win, "key-press-event", G_CALLBACK(on_key_press), state);
    g_signal_connect(win, "key-release-event", G_CALLBACK(on_key_release), state);
    g_signal_connect(win, "focus-out-event", G_CALLBACK(on_window_focus_out), state);

    /* Стили для плавающей панели */
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css,
        ".floating-toolbar {"
        "  background-color: alpha(@theme_bg_color, 0.92);"
        "  border: 1px solid @borders;"
        "  border-radius: 8px;"
        "  padding: 4px;"
        "  box-shadow: 0 3px 10px rgba(0, 0, 0, 0.25);"
        "}", -1, NULL);
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(),
        GTK_STYLE_PROVIDER(css),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
    );
    g_object_unref(css);

    draw_bar_sync_ui(state);
    text_bar_sync_ui(state);
    layer_bar_sync_ui(state);
    window_update_ui(state);
    gtk_widget_show_all(win);
    return win;
}
