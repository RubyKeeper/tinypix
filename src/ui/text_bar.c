#include "ui/window_internal.h"
#include "ui/window.h"
#include "core/fonts.h"
#include <pango/pangocairo.h>
#include <math.h>
#include <stdlib.h>

static int cmp_font_names(const void *a, const void *b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return g_ascii_strcasecmp(sa, sb);
}

static void populate_font_combo(GtkComboBoxText *combo) {
    gtk_combo_box_text_remove_all(combo);

    PangoFontMap *font_map = pango_cairo_font_map_get_default();
    PangoFontFamily **families = NULL;
    int n_families = 0;

    pango_font_map_list_families(font_map, &families, &n_families);
    if (n_families <= 0) {
        g_free(families);
        return;
    }

    const char **names = g_new(const char *, (size_t)n_families);
    for (int i = 0; i < n_families; i++) {
        names[i] = pango_font_family_get_name(families[i]);
    }
    qsort(names, (size_t)n_families, sizeof(const char *), cmp_font_names);

    for (int i = 0; i < n_families; i++) {
        gtk_combo_box_text_append(combo, names[i], names[i]);
    }

    g_free(names);
    g_free(families);
}

static void set_text_buffer_if_changed(GtkTextBuffer *buf, const char *wanted) {
    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(buf, &start, &end);
    char *cur = gtk_text_buffer_get_text(buf, &start, &end, FALSE);
    if (g_strcmp0(cur, wanted) != 0) {
        gtk_text_buffer_set_text(buf, wanted, -1);
    }
    g_free(cur);
}

static void checkpoint_active_layer(AppState *state) {
    if (state->active_layer >= 0 && !text_layer_is_empty(&state->layers[state->active_layer])) {
        app_state_checkpoint(state);
    }
}

static void checkpoint_active_layer_edit(AppState *state, EditKind kind) {
    if (state->active_layer >= 0 && !text_layer_is_empty(&state->layers[state->active_layer])) {
        app_state_checkpoint_edit(state, kind);
    }
}

void text_bar_sync_ui(AppState *state) {
    WindowUi *ui = state->ui;
    if (!ui) return;
    state->ui_updating = true;

    bool has_sel = (state->active_layer >= 0 && state->active_layer < state->layer_count);
    gtk_widget_set_sensitive(ui->text_view, has_sel);
    gtk_widget_set_sensitive(ui->text_font_combo, has_sel);
    gtk_widget_set_sensitive(ui->text_size_spin, has_sel);
    gtk_widget_set_sensitive(ui->text_bold_btn, has_sel);
    gtk_widget_set_sensitive(ui->text_italic_btn, has_sel);
    gtk_widget_set_sensitive(ui->text_align_left_btn, has_sel);
    gtk_widget_set_sensitive(ui->text_align_center_btn, has_sel);
    gtk_widget_set_sensitive(ui->text_align_right_btn, has_sel);
    gtk_widget_set_sensitive(ui->text_color_btn, has_sel);
    gtk_widget_set_sensitive(ui->text_outline_btn, has_sel);
    gtk_widget_set_sensitive(ui->text_outline_color_btn, has_sel && state->layers[state->active_layer].outline);
    gtk_widget_set_sensitive(ui->text_shadow_btn, has_sel);
    gtk_widget_set_sensitive(ui->btn_text_del, has_sel);
    gtk_widget_set_sensitive(ui->btn_text_up, has_sel && state->active_layer < state->layer_count - 1);
    gtk_widget_set_sensitive(ui->btn_text_down, has_sel && state->active_layer > 0);

    if (has_sel) {
        TextLayer *l = &state->layers[state->active_layer];
        set_text_buffer_if_changed(ui->text_buffer, l->content ? l->content : "");

        const char *fam = (l->font_family && *l->font_family) ? l->font_family : "Sans";
        if (!gtk_combo_box_set_active_id(GTK_COMBO_BOX(ui->text_font_combo), fam)) {
            gtk_combo_box_set_active(GTK_COMBO_BOX(ui->text_font_combo), 0);
        }

        gtk_spin_button_set_value(GTK_SPIN_BUTTON(ui->text_size_spin), (double)l->font_size);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->text_bold_btn), l->bold);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->text_italic_btn), l->italic);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->text_align_left_btn), l->align == TEXT_ALIGN_LEFT);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->text_align_center_btn), l->align == TEXT_ALIGN_CENTER);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->text_align_right_btn), l->align == TEXT_ALIGN_RIGHT);
        gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(ui->text_color_btn), &l->color);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->text_outline_btn), l->outline);
        gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(ui->text_outline_color_btn), &l->outline_color);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->text_shadow_btn), l->shadow);
    } else {
        set_text_buffer_if_changed(ui->text_buffer, "");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->text_bold_btn), FALSE);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->text_italic_btn), FALSE);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->text_align_left_btn), FALSE);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->text_align_center_btn), FALSE);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->text_align_right_btn), FALSE);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->text_outline_btn), FALSE);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->text_shadow_btn), FALSE);
    }

    state->ui_updating = false;
    floating_toolbar_sync_color(state);
}

