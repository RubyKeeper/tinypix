#ifndef TINYPIX_DIALOGS_H
#define TINYPIX_DIALOGS_H

#include <gtk/gtk.h>
#include <stdbool.h>
#include "core/image_ops.h"

typedef enum {
    UNSAVED_CANCEL = 0,
    UNSAVED_DISCARD,
    UNSAVED_SAVE
} UnsavedChoice;

typedef void (*ColorPreviewCb)(const ColorAdjustParams *params, gpointer user_data);

bool          dialogs_show_resize(GtkWindow *parent, int orig_w, int orig_h, int *out_w, int *out_h);
bool          dialogs_show_new_image(GtkWindow *parent, int *out_w, int *out_h, GdkRGBA *out_bg);
bool          dialogs_show_canvas_size(GtkWindow *parent, int orig_w, int orig_h,
                                       int *out_w, int *out_h, int *out_off_x, int *out_off_y,
                                       GdkRGBA *out_bg);
bool          dialogs_show_color_adjust(GtkWindow *parent, ColorAdjustParams *params,
                                        ColorPreviewCb preview_cb, gpointer user_data);
UnsavedChoice dialogs_confirm_unsaved(GtkWindow *parent, const char *filepath);

#endif /* TINYPIX_DIALOGS_H */
