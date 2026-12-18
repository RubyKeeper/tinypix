#include "ui/dialogs.h"
#include <math.h>
#include <string.h>

#define RESIZE_MIN_PX 1
#define RESIZE_MAX_PX 16383 /* Лимит WebP (WEBP_MAX_DIMENSION) */

typedef struct {
    GtkWidget *spin_w;
    GtkWidget *spin_h;
    GtkWidget *check_ratio;
    double aspect;
    bool updating;
} ResizeCtx;

static void on_width_changed(GtkSpinButton *spin, gpointer user_data) {
    ResizeCtx *ctx = (ResizeCtx *)user_data;
    if (ctx->updating || !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(ctx->check_ratio))) {
        return;
    }

    ctx->updating = true;
    int w = gtk_spin_button_get_value_as_int(spin);
    int h = CLAMP((int)round((double)w / ctx->aspect), RESIZE_MIN_PX, RESIZE_MAX_PX);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(ctx->spin_h), (double)h);
    ctx->updating = false;
}

static void on_height_changed(GtkSpinButton *spin, gpointer user_data) {
    ResizeCtx *ctx = (ResizeCtx *)user_data;
    if (ctx->updating || !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(ctx->check_ratio))) {
        return;
    }

    ctx->updating = true;
    int h = gtk_spin_button_get_value_as_int(spin);
    int w = CLAMP((int)round((double)h * ctx->aspect), RESIZE_MIN_PX, RESIZE_MAX_PX);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(ctx->spin_w), (double)w);
    ctx->updating = false;
}

bool dialogs_show_resize(GtkWindow *parent, int orig_w, int orig_h, int *out_w, int *out_h) {
    if (orig_w <= 0 || orig_h <= 0 || !out_w || !out_h) {
        return false;
    }

    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Изменить размер",
        parent,
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        "_Отмена", GTK_RESPONSE_CANCEL,
        "_Применить", GTK_RESPONSE_OK,
        NULL
    );
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_OK);
    gtk_window_set_resizable(GTK_WINDOW(dlg), FALSE);

    GtkWidget *btn_ok = gtk_dialog_get_widget_for_response(GTK_DIALOG(dlg), GTK_RESPONSE_OK);
    gtk_style_context_add_class(gtk_widget_get_style_context(btn_ok), "suggested-action");

    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_widget_set_margin_start(grid, 16);
    gtk_widget_set_margin_end(grid, 16);
    gtk_widget_set_margin_top(grid, 14);
    gtk_widget_set_margin_bottom(grid, 14);
    gtk_container_add(GTK_CONTAINER(content), grid);

    GtkWidget *lbl_w = gtk_label_new("Ширина (px):");
    GtkWidget *lbl_h = gtk_label_new("Высота (px):");
    gtk_widget_set_halign(lbl_w, GTK_ALIGN_START);
    gtk_widget_set_halign(lbl_h, GTK_ALIGN_START);

    GtkWidget *spin_w = gtk_spin_button_new_with_range(RESIZE_MIN_PX, RESIZE_MAX_PX, 1);
    GtkWidget *spin_h = gtk_spin_button_new_with_range(RESIZE_MIN_PX, RESIZE_MAX_PX, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(spin_w), (double)orig_w);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(spin_h), (double)orig_h);
    gtk_entry_set_activates_default(GTK_ENTRY(spin_w), TRUE);
    gtk_entry_set_activates_default(GTK_ENTRY(spin_h), TRUE);
    gtk_entry_set_activates_default(GTK_ENTRY(spin_w), TRUE);
    gtk_entry_set_activates_default(GTK_ENTRY(spin_h), TRUE);

    GtkWidget *check_ratio = gtk_check_button_new_with_label("Сохранять пропорции");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(check_ratio), TRUE);

    char *orig_text = g_strdup_printf("Текущий размер: %d × %d px", orig_w, orig_h);
    GtkWidget *lbl_orig = gtk_label_new(orig_text);
    g_free(orig_text);
    gtk_widget_set_halign(lbl_orig, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(lbl_orig), "dim-label");

    gtk_grid_attach(GTK_GRID(grid), lbl_w,       0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), spin_w,      1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), lbl_h,       0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), spin_h,      1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), check_ratio, 0, 2, 2, 1);
    gtk_grid_attach(GTK_GRID(grid), lbl_orig,    0, 3, 2, 1);

    ResizeCtx ctx = {
        .spin_w = spin_w,
        .spin_h = spin_h,
        .check_ratio = check_ratio,
        .aspect = (double)orig_w / (double)orig_h,
        .updating = false
    };

    g_signal_connect(spin_w, "value-changed", G_CALLBACK(on_width_changed), &ctx);
    g_signal_connect(spin_h, "value-changed", G_CALLBACK(on_height_changed), &ctx);

    gtk_widget_show_all(dlg);
    bool accepted = (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK);

    if (accepted) {
        gtk_spin_button_update(GTK_SPIN_BUTTON(spin_w));
        gtk_spin_button_update(GTK_SPIN_BUTTON(spin_h));
        *out_w = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(spin_w));
        *out_h = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(spin_h));
    }

    gtk_widget_destroy(dlg);
    return accepted;
}

