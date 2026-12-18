#ifndef TINYPIX_IMAGE_IO_H
#define TINYPIX_IMAGE_IO_H

#include <cairo.h>
#include <glib.h>
#include <stdbool.h>

cairo_surface_t *image_io_load(const char *filepath, GError **error);

/* Формат сохранения по расширению файла: "png", "jpeg", "bmp", "webp"
 * или NULL, если в такой формат сохранять не умеем (GIF, без расширения...) */
const char      *image_io_save_format(const char *filepath);

/* Путь для сохранения в формате ext ("png", "jpg", "webp", "bmp").
 * Если у файла уже есть расширение, в которое мы умеем сохранять, путь не меняется;
 * иначе дописывается ".ext" (так «report.v2» станет «report.v2.png»).
 * *appended (может быть NULL) = true, если расширение дописано. Освободить через g_free. */
char            *image_io_path_with_extension(const char *filepath, const char *ext, bool *appended);

bool             image_io_save(cairo_surface_t *surface, const char *filepath, int quality, GError **error);
bool             image_io_surface_has_alpha(cairo_surface_t *surface);

#endif /* TINYPIX_IMAGE_IO_H */
