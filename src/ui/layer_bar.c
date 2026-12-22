#include "ui/window_internal.h"
#include "ui/window.h"
#include "ui/canvas.h"
#include "ui/dialogs.h"
#include <math.h>

static void update_layer_info_label(AppState *state) {
    WindowUi *ui = state->ui;
    if (!ui || !ui->layer_info_label) return;

    bool has_sel = (state->active_img_layer >= 0 &&
                    state->active_img_layer < state->img_layer_count);
    if (state->img_layer_count == 0) {
        gtk_label_set_text(GTK_LABEL(ui->layer_info_label),
                           "Добавьте слой из файла, буфера (Ctrl+V) или перетащите картинку сюда");
    } else if (!has_sel) {
        gtk_label_set_text(GTK_LABEL(ui->layer_info_label),
                           "Кликните по слою на холсте или выберите его в списке");
    } else if (state->layer_crop_mode) {
        if (state->crop.active && state->crop.width >= 1.0 && state->crop.height >= 1.0) {
            char *txt = g_strdup_printf("Обрезка слоя: %d × %d px (Enter — применить, Esc — отмена)",
                                        (int)round(state->crop.width),
                                        (int)round(state->crop.height));
            gtk_label_set_text(GTK_LABEL(ui->layer_info_label), txt);
            g_free(txt);
        } else {
            gtk_label_set_text(GTK_LABEL(ui->layer_info_label),
                               "Выделите область внутри слоя (Esc — отмена)");
        }
    } else {
        const ImageLayer *l = &state->img_layers[state->active_img_layer];
        char *txt = g_strdup_printf("%d × %d px  (Shift + угол — без пропорций)",
                                    (int)round(l->width), (int)round(l->height));
        gtk_label_set_text(GTK_LABEL(ui->layer_info_label), txt);
        g_free(txt);
    }
}

void layer_bar_sync_ui(AppState *state) {
    WindowUi *ui = state->ui;
    if (!ui || !ui->layer_revealer) return;

    update_layer_info_label(state);

    /* Во время активного перетаскивания/ресайза не пересобираем комбобокс на каждый кадр */
    if (state->layer_dragging || (state->layer_crop_mode && state->crop.dragging)) {
        return;
    }

    state->ui_updating = true;

    bool has_sel = (state->active_img_layer >= 0 &&
                    state->active_img_layer < state->img_layer_count);
    bool is_vis = has_sel && state->img_layers[state->active_img_layer].visible;
    bool crop_mode = is_vis && state->layer_crop_mode;

    gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(ui->layer_combo));
    if (state->img_layer_count == 0) {
        gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(ui->layer_combo), "-1", "Нет слоёв");
        gtk_combo_box_set_active(GTK_COMBO_BOX(ui->layer_combo), 0);
        gtk_widget_set_sensitive(ui->layer_combo, FALSE);
    } else {
        for (int i = 0; i < state->img_layer_count; i++) {
            const ImageLayer *l = &state->img_layers[i];
            char id_buf[16];
            g_snprintf(id_buf, sizeof(id_buf), "%d", i);
            char *label = g_strdup_printf("Слой %d (%d×%d)%s",
                                          i + 1,
                                          (int)round(l->width),
                                          (int)round(l->height),
                                          l->visible ? "" : " [скрыт]");
            gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(ui->layer_combo), id_buf, label);
            g_free(label);
        }
        gtk_widget_set_sensitive(ui->layer_combo, TRUE);
        gtk_combo_box_set_active(GTK_COMBO_BOX(ui->layer_combo),
                                 has_sel ? state->active_img_layer : -1);
    }

    gtk_widget_set_sensitive(ui->btn_layer_vis, has_sel);
    gtk_widget_set_sensitive(ui->btn_layer_up, has_sel && state->active_img_layer < state->img_layer_count - 1);
    gtk_widget_set_sensitive(ui->btn_layer_down, has_sel && state->active_img_layer > 0);
    gtk_widget_set_sensitive(ui->btn_layer_merge, is_vis && !crop_mode);
    gtk_widget_set_sensitive(ui->btn_layer_del, has_sel);

    gtk_widget_set_sensitive(ui->btn_layer_crop, is_vis);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->btn_layer_crop), crop_mode);
    gtk_widget_set_visible(ui->btn_layer_crop_apply, crop_mode);
    gtk_widget_set_visible(ui->btn_layer_crop_cancel, crop_mode);
    gtk_widget_set_sensitive(ui->btn_layer_crop_apply,
                             crop_mode && state->crop.active &&
                             state->crop.width >= 1.0 && state->crop.height >= 1.0);

    gtk_widget_set_sensitive(ui->btn_layer_resize, has_sel && !crop_mode);
    gtk_widget_set_sensitive(ui->btn_layer_rot_l, has_sel && !crop_mode);
    gtk_widget_set_sensitive(ui->btn_layer_rot_r, has_sel && !crop_mode);
    gtk_widget_set_sensitive(ui->btn_layer_flip_h, has_sel && !crop_mode);
    gtk_widget_set_sensitive(ui->btn_layer_flip_v, has_sel && !crop_mode);
    gtk_widget_set_sensitive(ui->btn_layer_color, is_vis && !crop_mode);
    gtk_widget_set_sensitive(ui->layer_opacity_scale, has_sel);

    GtkWidget *vis_img = gtk_button_get_image(GTK_BUTTON(ui->btn_layer_vis));
    if (has_sel) {
        const ImageLayer *l = &state->img_layers[state->active_img_layer];
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->btn_layer_vis), l->visible);
        if (vis_img && GTK_IS_IMAGE(vis_img)) {
            gtk_image_set_from_icon_name(GTK_IMAGE(vis_img),
                                         l->visible ? "view-reveal-symbolic" : "view-conceal-symbolic",
                                         GTK_ICON_SIZE_BUTTON);
        }
        gtk_range_set_value(GTK_RANGE(ui->layer_opacity_scale), round(l->opacity * 100.0));
    } else {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->btn_layer_vis), FALSE);
        if (vis_img && GTK_IS_IMAGE(vis_img)) {
            gtk_image_set_from_icon_name(GTK_IMAGE(vis_img),
                                         "view-reveal-symbolic",
                                         GTK_ICON_SIZE_BUTTON);
        }
        gtk_range_set_value(GTK_RANGE(ui->layer_opacity_scale), 100.0);
    }

    state->ui_updating = false;
}