/* --- Выбор фона для нового холста / размера холста --- */

typedef struct {
    GtkWidget *combo_bg;
    GtkWidget *color_btn;
} BgCtx;

static void on_bg_combo_changed(GtkComboBox *combo, gpointer user_data) {
    BgCtx *ctx = (BgCtx *)user_data;
    const char *id = gtk_combo_box_get_active_id(combo);
    bool is_custom = (id && strcmp(id, "custom") == 0);
    gtk_widget_set_sensitive(ctx->color_btn, is_custom);
}

static GtkWidget *create_bg_combo(void) {
    GtkWidget *combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo), "white",       "Белый");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo), "transparent", "Прозрачный");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo), "black",       "Чёрный");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo), "custom",      "Свой цвет");
    return combo;
}

static GdkRGBA resolve_bg_choice(GtkComboBox *combo, GtkColorButton *color_btn) {
    const char *id = gtk_combo_box_get_active_id(combo);
    if (id && strcmp(id, "transparent") == 0) return (GdkRGBA){ 0.0, 0.0, 0.0, 0.0 };
    if (id && strcmp(id, "black") == 0)       return (GdkRGBA){ 0.0, 0.0, 0.0, 1.0 };
    if (id && strcmp(id, "custom") == 0) {
        GdkRGBA c = { 1.0, 1.0, 1.0, 1.0 };
        gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(color_btn), &c);
        return c;
    }
    return (GdkRGBA){ 1.0, 1.0, 1.0, 1.0 };
}

