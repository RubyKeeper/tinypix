#include "ui/window_internal.h"
#include "ui/window.h"
#include "ui/dialogs.h"
#include "core/image_io.h"
#include "core/recent.h"
#include <string.h>

typedef struct {
    GtkFileChooser *chooser;
    GtkWidget      *lbl_q;
    GtkWidget      *scale_q;
} SaveFormatCtx;

static bool confirm_overwrite(GtkWindow *parent, const char *path) {
    char *base = g_path_get_basename(path);
    GtkWidget *dlg = gtk_message_dialog_new(
        parent,
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        GTK_MESSAGE_QUESTION,
        GTK_BUTTONS_NONE,
        "Файл «%s» уже существует. Заменить его?",
        base
    );
    g_free(base);

    gtk_dialog_add_button(GTK_DIALOG(dlg), "_Отмена", GTK_RESPONSE_CANCEL);
    gtk_dialog_add_button(GTK_DIALOG(dlg), "_Заменить", GTK_RESPONSE_ACCEPT);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_CANCEL);
    GtkWidget *btn = gtk_dialog_get_widget_for_response(GTK_DIALOG(dlg), GTK_RESPONSE_ACCEPT);
    gtk_style_context_add_class(gtk_widget_get_style_context(btn), "destructive-action");

    bool ok = (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT);
    gtk_widget_destroy(dlg);
    return ok;
}

/* id для комбобокса формата: "png" / "jpg" / "webp" / "bmp" (по умолчанию PNG) */
static const char *detect_format_id(const char *path) {
    const char *fmt = image_io_save_format(path);
    if (!fmt) return "png";
    return strcmp(fmt, "jpeg") == 0 ? "jpg" : fmt;
}

static bool has_known_image_ext(const char *name) {
    if (image_io_save_format(name) != NULL) return true;
    const char *dot = strrchr(name, '.');
    return dot && dot != name && g_ascii_strcasecmp(dot, ".gif") == 0;
}

static char *replace_extension(const char *name, const char *new_ext) {
    if (!name || !*name) {
        return g_strdup_printf("untitled.%s", new_ext);
    }

    const char *dot = strrchr(name, '.');
    if (dot && dot != name && has_known_image_ext(name)) {
        size_t base_len = (size_t)(dot - name);
        return g_strdup_printf("%.*s.%s", (int)base_len, name, new_ext);
    }
    return g_strdup_printf("%s.%s", name, new_ext);
}

static void on_save_format_changed(GtkComboBox *combo, gpointer user_data) {
    SaveFormatCtx *ctx = (SaveFormatCtx *)user_data;
    const char *ext = gtk_combo_box_get_active_id(combo);
    if (!ext) return;

    bool has_quality = (strcmp(ext, "jpg") == 0 || strcmp(ext, "webp") == 0);
    gtk_widget_set_sensitive(ctx->lbl_q, has_quality);
    gtk_widget_set_sensitive(ctx->scale_q, has_quality);

    gchar *cur_name = gtk_file_chooser_get_current_name(ctx->chooser);
    char *new_name = replace_extension(cur_name, ext);
    gtk_file_chooser_set_current_name(ctx->chooser, new_name);

    g_free(cur_name);
    g_free(new_name);
}