void text_bar_delete_active(AppState *state) {
    if (state->active_layer < 0) return;

    if (!text_layer_is_empty(&state->layers[state->active_layer])) {
        app_state_checkpoint(state);
    }
    app_state_remove_layer(state, state->active_layer);
    text_bar_sync_ui(state);
    gtk_widget_queue_draw(state->ui->canvas);
    window_update_ui(state);
}

static void on_text_add_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    AppState *state = (AppState *)user_data;
    if (!state->image) return;

    int img_w = cairo_image_surface_get_width(state->image);
    int img_h = cairo_image_surface_get_height(state->image);
    double step_x = fmin(20.0, fmax(4.0, img_w * 0.08));
    double step_y = fmin(20.0, fmax(4.0, img_h * 0.08));
    double x = img_w * 0.1 + (state->layer_count % 8) * step_x;
    double y = img_h * 0.1 + (state->layer_count % 8) * step_y;
    x = CLAMP(x, 0.0, fmax(0.0, img_w - 16.0));
    y = CLAMP(y, 0.0, fmax(0.0, img_h - 16.0));
    if (app_state_add_layer(state, x, y) < 0) {
        gtk_label_set_text(GTK_LABEL(state->ui->status_label),
                           "Достигнут лимит текстовых слоёв");
        return;
    }

    text_bar_sync_ui(state);
    gtk_widget_grab_focus(state->ui->text_view);
    gtk_widget_queue_draw(state->ui->canvas);
    window_update_ui(state);
}

static void on_text_del_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    text_bar_delete_active((AppState *)user_data);
}

static void on_text_up_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    AppState *state = (AppState *)user_data;
    if (app_state_move_layer(state, state->active_layer, 1)) {
        text_bar_sync_ui(state);
        gtk_widget_queue_draw(state->ui->canvas);
        window_update_ui(state);
    }
}

static void on_text_down_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    AppState *state = (AppState *)user_data;
    if (app_state_move_layer(state, state->active_layer, -1)) {
        text_bar_sync_ui(state);
        gtk_widget_queue_draw(state->ui->canvas);
        window_update_ui(state);
    }
}

static void on_text_buffer_changed(GtkTextBuffer *buf, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating || state->active_layer < 0) return;

    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(buf, &start, &end);
    char *txt = gtk_text_buffer_get_text(buf, &start, &end, FALSE);

    TextLayer *l = &state->layers[state->active_layer];
    if (g_strcmp0(l->content, txt) == 0) {
        g_free(txt);
        return;
    }

    app_state_checkpoint_edit(state, EDIT_TEXT);
    g_free(l->content);
    l->content = txt;
    gtk_widget_queue_draw(state->ui->canvas);
    window_update_ui(state);
}

static void on_font_family_changed(GtkComboBox *combo, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating || state->active_layer < 0) return;

    const char *fam = gtk_combo_box_get_active_id(combo);
    if (!fam) return;

    checkpoint_active_layer_edit(state, EDIT_FONT_FAMILY);
    TextLayer *l = &state->layers[state->active_layer];
    g_free(l->font_family);
    l->font_family = g_strdup(fam);

    gtk_widget_queue_draw(state->ui->canvas);
    window_update_ui(state);
}