bool dialogs_show_new_image(GtkWindow *parent, int *out_w, int *out_h, GdkRGBA *out_bg) {
    if (!out_w || !out_h || !out_bg) return false;

    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Новый холст",
        parent,
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        "_Отмена", GTK_RESPONSE_CANCEL,
        "_Создать", GTK_RESPONSE_OK,
        NULL
    );
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_OK);
    gtk_window_set_resizable(GTK_WINDOW(dlg), FALSE);

    GtkWidget *btn_ok = gtk_dialog_get_widget_for_response(GTK_DIALOG(dlg), GTK_RESPONSE_OK);
    gtk_style_context_add_class(gtk_widget_get_style_context(btn_ok), "suggested-action");

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_widget_set_margin_start(grid, 16);
    gtk_widget_set_margin_end(grid, 16);
    gtk_widget_set_margin_top(grid, 14);
    gtk_widget_set_margin_bottom(grid, 14);
    gtk_container_add(GTK_CONTAINER(gtk_dialog_get_content_area(GTK_DIALOG(dlg))), grid);

    GtkWidget *spin_w = gtk_spin_button_new_with_range(RESIZE_MIN_PX, RESIZE_MAX_PX, 1);
    GtkWidget *spin_h = gtk_spin_button_new_with_range(RESIZE_MIN_PX, RESIZE_MAX_PX, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(spin_w), 1280.0);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(spin_h), 720.0);
    gtk_entry_set_activates_default(GTK_ENTRY(spin_w), TRUE);
    gtk_entry_set_activates_default(GTK_ENTRY(spin_h), TRUE);

    GtkWidget *combo_bg = create_bg_combo();
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(combo_bg), "white");

    GdkRGBA init_c = { 1.0, 1.0, 1.0, 1.0 };
    GtkWidget *color_btn = gtk_color_button_new_with_rgba(&init_c);
    gtk_color_chooser_set_use_alpha(GTK_COLOR_CHOOSER(color_btn), TRUE);
    gtk_widget_set_sensitive(color_btn, FALSE);

    GtkWidget *bg_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_pack_start(GTK_BOX(bg_box), combo_bg, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(bg_box), color_btn, FALSE, FALSE, 0);

    BgCtx bg_ctx = { .combo_bg = combo_bg, .color_btn = color_btn };
    g_signal_connect(combo_bg, "changed", G_CALLBACK(on_bg_combo_changed), &bg_ctx);

    GtkWidget *lw = gtk_label_new("Ширина (px):");
    GtkWidget *lh = gtk_label_new("Высота (px):");
    GtkWidget *lb = gtk_label_new("Фон:");
    gtk_widget_set_halign(lw, GTK_ALIGN_START);
    gtk_widget_set_halign(lh, GTK_ALIGN_START);
    gtk_widget_set_halign(lb, GTK_ALIGN_START);

    gtk_grid_attach(GTK_GRID(grid), lw,     0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), spin_w, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), lh,     0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), spin_h, 1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), lb,     0, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), bg_box, 1, 2, 1, 1);

    gtk_widget_show_all(dlg);
    bool accepted = (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK);
    if (accepted) {
        gtk_spin_button_update(GTK_SPIN_BUTTON(spin_w));
        gtk_spin_button_update(GTK_SPIN_BUTTON(spin_h));
        *out_w = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(spin_w));
        *out_h = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(spin_h));
        *out_bg = resolve_bg_choice(GTK_COMBO_BOX(combo_bg), GTK_COLOR_BUTTON(color_btn));
    }

    gtk_widget_destroy(dlg);
    return accepted;
}

/* --- Размер холста (с якорем 3×3) --- */

typedef struct {
    GtkWidget *btns[9];
    int        anchor_idx;
    bool       updating;
} AnchorCtx;

static void on_anchor_toggled(GtkToggleButton *btn, gpointer user_data) {
    AnchorCtx *ctx = (AnchorCtx *)user_data;
    if (ctx->updating) return;

    ctx->updating = true;
    int clicked = -1;
    for (int i = 0; i < 9; i++) {
        if (ctx->btns[i] == GTK_WIDGET(btn)) clicked = i;
    }
    if (clicked >= 0) {
        ctx->anchor_idx = clicked;
        for (int i = 0; i < 9; i++) {
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ctx->btns[i]), i == clicked);
        }
    }
    ctx->updating = false;
}

