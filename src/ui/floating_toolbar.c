#include "ui/window_internal.h"
#include "ui/window.h"

void floating_toolbar_sync_color(AppState *state) {
    WindowUi *ui = state->ui;
    if (!ui || !ui->float_color_btn) return;
    state->ui_updating = true;
    if (state->tool == TOOL_TEXT && state->active_layer >= 0 && state->active_layer < state->layer_count) {
        gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(ui->float_color_btn),
                                   &state->layers[state->active_layer].color);
    } else {
        gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(ui->float_color_btn), &state->draw_color);
    }
    state->ui_updating = false;
}

gboolean floating_toolbar_get_child_position(GtkOverlay *overlay, GtkWidget *widget,
                                             GdkRectangle *allocation, AppState *state) {
    WindowUi *ui = state->ui;
    if (!ui || widget != ui->floating_toolbar) return FALSE;

    GtkRequisition nat;
    gtk_widget_get_preferred_size(widget, NULL, &nat);

    gint ow = gtk_widget_get_allocated_width(GTK_WIDGET(overlay));
    gint oh = gtk_widget_get_allocated_height(GTK_WIDGET(overlay));
    gint max_x = MAX(0, ow - nat.width);
    gint max_y = MAX(0, oh - nat.height);

    gint x = CLAMP(ui->toolbar_x, 0, max_x);
    gint y = CLAMP(ui->toolbar_y, 0, max_y);
    if (!ui->toolbar_dragging) {
        ui->toolbar_x = x;
        ui->toolbar_y = y;
    }

    allocation->x = x;
    allocation->y = y;
    allocation->width = nat.width;
    allocation->height = nat.height;
    return TRUE;
}

static gboolean on_toolbar_drag_press(GtkWidget *widget, GdkEventButton *event, AppState *state) {
    (void)widget;
    WindowUi *ui = state->ui;
    if (event->button == 1) {
        ui->toolbar_dragging = TRUE;
        ui->drag_start_root_x = event->x_root;
        ui->drag_start_root_y = event->y_root;
        ui->drag_orig_x = ui->toolbar_x;
        ui->drag_orig_y = ui->toolbar_y;
        return TRUE;
    }
    return FALSE;
}

static gboolean on_toolbar_drag_motion(GtkWidget *widget, GdkEventMotion *event, AppState *state) {
    (void)widget;
    WindowUi *ui = state->ui;
    if (!ui->toolbar_dragging) return FALSE;

    gint dx = (gint)(event->x_root - ui->drag_start_root_x);
    gint dy = (gint)(event->y_root - ui->drag_start_root_y);

    GtkRequisition nat;
    gtk_widget_get_preferred_size(ui->floating_toolbar, NULL, &nat);
    gint max_x = MAX(0, gtk_widget_get_allocated_width(ui->canvas_overlay) - nat.width);
    gint max_y = MAX(0, gtk_widget_get_allocated_height(ui->canvas_overlay) - nat.height);

    ui->toolbar_x = CLAMP(ui->drag_orig_x + dx, 0, max_x);
    ui->toolbar_y = CLAMP(ui->drag_orig_y + dy, 0, max_y);
    gtk_widget_queue_allocate(ui->canvas_overlay);
    return TRUE;
}

static gboolean on_toolbar_drag_release(GtkWidget *widget, GdkEventButton *event, AppState *state) {
    (void)widget;
    WindowUi *ui = state->ui;
    if (event->button == 1 && ui->toolbar_dragging) {
        ui->toolbar_dragging = FALSE;
        return TRUE;
    }
    return FALSE;
}

static void on_floating_close_clicked(GtkButton *btn, AppState *state) {
    (void)btn;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(state->ui->btn_toggle_tools), FALSE);
}

static void on_floating_crop_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating) return;
    window_set_tool(state, gtk_toggle_button_get_active(btn) ? TOOL_CROP : TOOL_VIEW);
}

static void on_floating_text_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating) return;
    window_set_tool(state, gtk_toggle_button_get_active(btn) ? TOOL_TEXT : TOOL_VIEW);
}

static void on_floating_draw_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating) return;
    window_set_tool(state, gtk_toggle_button_get_active(btn) ? TOOL_DRAW : TOOL_VIEW);
}

static void on_floating_layer_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating) return;
    window_set_tool(state, gtk_toggle_button_get_active(btn) ? TOOL_LAYER : TOOL_VIEW);
}

static void on_float_rotate_left(GtkWidget *w, gpointer user_data) {
    (void)w;
    window_rotate_image((AppState *)user_data, false);
}

static void on_float_rotate_right(GtkWidget *w, gpointer user_data) {
    (void)w;
    window_rotate_image((AppState *)user_data, true);
}

static void on_float_resize(GtkWidget *w, gpointer user_data) {
    (void)w;
    window_resize_image((AppState *)user_data);
}

static void on_float_color_adjust(GtkWidget *w, gpointer user_data) {
    (void)w;
    window_color_adjust((AppState *)user_data);
}