bool save_dialog_run_as(AppState *state) {
    if (!state->image) return false;

    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        "Сохранить изображение",
        GTK_WINDOW(state->ui->window),
        GTK_FILE_CHOOSER_ACTION_SAVE,
        "_Отмена", GTK_RESPONSE_CANCEL,
        "_Сохранить", GTK_RESPONSE_ACCEPT,
        NULL
    );
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dlg), TRUE);

    GtkWidget *extra_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);

    GtkWidget *lbl_fmt = gtk_label_new("Формат:");
    GtkWidget *combo_fmt = gtk_combo_box_text_new();
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo_fmt), "png",  "PNG (*.png)");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo_fmt), "jpg",  "JPEG (*.jpg)");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo_fmt), "webp", "WebP (*.webp)");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo_fmt), "bmp",  "BMP (*.bmp)");

    GtkWidget *lbl_q = gtk_label_new("Качество:");
    GtkWidget *scale_q = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 10, 100, 1);
    gtk_range_set_value(GTK_RANGE(scale_q), (double)state->save_quality);
    gtk_scale_set_digits(GTK_SCALE(scale_q), 0);
    gtk_scale_set_value_pos(GTK_SCALE(scale_q), GTK_POS_RIGHT);
    gtk_widget_set_size_request(scale_q, 160, -1);
    gtk_widget_set_tooltip_text(scale_q, "Для JPEG и WebP (100 в WebP — без потерь)");

    gtk_box_pack_start(GTK_BOX(extra_box), lbl_fmt, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(extra_box), combo_fmt, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(extra_box), lbl_q, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(extra_box), scale_q, TRUE, TRUE, 0);
    gtk_widget_show_all(extra_box);
    gtk_file_chooser_set_extra_widget(GTK_FILE_CHOOSER(dlg), extra_box);

    const char *init_fmt = detect_format_id(state->filepath);
    if (state->filepath && image_io_save_format(state->filepath)) {
        gtk_file_chooser_set_filename(GTK_FILE_CHOOSER(dlg), state->filepath);
    } else if (state->filepath) {
        char *dir = g_path_get_dirname(state->filepath);
        char *base = g_path_get_basename(state->filepath);
        char *name = replace_extension(base, init_fmt);
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dlg), dir);
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dlg), name);
        g_free(dir);
        g_free(base);
        g_free(name);
    } else {
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dlg), "untitled.png");
    }

    gtk_combo_box_set_active_id(GTK_COMBO_BOX(combo_fmt), init_fmt);
    bool has_quality = (strcmp(init_fmt, "jpg") == 0 || strcmp(init_fmt, "webp") == 0);
    gtk_widget_set_sensitive(lbl_q, has_quality);
    gtk_widget_set_sensitive(scale_q, has_quality);

    SaveFormatCtx fmt_ctx = {
        .chooser = GTK_FILE_CHOOSER(dlg),
        .lbl_q = lbl_q,
        .scale_q = scale_q
    };
    g_signal_connect(combo_fmt, "changed", G_CALLBACK(on_save_format_changed), &fmt_ctx);

    bool saved = false;
    while (!saved && gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        char *raw_path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (!raw_path) {
            window_show_error_for(GTK_WINDOW(dlg), "Можно сохранять только в локальную папку");
            continue;
        }
        const char *ext = gtk_combo_box_get_active_id(GTK_COMBO_BOX(combo_fmt));

        bool appended = false;
        char *final_path = image_io_path_with_extension(raw_path, ext, &appended);
        g_free(raw_path);

        if (!image_io_save_format(final_path)) {
            char *base = g_path_get_basename(final_path);
            char *msg = g_strdup_printf(
                "Не получится сохранить «%s»: поддерживаются PNG, JPEG, WebP и BMP.\n"
                "Исправьте расширение или выберите формат в списке.", base);
            window_show_error_for(GTK_WINDOW(dlg), msg);
            g_free(msg);
            g_free(base);
            g_free(final_path);
            continue;
        }

        /* Диалог сам спрашивает про перезапись только для имени, которое ввёл пользователь */
        if (appended && g_file_test(final_path, G_FILE_TEST_EXISTS) &&
            !confirm_overwrite(GTK_WINDOW(dlg), final_path)) {
            g_free(final_path);
            continue;
        }

        state->save_quality = (int)gtk_range_get_value(GTK_RANGE(scale_q));

        GError *err = NULL;
        cairo_surface_t *flat = app_state_flatten(state);
        if (flat && image_io_save(flat, final_path, state->save_quality, &err)) {
            g_free(state->filepath);
            state->filepath = g_strdup(final_path);
            app_state_mark_clean(state);
            recent_files_add(final_path);
            window_update_ui(state);
            saved = true;
        } else {
            window_show_error_for(GTK_WINDOW(dlg), err ? err->message : "Ошибка сохранения");
            g_clear_error(&err);
        }
        if (flat) cairo_surface_destroy(flat);
        g_free(final_path);
    }

    gtk_widget_destroy(dlg);
    return saved;
}

bool save_dialog_save_current(AppState *state) {
    if (!state->image) return false;
    if (!state->filepath || !image_io_save_format(state->filepath)) {
        return save_dialog_run_as(state);
    }

    GError *err = NULL;
    cairo_surface_t *flat = app_state_flatten(state);
    bool ok = flat && image_io_save(flat, state->filepath, state->save_quality, &err);
    if (flat) cairo_surface_destroy(flat);

    if (ok) {
        app_state_mark_clean(state);
        recent_files_add(state->filepath);
        window_update_ui(state);
        return true;
    }

    window_show_error(state, err ? err->message : "Ошибка сохранения");
    g_clear_error(&err);
    return false;
}

bool save_dialog_confirm_unsaved(AppState *state) {
    if (!state->image || !state->modified) {
        return true;
    }

    UnsavedChoice choice = dialogs_confirm_unsaved(
        GTK_WINDOW(state->ui->window),
        state->filepath
    );

    if (choice == UNSAVED_DISCARD) return true;
    if (choice == UNSAVED_SAVE)    return save_dialog_save_current(state);
    return false;
}