void layer_bar_delete_active(AppState *state) {
    if (!state || state->active_img_layer < 0 ||
        state->active_img_layer >= state->img_layer_count) {
        return;
    }

    app_state_checkpoint(state);
    app_state_remove_img_layer(state, state->active_img_layer);
    state->crop.active = false;
    state->crop.dragging = false;
    layer_bar_sync_ui(state);
    gtk_widget_queue_draw(state->ui->canvas);
    window_update_ui(state);
}

static void on_layer_add_file_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    window_add_layer_from_file((AppState *)user_data);
}

static void on_layer_add_paste_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    window_paste_as_layer((AppState *)user_data);
}

static void on_layer_combo_changed(GtkComboBox *combo, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating) return;

    int idx = gtk_combo_box_get_active(combo);
    if (idx < 0 || idx >= state->img_layer_count) return;

    state->active_img_layer = idx;
    state->layer_crop_mode = false;
    state->crop.active = false;
    state->crop.dragging = false;
    app_state_break_edit(state);
    layer_bar_sync_ui(state);
    gtk_widget_queue_draw(state->ui->canvas);
}

static void on_layer_vis_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating || state->active_img_layer < 0) return;

    app_state_checkpoint(state);
    bool vis = gtk_toggle_button_get_active(btn);
    state->img_layers[state->active_img_layer].visible = vis;
    if (!vis && state->layer_crop_mode) {
        state->layer_crop_mode = false;
        state->crop.active = false;
    }
    layer_bar_sync_ui(state);
    gtk_widget_queue_draw(state->ui->canvas);
    window_update_ui(state);
}

static void on_layer_up_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    AppState *state = (AppState *)user_data;
    if (app_state_move_img_layer(state, state->active_img_layer, 1)) {
        layer_bar_sync_ui(state);
        gtk_widget_queue_draw(state->ui->canvas);
        window_update_ui(state);
    }
}

static void on_layer_down_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    AppState *state = (AppState *)user_data;
    if (app_state_move_img_layer(state, state->active_img_layer, -1)) {
        layer_bar_sync_ui(state);
        gtk_widget_queue_draw(state->ui->canvas);
        window_update_ui(state);
    }
}

static void on_layer_merge_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    AppState *state = (AppState *)user_data;
    if (state->active_img_layer < 0) return;

    if (!app_state_merge_img_layer(state, state->active_img_layer)) {
        gtk_label_set_text(GTK_LABEL(state->ui->status_label),
                           "Недостаточно памяти: сведение не выполнено");
        return;
    }
    layer_bar_sync_ui(state);
    gtk_widget_queue_draw(state->ui->canvas);
    window_update_ui(state);
}