static void on_fonts_dir_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    AppState *state = (AppState *)user_data;
    WindowUi *ui = state->ui;

    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        "Выберите папку со шрифтами",
        GTK_WINDOW(ui->window),
        GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
        "_Отмена", GTK_RESPONSE_CANCEL,
        "_Подключить", GTK_RESPONSE_ACCEPT,
        NULL
    );

    char *portable_dir = fonts_get_portable_dir();
    if (portable_dir && g_file_test(portable_dir, G_FILE_TEST_IS_DIR)) {
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dlg), portable_dir);
    }
    g_free(portable_dir);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        char *dir_path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (dir_path) {
            if (fonts_add_dir(dir_path)) {
                state->ui_updating = true;
                populate_font_combo(GTK_COMBO_BOX_TEXT(ui->text_font_combo));
                state->ui_updating = false;

                text_bar_sync_ui(state);
                gtk_widget_queue_draw(ui->canvas);
                gtk_label_set_text(GTK_LABEL(ui->status_label), "Шрифты из папки подключены");
            } else {
                window_show_error(state, "Не удалось загрузить шрифты из выбранной папки");
            }
            g_free(dir_path);
        }
    }

    gtk_widget_destroy(dlg);
}

static void on_font_size_changed(GtkSpinButton *spin, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating || state->active_layer < 0) return;

    checkpoint_active_layer_edit(state, EDIT_FONT_SIZE);
    state->layers[state->active_layer].font_size = gtk_spin_button_get_value(spin);
    gtk_widget_queue_draw(state->ui->canvas);
    window_update_ui(state);
}

static void on_text_bold_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating || state->active_layer < 0) return;

    checkpoint_active_layer(state);
    state->layers[state->active_layer].bold = gtk_toggle_button_get_active(btn);
    gtk_widget_queue_draw(state->ui->canvas);
    window_update_ui(state);
}

static void on_text_italic_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating || state->active_layer < 0) return;

    checkpoint_active_layer(state);
    state->layers[state->active_layer].italic = gtk_toggle_button_get_active(btn);
    gtk_widget_queue_draw(state->ui->canvas);
    window_update_ui(state);
}

static void set_text_align(AppState *state, TextAlign align) {
    if (state->ui_updating || state->active_layer < 0) return;
    if (state->layers[state->active_layer].align == align) {
        text_bar_sync_ui(state);
        return;
    }
    checkpoint_active_layer(state);
    state->layers[state->active_layer].align = align;
    text_bar_sync_ui(state);
    gtk_widget_queue_draw(state->ui->canvas);
    window_update_ui(state);
}

static void on_text_align_left_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating) return;
    if (gtk_toggle_button_get_active(btn)) set_text_align(state, TEXT_ALIGN_LEFT);
    else text_bar_sync_ui(state);
}

static void on_text_align_center_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating) return;
    if (gtk_toggle_button_get_active(btn)) set_text_align(state, TEXT_ALIGN_CENTER);
    else text_bar_sync_ui(state);
}

static void on_text_align_right_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating) return;
    if (gtk_toggle_button_get_active(btn)) set_text_align(state, TEXT_ALIGN_RIGHT);
    else text_bar_sync_ui(state);
}

static void on_color_set(GtkColorButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating || state->active_layer < 0) return;

    checkpoint_active_layer(state);
    gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(btn), &state->layers[state->active_layer].color);
    floating_toolbar_sync_color(state);
    gtk_widget_queue_draw(state->ui->canvas);
    window_update_ui(state);
}

static void on_text_outline_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating || state->active_layer < 0) return;

    checkpoint_active_layer(state);
    bool active = gtk_toggle_button_get_active(btn);
    state->layers[state->active_layer].outline = active;
    gtk_widget_set_sensitive(state->ui->text_outline_color_btn, active);
    gtk_widget_queue_draw(state->ui->canvas);
    window_update_ui(state);
}

static void on_outline_color_set(GtkColorButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating || state->active_layer < 0) return;

    checkpoint_active_layer(state);
    gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(btn), &state->layers[state->active_layer].outline_color);
    gtk_widget_queue_draw(state->ui->canvas);
    window_update_ui(state);
}

static void on_text_shadow_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating || state->active_layer < 0) return;

    checkpoint_active_layer(state);
    state->layers[state->active_layer].shadow = gtk_toggle_button_get_active(btn);
    gtk_widget_queue_draw(state->ui->canvas);
    window_update_ui(state);
}

