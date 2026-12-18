#ifndef TINYPIX_WINDOW_H
#define TINYPIX_WINDOW_H

#include <gtk/gtk.h>
#include "app_state.h"

GtkWidget *window_create(GtkApplication *app, AppState *state);
GtkWidget *window_get_widget(const AppState *state);
void       window_open_file(AppState *state, const char *filepath);
/* Как window_open_file, но сначала спрашивает про несохранённые изменения.
 * Возвращает false, если пользователь отменил открытие. */
bool       window_request_open(AppState *state, const char *filepath);
void       window_update_ui(AppState *state);
void       window_sync_text_ui(AppState *state);

#endif /* TINYPIX_WINDOW_H */
