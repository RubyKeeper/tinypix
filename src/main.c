#include "app_state.h"
#include "core/fonts.h"
#include "ui/window.h"

static void on_startup(GtkApplication *app, gpointer user_data) {
    (void)app;
    (void)user_data;
    /* Иконка вшита в ресурсы (data/icons/scalable/apps) — её видно в панели задач и Alt+Tab */
    gtk_window_set_default_icon_name("org.tinypix.editor");
}

static void on_activate(GtkApplication *app, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (!window_get_widget(state)) {
        window_create(app, state);
    }
    gtk_window_present(GTK_WINDOW(window_get_widget(state)));
}

static void on_open(GtkApplication *app, GFile **files, gint n_files, const gchar *hint, gpointer user_data) {
    (void)hint;
    AppState *state = (AppState *)user_data;
    if (!window_get_widget(state)) {
        window_create(app, state);
    }
    /* Сначала поднимаем окно: если TinyPix уже открыт с несохранёнными правками,
     * диалог «Сохранить изменения?» должен появиться поверх него */
    gtk_window_present(GTK_WINDOW(window_get_widget(state)));
    if (n_files > 0) {
        char *path = g_file_get_path(files[0]);
        if (path) {
            window_request_open(state, path);
            g_free(path);
        }
    }
}

int main(int argc, char **argv) {
    fonts_load_portable();

    AppState *state = app_state_new();
    if (!state) return 1;
    GtkApplication *app = gtk_application_new("org.tinypix.editor", G_APPLICATION_HANDLES_OPEN);

    g_signal_connect(app, "startup", G_CALLBACK(on_startup), state);
    g_signal_connect(app, "activate", G_CALLBACK(on_activate), state);
    g_signal_connect(app, "open", G_CALLBACK(on_open), state);

    int status = g_application_run(G_APPLICATION(app), argc, argv);

    g_object_unref(app);
    app_state_free(state);
    return status;
}