GtkWidget *text_bar_create(AppState *state) {
    WindowUi *ui = state->ui;
    ui->text_revealer = gtk_revealer_new();

    GtkWidget *text_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_margin_start(text_vbox, 10);
    gtk_widget_set_margin_end(text_vbox, 10);
    gtk_widget_set_margin_top(text_vbox, 6);
    gtk_widget_set_margin_bottom(text_vbox, 6);

    GtkWidget *text_row1 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *text_row2 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);

    GtkWidget *btn_txt_add = gtk_button_new_with_label("+ Слой");

    ui->text_view = gtk_text_view_new();
    ui->text_buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(ui->text_view));
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(ui->text_view), GTK_WRAP_WORD_CHAR);
    gtk_widget_set_tooltip_text(ui->text_view, "Многострочный текст слоя (Enter — перенос строки)");

    GtkWidget *text_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(text_scroll),
                                   GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(text_scroll), GTK_SHADOW_IN);
    gtk_widget_set_size_request(text_scroll, 260, 48);
    gtk_widget_set_hexpand(text_scroll, TRUE);
    gtk_container_add(GTK_CONTAINER(text_scroll), ui->text_view);

    GtkWidget *order_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(order_box), "linked");
    ui->btn_text_down = gtk_button_new_from_icon_name("go-down-symbolic", GTK_ICON_SIZE_BUTTON);
    ui->btn_text_up   = gtk_button_new_from_icon_name("go-up-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(ui->btn_text_down, "Опустить слой ниже");
    gtk_widget_set_tooltip_text(ui->btn_text_up, "Поднять слой выше");
    gtk_box_pack_start(GTK_BOX(order_box), ui->btn_text_down, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(order_box), ui->btn_text_up, FALSE, FALSE, 0);

    ui->btn_text_del = gtk_button_new_from_icon_name("user-trash-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(ui->btn_text_del, "Удалить выбранный слой (Delete)");

    gtk_box_pack_start(GTK_BOX(text_row1), btn_txt_add, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(text_row1), text_scroll, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(text_row1), order_box, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(text_row1), ui->btn_text_del, FALSE, FALSE, 0);

    /* Строка 2: шрифт, размер, стили, выравнивание, цвета и эффекты */
    ui->text_font_combo = gtk_combo_box_text_new();
    populate_font_combo(GTK_COMBO_BOX_TEXT(ui->text_font_combo));
    gtk_widget_set_size_request(ui->text_font_combo, 170, -1);

    GtkWidget *btn_fonts_dir = gtk_button_new_from_icon_name("folder-open-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(btn_fonts_dir, "Подключить папку со шрифтами (.ttf / .otf)");

    ui->text_size_spin = gtk_spin_button_new_with_range(1, 2048, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(ui->text_size_spin), 32);
    gtk_widget_set_tooltip_text(ui->text_size_spin, "Размер шрифта (pt)");

    GtkWidget *style_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(style_box), "linked");
    ui->text_bold_btn = gtk_toggle_button_new();
    gtk_button_set_image(GTK_BUTTON(ui->text_bold_btn),
                         gtk_image_new_from_icon_name("format-text-bold-symbolic", GTK_ICON_SIZE_BUTTON));
    gtk_widget_set_tooltip_text(ui->text_bold_btn, "Жирный");
    ui->text_italic_btn = gtk_toggle_button_new();
    gtk_button_set_image(GTK_BUTTON(ui->text_italic_btn),
                         gtk_image_new_from_icon_name("format-text-italic-symbolic", GTK_ICON_SIZE_BUTTON));
    gtk_widget_set_tooltip_text(ui->text_italic_btn, "Курсив");
    gtk_box_pack_start(GTK_BOX(style_box), ui->text_bold_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(style_box), ui->text_italic_btn, FALSE, FALSE, 0);

    GtkWidget *align_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(align_box), "linked");
    ui->text_align_left_btn = gtk_toggle_button_new();
    gtk_button_set_image(GTK_BUTTON(ui->text_align_left_btn),
                         gtk_image_new_from_icon_name("format-justify-left-symbolic", GTK_ICON_SIZE_BUTTON));
    gtk_widget_set_tooltip_text(ui->text_align_left_btn, "По левому краю");
    ui->text_align_center_btn = gtk_toggle_button_new();
    gtk_button_set_image(GTK_BUTTON(ui->text_align_center_btn),
                         gtk_image_new_from_icon_name("format-justify-center-symbolic", GTK_ICON_SIZE_BUTTON));
    gtk_widget_set_tooltip_text(ui->text_align_center_btn, "По центру");
    ui->text_align_right_btn = gtk_toggle_button_new();
    gtk_button_set_image(GTK_BUTTON(ui->text_align_right_btn),
                         gtk_image_new_from_icon_name("format-justify-right-symbolic", GTK_ICON_SIZE_BUTTON));
    gtk_widget_set_tooltip_text(ui->text_align_right_btn, "По правому краю");
    gtk_box_pack_start(GTK_BOX(align_box), ui->text_align_left_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(align_box), ui->text_align_center_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(align_box), ui->text_align_right_btn, FALSE, FALSE, 0);

    GdkRGBA white = { 1.0, 1.0, 1.0, 1.0 };
    GdkRGBA black = { 0.0, 0.0, 0.0, 1.0 };
    ui->text_color_btn = gtk_color_button_new_with_rgba(&white);
    gtk_color_chooser_set_use_alpha(GTK_COLOR_CHOOSER(ui->text_color_btn), TRUE);
    gtk_widget_set_tooltip_text(ui->text_color_btn, "Цвет текста");

    GtkWidget *fx_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(fx_box), "linked");
    ui->text_outline_btn = gtk_toggle_button_new_with_label("Обводка");
    ui->text_outline_color_btn = gtk_color_button_new_with_rgba(&black);
    gtk_color_chooser_set_use_alpha(GTK_COLOR_CHOOSER(ui->text_outline_color_btn), TRUE);
    gtk_widget_set_tooltip_text(ui->text_outline_color_btn, "Цвет обводки");
    ui->text_shadow_btn  = gtk_toggle_button_new_with_label("Тень");
    gtk_box_pack_start(GTK_BOX(fx_box), ui->text_outline_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(fx_box), ui->text_outline_color_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(fx_box), ui->text_shadow_btn, FALSE, FALSE, 0);

    g_signal_connect(btn_txt_add, "clicked", G_CALLBACK(on_text_add_clicked), state);
    g_signal_connect(ui->text_buffer, "changed", G_CALLBACK(on_text_buffer_changed), state);
    g_signal_connect(ui->btn_text_up, "clicked", G_CALLBACK(on_text_up_clicked), state);
    g_signal_connect(ui->btn_text_down, "clicked", G_CALLBACK(on_text_down_clicked), state);
    g_signal_connect(ui->text_font_combo, "changed", G_CALLBACK(on_font_family_changed), state);
    g_signal_connect(btn_fonts_dir, "clicked", G_CALLBACK(on_fonts_dir_clicked), state);
    g_signal_connect(ui->text_size_spin, "value-changed", G_CALLBACK(on_font_size_changed), state);
    g_signal_connect(ui->text_bold_btn, "toggled", G_CALLBACK(on_text_bold_toggled), state);
    g_signal_connect(ui->text_italic_btn, "toggled", G_CALLBACK(on_text_italic_toggled), state);
    g_signal_connect(ui->text_align_left_btn, "toggled", G_CALLBACK(on_text_align_left_toggled), state);
    g_signal_connect(ui->text_align_center_btn, "toggled", G_CALLBACK(on_text_align_center_toggled), state);
    g_signal_connect(ui->text_align_right_btn, "toggled", G_CALLBACK(on_text_align_right_toggled), state);
    g_signal_connect(ui->text_color_btn, "color-set", G_CALLBACK(on_color_set), state);
    g_signal_connect(ui->text_outline_btn, "toggled", G_CALLBACK(on_text_outline_toggled), state);
    g_signal_connect(ui->text_outline_color_btn, "color-set", G_CALLBACK(on_outline_color_set), state);
    g_signal_connect(ui->text_shadow_btn, "toggled", G_CALLBACK(on_text_shadow_toggled), state);
    g_signal_connect(ui->btn_text_del, "clicked", G_CALLBACK(on_text_del_clicked), state);

    gtk_box_pack_start(GTK_BOX(text_row2), ui->text_font_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(text_row2), btn_fonts_dir, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(text_row2), ui->text_size_spin, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(text_row2), style_box, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(text_row2), align_box, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(text_row2), ui->text_color_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(text_row2), fx_box, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(text_vbox), text_row1, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(text_vbox), text_row2, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(ui->text_revealer), text_vbox);
    return ui->text_revealer;
}