static void on_float_color_set(GtkColorButton *btn, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state->ui_updating) return;

    if (state->tool == TOOL_TEXT && state->active_layer >= 0) {
        if (!text_layer_is_empty(&state->layers[state->active_layer])) {
            app_state_checkpoint(state);
        }
        gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(btn), &state->layers[state->active_layer].color);
        text_bar_sync_ui(state);
        gtk_widget_queue_draw(state->ui->canvas);
        window_update_ui(state);
    } else {
        gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(btn), &state->draw_color);
        draw_bar_sync_ui(state);
    }
}

static GtkWidget *make_tool_btn(const char *icon_name, const char *tooltip, GCallback cb, AppState *state) {
    GtkWidget *btn = gtk_button_new_from_icon_name(icon_name, GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(btn, tooltip);
    gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
    if (cb) g_signal_connect(btn, "clicked", cb, state);
    return btn;
}

static GtkWidget *make_tool_toggle(const char *icon_name, const char *tooltip, GCallback cb, AppState *state) {
    GtkWidget *btn = gtk_toggle_button_new();
    gtk_button_set_image(GTK_BUTTON(btn), gtk_image_new_from_icon_name(icon_name, GTK_ICON_SIZE_BUTTON));
    gtk_widget_set_tooltip_text(btn, tooltip);
    gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
    if (cb) g_signal_connect(btn, "toggled", cb, state);
    return btn;
}

GtkWidget *floating_toolbar_create(AppState *state) {
    WindowUi *ui = state->ui;
    GtkWidget *panel = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_style_context_add_class(gtk_widget_get_style_context(panel), "floating-toolbar");

    gtk_widget_set_halign(panel, GTK_ALIGN_START);
    gtk_widget_set_valign(panel, GTK_ALIGN_START);
    ui->toolbar_x = 12;
    ui->toolbar_y = 12;

    GtkWidget *header_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    GtkWidget *drag_handle = gtk_event_box_new();
    GtkWidget *grip_label = gtk_label_new("⋮⋮");
    gtk_container_add(GTK_CONTAINER(drag_handle), grip_label);
    gtk_widget_set_tooltip_text(drag_handle, "Перетащить панель");

    gtk_widget_add_events(drag_handle, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK);
    g_signal_connect(drag_handle, "button-press-event", G_CALLBACK(on_toolbar_drag_press), state);
    g_signal_connect(drag_handle, "motion-notify-event", G_CALLBACK(on_toolbar_drag_motion), state);
    g_signal_connect(drag_handle, "button-release-event", G_CALLBACK(on_toolbar_drag_release), state);

    GtkWidget *btn_close = gtk_button_new_from_icon_name("window-close-symbolic", GTK_ICON_SIZE_MENU);
    gtk_button_set_relief(GTK_BUTTON(btn_close), GTK_RELIEF_NONE);
    gtk_widget_set_tooltip_text(btn_close, "Скрыть панель");
    g_signal_connect(btn_close, "clicked", G_CALLBACK(on_floating_close_clicked), state);

    gtk_box_pack_start(GTK_BOX(header_box), drag_handle, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(header_box), btn_close, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(panel), header_box, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(panel), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 2);

    ui->floating_tools_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);

    ui->float_crop_btn  = make_tool_toggle("image-crop-symbolic",   "Обрезать (C)",              G_CALLBACK(on_floating_crop_toggled),  state);
    ui->float_text_btn  = make_tool_toggle("insert-text-symbolic",  "Добавить текст (T)",        G_CALLBACK(on_floating_text_toggled),  state);
    ui->float_draw_btn  = make_tool_toggle("document-edit-symbolic","Рисование и аннотации (B)", G_CALLBACK(on_floating_draw_toggled),  state);
    ui->float_layer_btn = make_tool_toggle("insert-image-symbolic", "Слои-изображения (L)",      G_CALLBACK(on_floating_layer_toggled), state);

    gtk_box_pack_start(GTK_BOX(ui->floating_tools_box), make_tool_btn("object-rotate-left-symbolic",  "Повернуть влево ([)",  G_CALLBACK(on_float_rotate_left),  state), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ui->floating_tools_box), make_tool_btn("object-rotate-right-symbolic", "Повернуть вправо (])", G_CALLBACK(on_float_rotate_right), state), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ui->floating_tools_box), ui->float_crop_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ui->floating_tools_box), make_tool_btn("tinypix-resize-symbolic",      "Изменить размер (R)",  G_CALLBACK(on_float_resize),       state), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ui->floating_tools_box), make_tool_btn("preferences-color-symbolic",   "Цветокоррекция (A)",   G_CALLBACK(on_float_color_adjust), state), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ui->floating_tools_box), ui->float_layer_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ui->floating_tools_box), ui->float_text_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ui->floating_tools_box), ui->float_draw_btn, FALSE, FALSE, 0);

    ui->float_color_btn = gtk_color_button_new_with_rgba(&state->draw_color);
    gtk_color_chooser_set_use_alpha(GTK_COLOR_CHOOSER(ui->float_color_btn), TRUE);
    gtk_widget_set_tooltip_text(ui->float_color_btn, "Цвет рисования / текста");
    g_signal_connect(ui->float_color_btn, "color-set", G_CALLBACK(on_float_color_set), state);
    gtk_box_pack_start(GTK_BOX(ui->floating_tools_box), ui->float_color_btn, FALSE, FALSE, 2);

    gtk_box_pack_start(GTK_BOX(panel), ui->floating_tools_box, FALSE, FALSE, 0);

    return panel;
}