bool dialogs_show_canvas_size(GtkWindow *parent, int orig_w, int orig_h,
                              int *out_w, int *out_h, int *out_off_x, int *out_off_y,
                              GdkRGBA *out_bg) {
    if (orig_w <= 0 || orig_h <= 0 || !out_w || !out_h || !out_off_x || !out_off_y || !out_bg) {
        return false;
    }

    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Размер холста",
        parent,
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        "_Отмена", GTK_RESPONSE_CANCEL,
        "_Применить", GTK_RESPONSE_OK,
        NULL
    );
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_OK);
    gtk_window_set_resizable(GTK_WINDOW(dlg), FALSE);

    GtkWidget *btn_ok = gtk_dialog_get_widget_for_response(GTK_DIALOG(dlg), GTK_RESPONSE_OK);
    gtk_style_context_add_class(gtk_widget_get_style_context(btn_ok), "suggested-action");

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_widget_set_margin_start(grid, 16);
    gtk_widget_set_margin_end(grid, 16);
    gtk_widget_set_margin_top(grid, 14);
    gtk_widget_set_margin_bottom(grid, 14);
    gtk_container_add(GTK_CONTAINER(gtk_dialog_get_content_area(GTK_DIALOG(dlg))), grid);

    GtkWidget *spin_w = gtk_spin_button_new_with_range(RESIZE_MIN_PX, RESIZE_MAX_PX, 1);
    GtkWidget *spin_h = gtk_spin_button_new_with_range(RESIZE_MIN_PX, RESIZE_MAX_PX, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(spin_w), (double)orig_w);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(spin_h), (double)orig_h);
    gtk_entry_set_activates_default(GTK_ENTRY(spin_w), TRUE);
    gtk_entry_set_activates_default(GTK_ENTRY(spin_h), TRUE);

    GtkWidget *anchor_grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(anchor_grid), 2);
    gtk_grid_set_column_spacing(GTK_GRID(anchor_grid), 2);
    static const char *arrows[9] = { "↖", "↑", "↗", "←", "•", "→", "↙", "↓", "↘" };
    AnchorCtx actx = { .anchor_idx = 4, .updating = false };

    for (int i = 0; i < 9; i++) {
        GtkWidget *b = gtk_toggle_button_new_with_label(arrows[i]);
        gtk_widget_set_size_request(b, 32, 32);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), i == 4);
        actx.btns[i] = b;
        g_signal_connect(b, "toggled", G_CALLBACK(on_anchor_toggled), &actx);
        gtk_grid_attach(GTK_GRID(anchor_grid), b, i % 3, i / 3, 1, 1);
    }

    GtkWidget *combo_bg = create_bg_combo();
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(combo_bg), "transparent");
    GdkRGBA init_c = { 1.0, 1.0, 1.0, 1.0 };
    GtkWidget *color_btn = gtk_color_button_new_with_rgba(&init_c);
    gtk_color_chooser_set_use_alpha(GTK_COLOR_CHOOSER(color_btn), TRUE);
    gtk_widget_set_sensitive(color_btn, FALSE);

    GtkWidget *bg_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_pack_start(GTK_BOX(bg_box), combo_bg, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(bg_box), color_btn, FALSE, FALSE, 0);

    BgCtx bg_ctx = { .combo_bg = combo_bg, .color_btn = color_btn };
    g_signal_connect(combo_bg, "changed", G_CALLBACK(on_bg_combo_changed), &bg_ctx);

    GtkWidget *lw = gtk_label_new("Ширина (px):");
    GtkWidget *lh = gtk_label_new("Высота (px):");
    GtkWidget *la = gtk_label_new("Якорь:");
    GtkWidget *lb = gtk_label_new("Фон полей:");
    gtk_widget_set_halign(lw, GTK_ALIGN_START);
    gtk_widget_set_halign(lh, GTK_ALIGN_START);
    gtk_widget_set_halign(la, GTK_ALIGN_START);
    gtk_widget_set_halign(lb, GTK_ALIGN_START);

    gtk_grid_attach(GTK_GRID(grid), lw,          0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), spin_w,      1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), lh,          0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), spin_h,      1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), la,          0, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), anchor_grid, 1, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), lb,          0, 3, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), bg_box,      1, 3, 1, 1);

    gtk_widget_show_all(dlg);
    bool accepted = (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK);
    if (accepted) {
        gtk_spin_button_update(GTK_SPIN_BUTTON(spin_w));
        gtk_spin_button_update(GTK_SPIN_BUTTON(spin_h));
        int nw = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(spin_w));
        int nh = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(spin_h));
        int ax = actx.anchor_idx % 3;
        int ay = actx.anchor_idx / 3;
        *out_w = nw;
        *out_h = nh;
        *out_off_x = (nw - orig_w) * ax / 2;
        *out_off_y = (nh - orig_h) * ay / 2;
        *out_bg = resolve_bg_choice(GTK_COMBO_BOX(combo_bg), GTK_COLOR_BUTTON(color_btn));
    }

    gtk_widget_destroy(dlg);
    return accepted;
}

/* --- Цветокоррекция с живым предпросмотром --- */

typedef struct {
    GtkWidget        *s_bright;
    GtkWidget        *s_contrast;
    GtkWidget        *s_sat;
    GtkWidget        *chk_gray;
    GtkWidget        *chk_invert;
    ColorAdjustParams params;
    ColorPreviewCb    preview_cb;
    gpointer          user_data;
    guint             timer_id;
    bool              updating;
} ColorDlgCtx;