static void on_layer_del_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    layer_bar_delete_active((AppState *)user_data);
}

static void on_layer_crop_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating || state->active_img_layer < 0) return;

    bool active = gtk_toggle_button_get_active(btn);
    state->layer_crop_mode = active;
    state->crop.dragging = false;
    state->crop.drag_mode = CROP_DRAG_NONE;

    if (active) {
        const ImageLayer *l = &state->img_layers[state->active_img_layer];
        state->crop.x = l->x;
        state->crop.y = l->y;
        state->crop.width = l->width;
        state->crop.height = l->height;
        state->crop.active = true;
        canvas_update_cursor(state, GDK_CROSSHAIR);
    } else {
        state->crop.active = false;
        canvas_update_cursor(state, GDK_LEFT_PTR);
    }

    layer_bar_sync_ui(state);
    gtk_widget_queue_draw(state->ui->canvas);
}

static void on_layer_crop_apply_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    window_apply_layer_crop((AppState *)user_data);
}

static void on_layer_crop_cancel_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    AppState *state = (AppState *)user_data;
    state->layer_crop_mode = false;
    state->crop.active = false;
    state->crop.dragging = false;
    canvas_update_cursor(state, GDK_LEFT_PTR);
    layer_bar_sync_ui(state);
    gtk_widget_queue_draw(state->ui->canvas);
}

void layer_bar_resize_active(AppState *state) {
    if (!state || state->active_img_layer < 0 ||
        state->active_img_layer >= state->img_layer_count) {
        return;
    }

    ImageLayer *l = &state->img_layers[state->active_img_layer];
    int old_w = MAX(1, (int)lround(l->width));
    int old_h = MAX(1, (int)lround(l->height));
    int new_w = old_w;
    int new_h = old_h;

    if (!dialogs_show_resize(GTK_WINDOW(state->ui->window), old_w, old_h, &new_w, &new_h)) {
        return;
    }
    if (new_w == old_w && new_h == old_h) {
        return;
    }

    app_state_checkpoint(state);
    double cx = l->x + l->width / 2.0;
    double cy = l->y + l->height / 2.0;
    l->width = (double)new_w;
    l->height = (double)new_h;
    l->x = cx - l->width / 2.0;
    l->y = cy - l->height / 2.0;

    layer_bar_sync_ui(state);
    gtk_widget_queue_draw(state->ui->canvas);
    window_update_ui(state);
}

static void on_layer_resize_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    layer_bar_resize_active((AppState *)user_data);
}

static void on_layer_rot_l_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    AppState *state = (AppState *)user_data;
    if (app_state_rotate_img_layer(state, state->active_img_layer, false)) {
        layer_bar_sync_ui(state);
        gtk_widget_queue_draw(state->ui->canvas);
        window_update_ui(state);
    }
}

static void on_layer_rot_r_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    AppState *state = (AppState *)user_data;
    if (app_state_rotate_img_layer(state, state->active_img_layer, true)) {
        layer_bar_sync_ui(state);
        gtk_widget_queue_draw(state->ui->canvas);
        window_update_ui(state);
    }
}

static void on_layer_flip_h_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    AppState *state = (AppState *)user_data;
    if (app_state_flip_img_layer(state, state->active_img_layer, true)) {
        gtk_widget_queue_draw(state->ui->canvas);
        window_update_ui(state);
    }
}

static void on_layer_flip_v_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    AppState *state = (AppState *)user_data;
    if (app_state_flip_img_layer(state, state->active_img_layer, false)) {
        gtk_widget_queue_draw(state->ui->canvas);
        window_update_ui(state);
    }
}

static void on_layer_color_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    window_color_adjust_layer((AppState *)user_data);
}

static void on_layer_opacity_changed(GtkRange *range, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating || state->active_img_layer < 0) return;

    double val = CLAMP(gtk_range_get_value(range) / 100.0, 0.0, 1.0);
    ImageLayer *l = &state->img_layers[state->active_img_layer];
    if (fabs(l->opacity - val) < 1e-4) return;

    app_state_checkpoint_edit(state, EDIT_LAYER_OPACITY);
    l->opacity = val;
    gtk_widget_queue_draw(state->ui->canvas);
    window_update_ui(state);
}

