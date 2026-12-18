#ifndef TINYPIX_CANVAS_H
#define TINYPIX_CANVAS_H

#include <gtk/gtk.h>
#include "app_state.h"

GtkWidget *canvas_create(AppState *state);
void       canvas_fit_to_window(AppState *state);
void       canvas_reset_zoom(AppState *state, double zoom);
void       canvas_update_cursor(AppState *state, GdkCursorType cursor_type);
void       canvas_crop_apply_aspect(AppState *state);

#endif /* TINYPIX_CANVAS_H */