static void read_color_params(ColorDlgCtx *ctx) {
    ctx->params.brightness = gtk_range_get_value(GTK_RANGE(ctx->s_bright)) / 100.0;
    ctx->params.contrast   = gtk_range_get_value(GTK_RANGE(ctx->s_contrast)) / 100.0;
    ctx->params.saturation = gtk_range_get_value(GTK_RANGE(ctx->s_sat)) / 100.0;
    ctx->params.grayscale  = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(ctx->chk_gray));
    ctx->params.invert     = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(ctx->chk_invert));
}

static gboolean on_color_preview_timer(gpointer data) {
    ColorDlgCtx *ctx = (ColorDlgCtx *)data;
    ctx->timer_id = 0;
    read_color_params(ctx);
    if (ctx->preview_cb) {
        ctx->preview_cb(&ctx->params, ctx->user_data);
    }
    return G_SOURCE_REMOVE;
}

static void schedule_color_preview(ColorDlgCtx *ctx) {
    if (ctx->updating) return;
    if (ctx->timer_id) {
        g_source_remove(ctx->timer_id);
    }
    ctx->timer_id = g_timeout_add(25, on_color_preview_timer, ctx);
}

static void on_color_param_changed(GtkWidget *w, gpointer user_data) {
    (void)w;
    schedule_color_preview((ColorDlgCtx *)user_data);
}

static void on_color_reset_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ColorDlgCtx *ctx = (ColorDlgCtx *)user_data;
    if (ctx->timer_id) {
        g_source_remove(ctx->timer_id);
        ctx->timer_id = 0;
    }
    ctx->updating = true;
    gtk_range_set_value(GTK_RANGE(ctx->s_bright), 0.0);
    gtk_range_set_value(GTK_RANGE(ctx->s_contrast), 0.0);
    gtk_range_set_value(GTK_RANGE(ctx->s_sat), 0.0);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ctx->chk_gray), FALSE);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ctx->chk_invert), FALSE);
    ctx->updating = false;
    read_color_params(ctx);
    if (ctx->preview_cb) {
        ctx->preview_cb(&ctx->params, ctx->user_data);
    }
}

