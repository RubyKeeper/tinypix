#include "ui/window_internal.h"
#include "ui/canvas.h"

/* --- Контекстная панель обрезки --- */

static void on_crop_aspect_changed(GtkComboBox *combo, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    int idx = gtk_combo_box_get_active(combo);
    if (idx < 0) idx = 0;
    state->crop.aspect = (CropAspect)idx;
    canvas_crop_apply_aspect(state);
}

static void on_crop_apply_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    window_apply_crop((AppState *)user_data);
}

static void on_crop_cancel_clicked(GtkWidget *w, gpointer user_data) {
    (void)w;
    window_set_tool((AppState *)user_data, TOOL_VIEW);
}

GtkWidget *crop_bar_create(AppState *state) {
    WindowUi *ui = state->ui;
    ui->crop_revealer = gtk_revealer_new();

    GtkWidget *crop_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(crop_bar, 10);
    gtk_widget_set_margin_end(crop_bar, 10);
    gtk_widget_set_margin_top(crop_bar, 6);
    gtk_widget_set_margin_bottom(crop_bar, 6);

    ui->crop_info_label = gtk_label_new("");
    GtkWidget *lbl_aspect = gtk_label_new("Пропорции:");
    ui->crop_aspect_combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(ui->crop_aspect_combo), "free", "Свободно");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(ui->crop_aspect_combo), "1:1",  "1:1 (Квадрат)");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(ui->crop_aspect_combo), "4:3",  "4:3");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(ui->crop_aspect_combo), "16:9", "16:9");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(ui->crop_aspect_combo), "orig", "Как у исходника");
    gtk_combo_box_set_active(GTK_COMBO_BOX(ui->crop_aspect_combo), 0);
    g_signal_connect(ui->crop_aspect_combo, "changed", G_CALLBACK(on_crop_aspect_changed), state);

    GtkWidget *btn_crop_apply = gtk_button_new_with_label("Применить");
    GtkWidget *btn_crop_cancel = gtk_button_new_with_label("Отмена");
    gtk_style_context_add_class(gtk_widget_get_style_context(btn_crop_apply), "suggested-action");

    g_signal_connect(btn_crop_apply, "clicked", G_CALLBACK(on_crop_apply_clicked), state);
    g_signal_connect(btn_crop_cancel, "clicked", G_CALLBACK(on_crop_cancel_clicked), state);

    gtk_box_pack_start(GTK_BOX(crop_bar), ui->crop_info_label, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(crop_bar), btn_crop_apply, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(crop_bar), btn_crop_cancel, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(crop_bar), ui->crop_aspect_combo, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(crop_bar), lbl_aspect, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(ui->crop_revealer), crop_bar);
    return ui->crop_revealer;
}

/* --- Контекстная панель рисования и аннотаций --- */

void draw_bar_sync_ui(AppState *state) {
    WindowUi *ui = state->ui;
    if (!ui) return;
    state->ui_updating = true;
    gtk_combo_box_set_active(GTK_COMBO_BOX(ui->draw_kind_combo), (gint)state->draw_kind);
    gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(ui->draw_color_btn), &state->draw_color);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(ui->draw_width_spin), state->draw_width);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->draw_fill_btn), state->draw_fill);

    bool can_fill = (state->draw_kind == DRAW_RECT || state->draw_kind == DRAW_ELLIPSE);
    bool has_color = (state->draw_kind != DRAW_PIXELATE && state->draw_kind != DRAW_BLUR);
    gtk_widget_set_sensitive(ui->draw_fill_btn, can_fill);
    gtk_widget_set_sensitive(ui->draw_color_btn, has_color);
    state->ui_updating = false;

    floating_toolbar_sync_color(state);
}

static void on_draw_kind_changed(GtkComboBox *combo, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating) return;
    int idx = gtk_combo_box_get_active(combo);
    if (idx >= 0) {
        state->draw_kind = (DrawToolKind)idx;
        draw_bar_sync_ui(state);
    }
}

static void on_draw_color_set(GtkColorButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating) return;
    gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(btn), &state->draw_color);
    floating_toolbar_sync_color(state);
}

static void on_draw_width_changed(GtkSpinButton *spin, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating) return;
    state->draw_width = gtk_spin_button_get_value(spin);
}

static void on_draw_fill_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating) return;
    state->draw_fill = gtk_toggle_button_get_active(btn);
}

GtkWidget *draw_bar_create(AppState *state) {
    WindowUi *ui = state->ui;
    ui->draw_revealer = gtk_revealer_new();

    GtkWidget *draw_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(draw_bar, 10);
    gtk_widget_set_margin_end(draw_bar, 10);
    gtk_widget_set_margin_top(draw_bar, 6);
    gtk_widget_set_margin_bottom(draw_bar, 6);

    GtkWidget *lbl_dtool = gtk_label_new("Инструмент:");
    ui->draw_kind_combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(ui->draw_kind_combo), "pen",         "Карандаш");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(ui->draw_kind_combo), "highlighter", "Маркер");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(ui->draw_kind_combo), "line",        "Линия");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(ui->draw_kind_combo), "arrow",       "Стрелка");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(ui->draw_kind_combo), "rect",        "Прямоугольник");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(ui->draw_kind_combo), "ellipse",     "Овал");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(ui->draw_kind_combo), "pixelate",    "Пикселизация");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(ui->draw_kind_combo), "blur",        "Размытие");

    ui->draw_color_btn = gtk_color_button_new_with_rgba(&state->draw_color);
    gtk_color_chooser_set_use_alpha(GTK_COLOR_CHOOSER(ui->draw_color_btn), TRUE);
    gtk_widget_set_tooltip_text(ui->draw_color_btn, "Цвет рисования (включая прозрачность)");

    GtkWidget *lbl_dsize = gtk_label_new("Размер:");
    ui->draw_width_spin = gtk_spin_button_new_with_range(1, 64, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(ui->draw_width_spin), state->draw_width);
    gtk_widget_set_tooltip_text(ui->draw_width_spin, "Толщина линии / размер пикселей и размытия");

    ui->draw_fill_btn = gtk_toggle_button_new_with_label("Заливка");
    gtk_widget_set_tooltip_text(ui->draw_fill_btn, "Заливать прямоугольник / овал");

    GtkWidget *lbl_dhint = gtk_label_new("Зажмите ЛКМ на холсте для рисования (Esc — выход)");
    gtk_style_context_add_class(gtk_widget_get_style_context(lbl_dhint), "dim-label");

    g_signal_connect(ui->draw_kind_combo, "changed", G_CALLBACK(on_draw_kind_changed), state);
    g_signal_connect(ui->draw_color_btn, "color-set", G_CALLBACK(on_draw_color_set), state);
    g_signal_connect(ui->draw_width_spin, "value-changed", G_CALLBACK(on_draw_width_changed), state);
    g_signal_connect(ui->draw_fill_btn, "toggled", G_CALLBACK(on_draw_fill_toggled), state);

    gtk_box_pack_start(GTK_BOX(draw_bar), lbl_dtool, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(draw_bar), ui->draw_kind_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(draw_bar), ui->draw_color_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(draw_bar), lbl_dsize, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(draw_bar), ui->draw_width_spin, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(draw_bar), ui->draw_fill_btn, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(draw_bar), lbl_dhint, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(ui->draw_revealer), draw_bar);
    return ui->draw_revealer;
}