GtkWidget *layer_bar_create(AppState *state) {
    WindowUi *ui = state->ui;
    ui->layer_revealer = gtk_revealer_new();

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_margin_start(vbox, 10);
    gtk_widget_set_margin_end(vbox, 10);
    gtk_widget_set_margin_top(vbox, 6);
    gtk_widget_set_margin_bottom(vbox, 6);

    /* Строка 1: добавление, выбор слоя, видимость, порядок, сведение и удаление */
    GtkWidget *row1 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);

    GtkWidget *add_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(add_box), "linked");
    GtkWidget *btn_add_file = gtk_button_new_with_label("+ Файл");
    gtk_widget_set_tooltip_text(btn_add_file, "Наложить изображение из файла как новый слой");
    GtkWidget *btn_add_paste = gtk_button_new_with_label("+ Буфер");
    gtk_widget_set_tooltip_text(btn_add_paste, "Вставить изображение из буфера обмена как слой (Ctrl+V)");
    gtk_box_pack_start(GTK_BOX(add_box), btn_add_file, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(add_box), btn_add_paste, FALSE, FALSE, 0);

    ui->layer_combo = gtk_combo_box_text_new();
    gtk_widget_set_size_request(ui->layer_combo, 200, -1);
    gtk_widget_set_tooltip_text(ui->layer_combo, "Выбор активного слоя");

    ui->btn_layer_vis = gtk_toggle_button_new();
    gtk_button_set_image(GTK_BUTTON(ui->btn_layer_vis),
                         gtk_image_new_from_icon_name("view-reveal-symbolic", GTK_ICON_SIZE_BUTTON));
    gtk_widget_set_tooltip_text(ui->btn_layer_vis, "Показать / скрыть слой");

    GtkWidget *order_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(order_box), "linked");
    ui->btn_layer_down = gtk_button_new_from_icon_name("go-down-symbolic", GTK_ICON_SIZE_BUTTON);
    ui->btn_layer_up   = gtk_button_new_from_icon_name("go-up-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(ui->btn_layer_down, "Опустить слой ниже");
    gtk_widget_set_tooltip_text(ui->btn_layer_up, "Поднять слой выше");
    gtk_box_pack_start(GTK_BOX(order_box), ui->btn_layer_down, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(order_box), ui->btn_layer_up, FALSE, FALSE, 0);

    ui->btn_layer_merge = gtk_button_new_with_label("Свести с фоном");
    gtk_widget_set_tooltip_text(ui->btn_layer_merge, "Вклеить активный слой в фоновое изображение");

    ui->btn_layer_del = gtk_button_new_from_icon_name("user-trash-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(ui->btn_layer_del, "Удалить выбранный слой (Delete)");

    gtk_box_pack_start(GTK_BOX(row1), add_box, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row1), ui->layer_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row1), ui->btn_layer_vis, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row1), order_box, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row1), ui->btn_layer_merge, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(row1), ui->btn_layer_del, FALSE, FALSE, 0);

    /* Строка 2: обрезка слоя, размер, повороты/отражения, цвет, прозрачность, инфо */
    GtkWidget *row2 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);

    ui->btn_layer_crop = gtk_toggle_button_new_with_label("Обрезать");
    gtk_widget_set_tooltip_text(ui->btn_layer_crop, "Обрезать активный слой (выделите область внутри слоя)");

    ui->btn_layer_crop_apply = gtk_button_new_with_label("Применить");
    gtk_style_context_add_class(gtk_widget_get_style_context(ui->btn_layer_crop_apply), "suggested-action");
    gtk_widget_set_no_show_all(ui->btn_layer_crop_apply, TRUE);
    gtk_widget_hide(ui->btn_layer_crop_apply);

    ui->btn_layer_crop_cancel = gtk_button_new_with_label("Отмена");
    gtk_widget_set_no_show_all(ui->btn_layer_crop_cancel, TRUE);
    gtk_widget_hide(ui->btn_layer_crop_cancel);

    ui->btn_layer_resize = gtk_button_new_with_label("Размер...");
    gtk_widget_set_tooltip_text(ui->btn_layer_resize, "Задать точный размер слоя в пикселях (R)");

    GtkWidget *xform_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(xform_box), "linked");
    ui->btn_layer_rot_l  = gtk_button_new_from_icon_name("object-rotate-left-symbolic", GTK_ICON_SIZE_BUTTON);
    ui->btn_layer_rot_r  = gtk_button_new_from_icon_name("object-rotate-right-symbolic", GTK_ICON_SIZE_BUTTON);
    ui->btn_layer_flip_h = gtk_button_new_from_icon_name("object-flip-horizontal-symbolic", GTK_ICON_SIZE_BUTTON);
    ui->btn_layer_flip_v = gtk_button_new_from_icon_name("object-flip-vertical-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(ui->btn_layer_rot_l,  "Повернуть слой на 90° влево ([)");
    gtk_widget_set_tooltip_text(ui->btn_layer_rot_r,  "Повернуть слой на 90° вправо (])");
    gtk_widget_set_tooltip_text(ui->btn_layer_flip_h, "Отразить слой по горизонтали (H)");
    gtk_widget_set_tooltip_text(ui->btn_layer_flip_v, "Отразить слой по вертикали (V)");
    gtk_box_pack_start(GTK_BOX(xform_box), ui->btn_layer_rot_l,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(xform_box), ui->btn_layer_rot_r,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(xform_box), ui->btn_layer_flip_h, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(xform_box), ui->btn_layer_flip_v, FALSE, FALSE, 0);

    ui->btn_layer_color = gtk_button_new_from_icon_name("preferences-color-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(ui->btn_layer_color, "Цветокоррекция активного слоя (A)");

    GtkWidget *lbl_op = gtk_label_new("Непрозр.:");
    ui->layer_opacity_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1);
    gtk_range_set_value(GTK_RANGE(ui->layer_opacity_scale), 100);
    gtk_scale_set_digits(GTK_SCALE(ui->layer_opacity_scale), 0);
    gtk_scale_set_value_pos(GTK_SCALE(ui->layer_opacity_scale), GTK_POS_RIGHT);
    gtk_widget_set_size_request(ui->layer_opacity_scale, 120, -1);
    gtk_widget_set_tooltip_text(ui->layer_opacity_scale, "Непрозрачность активного слоя (%)");

    ui->layer_info_label = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(ui->layer_info_label), "dim-label");

    g_signal_connect(btn_add_file, "clicked", G_CALLBACK(on_layer_add_file_clicked), state);
    g_signal_connect(btn_add_paste, "clicked", G_CALLBACK(on_layer_add_paste_clicked), state);
    g_signal_connect(ui->layer_combo, "changed", G_CALLBACK(on_layer_combo_changed), state);
    g_signal_connect(ui->btn_layer_vis, "toggled", G_CALLBACK(on_layer_vis_toggled), state);
    g_signal_connect(ui->btn_layer_up, "clicked", G_CALLBACK(on_layer_up_clicked), state);
    g_signal_connect(ui->btn_layer_down, "clicked", G_CALLBACK(on_layer_down_clicked), state);
    g_signal_connect(ui->btn_layer_merge, "clicked", G_CALLBACK(on_layer_merge_clicked), state);
    g_signal_connect(ui->btn_layer_del, "clicked", G_CALLBACK(on_layer_del_clicked), state);

    g_signal_connect(ui->btn_layer_crop, "toggled", G_CALLBACK(on_layer_crop_toggled), state);
    g_signal_connect(ui->btn_layer_crop_apply, "clicked", G_CALLBACK(on_layer_crop_apply_clicked), state);
    g_signal_connect(ui->btn_layer_crop_cancel, "clicked", G_CALLBACK(on_layer_crop_cancel_clicked), state);
    g_signal_connect(ui->btn_layer_resize, "clicked", G_CALLBACK(on_layer_resize_clicked), state);
    g_signal_connect(ui->btn_layer_rot_l, "clicked", G_CALLBACK(on_layer_rot_l_clicked), state);
    g_signal_connect(ui->btn_layer_rot_r, "clicked", G_CALLBACK(on_layer_rot_r_clicked), state);
    g_signal_connect(ui->btn_layer_flip_h, "clicked", G_CALLBACK(on_layer_flip_h_clicked), state);
    g_signal_connect(ui->btn_layer_flip_v, "clicked", G_CALLBACK(on_layer_flip_v_clicked), state);
    g_signal_connect(ui->btn_layer_color, "clicked", G_CALLBACK(on_layer_color_clicked), state);
    g_signal_connect(ui->layer_opacity_scale, "value-changed", G_CALLBACK(on_layer_opacity_changed), state);

    gtk_box_pack_start(GTK_BOX(row2), ui->btn_layer_crop, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row2), ui->btn_layer_crop_apply, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row2), ui->btn_layer_crop_cancel, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row2), ui->btn_layer_resize, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row2), xform_box, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row2), ui->btn_layer_color, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row2), lbl_op, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row2), ui->layer_opacity_scale, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(row2), ui->layer_info_label, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(vbox), row1, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), row2, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(ui->layer_revealer), vbox);
    return ui->layer_revealer;
}