bool dialogs_show_color_adjust(GtkWindow *parent, ColorAdjustParams *params,
                               ColorPreviewCb preview_cb, gpointer user_data) {
    if (!params) return false;

    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Цветокоррекция",
        parent,
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        "_Отмена", GTK_RESPONSE_CANCEL,
        "_Применить", GTK_RESPONSE_OK,
        NULL
    );
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_OK);
    gtk_window_set_resizable(GTK_WINDOW(dlg), FALSE);

    GtkWidget *btn_ok = gtk_dialog_get_widget_for_response(GTK_DIALOG(dlg), GTK_RESPONSE_OK);
    gtk_style_context_add_class(gtk_widget_get_style_context(btn_ok), "suggested-action");

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_widget_set_margin_start(grid, 16);
    gtk_widget_set_margin_end(grid, 16);
    gtk_widget_set_margin_top(grid, 14);
    gtk_widget_set_margin_bottom(grid, 14);
    gtk_container_add(GTK_CONTAINER(gtk_dialog_get_content_area(GTK_DIALOG(dlg))), grid);

    GtkWidget *s_bright   = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, -100, 100, 1);
    GtkWidget *s_contrast = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, -100, 100, 1);
    GtkWidget *s_sat      = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, -100, 100, 1);
    GtkWidget *sliders[3] = { s_bright, s_contrast, s_sat };
    for (int i = 0; i < 3; i++) {
        gtk_scale_set_digits(GTK_SCALE(sliders[i]), 0);
        gtk_scale_set_value_pos(GTK_SCALE(sliders[i]), GTK_POS_RIGHT);
        gtk_widget_set_size_request(sliders[i], 230, -1);
        gtk_scale_add_mark(GTK_SCALE(sliders[i]), 0.0, GTK_POS_BOTTOM, NULL);
    }

    gtk_range_set_value(GTK_RANGE(s_bright),   params->brightness * 100.0);
    gtk_range_set_value(GTK_RANGE(s_contrast), params->contrast * 100.0);
    gtk_range_set_value(GTK_RANGE(s_sat),      params->saturation * 100.0);

    GtkWidget *chk_gray   = gtk_check_button_new_with_label("Чёрно-белое (Оттенки серого)");
    GtkWidget *chk_invert = gtk_check_button_new_with_label("Инверсия цветов");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(chk_gray),   params->grayscale);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(chk_invert), params->invert);

    GtkWidget *btn_reset = gtk_button_new_with_label("Сбросить");

    GtkWidget *l1 = gtk_label_new("Яркость:");
    GtkWidget *l2 = gtk_label_new("Контраст:");
    GtkWidget *l3 = gtk_label_new("Насыщенность:");
    gtk_widget_set_halign(l1, GTK_ALIGN_START);
    gtk_widget_set_halign(l2, GTK_ALIGN_START);
    gtk_widget_set_halign(l3, GTK_ALIGN_START);

    gtk_grid_attach(GTK_GRID(grid), l1,         0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), s_bright,   1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), l2,         0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), s_contrast, 1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), l3,         0, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), s_sat,      1, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), chk_gray,   0, 3, 2, 1);
    gtk_grid_attach(GTK_GRID(grid), chk_invert, 0, 4, 2, 1);
    gtk_grid_attach(GTK_GRID(grid), btn_reset,  0, 5, 1, 1);

    ColorDlgCtx ctx = {
        .s_bright = s_bright,
        .s_contrast = s_contrast,
        .s_sat = s_sat,
        .chk_gray = chk_gray,
        .chk_invert = chk_invert,
        .params = *params,
        .preview_cb = preview_cb,
        .user_data = user_data,
        .timer_id = 0,
        .updating = false
    };

    g_signal_connect(s_bright,   "value-changed", G_CALLBACK(on_color_param_changed), &ctx);
    g_signal_connect(s_contrast, "value-changed", G_CALLBACK(on_color_param_changed), &ctx);
    g_signal_connect(s_sat,      "value-changed", G_CALLBACK(on_color_param_changed), &ctx);
    g_signal_connect(chk_gray,   "toggled",       G_CALLBACK(on_color_param_changed), &ctx);
    g_signal_connect(chk_invert, "toggled",       G_CALLBACK(on_color_param_changed), &ctx);
    g_signal_connect(btn_reset,  "clicked",       G_CALLBACK(on_color_reset_clicked), &ctx);

    gtk_widget_show_all(dlg);
    bool accepted = (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK);

    if (ctx.timer_id) {
        g_source_remove(ctx.timer_id);
        ctx.timer_id = 0;
    }
    if (accepted) {
        read_color_params(&ctx);
        *params = ctx.params;
    }

    gtk_widget_destroy(dlg);
    return accepted;
}

UnsavedChoice dialogs_confirm_unsaved(GtkWindow *parent, const char *filepath) {
    char *base = filepath ? g_path_get_basename(filepath) : g_strdup("Безымянное изображение");

    GtkWidget *dlg = gtk_message_dialog_new(
        parent,
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        GTK_MESSAGE_WARNING,
        GTK_BUTTONS_NONE,
        "Сохранить изменения в «%s»?",
        base
    );
    g_free(base);

    gtk_message_dialog_format_secondary_text(
        GTK_MESSAGE_DIALOG(dlg),
        "Если закрыть без сохранения, последние правки будут потеряны."
    );

    gtk_dialog_add_button(GTK_DIALOG(dlg), "_Не сохранять", GTK_RESPONSE_NO);
    gtk_dialog_add_button(GTK_DIALOG(dlg), "_Отмена", GTK_RESPONSE_CANCEL);
    gtk_dialog_add_button(GTK_DIALOG(dlg), "_Сохранить", GTK_RESPONSE_YES);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_YES);

    GtkWidget *btn_no = gtk_dialog_get_widget_for_response(GTK_DIALOG(dlg), GTK_RESPONSE_NO);
    GtkWidget *btn_yes = gtk_dialog_get_widget_for_response(GTK_DIALOG(dlg), GTK_RESPONSE_YES);
    gtk_style_context_add_class(gtk_widget_get_style_context(btn_no), "destructive-action");
    gtk_style_context_add_class(gtk_widget_get_style_context(btn_yes), "suggested-action");

    gint resp = gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);

    if (resp == GTK_RESPONSE_YES) return UNSAVED_SAVE;
    if (resp == GTK_RESPONSE_NO)  return UNSAVED_DISCARD;
    return UNSAVED_CANCEL;
}
