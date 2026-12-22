#include "core/image_io.h"
#include <gdk/gdk.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <webp/decode.h>
#include <webp/encode.h>
#include <stdint.h>
#include <string.h>

static bool has_ext(const char *path, const char *ext) {
    const char *dot = strrchr(path, '.');
    return dot && g_ascii_strcasecmp(dot, ext) == 0;
}

static cairo_surface_t *load_webp_fallback(const char *filepath, GError **error) {
    gchar *data = NULL;
    gsize len = 0;
    if (!g_file_get_contents(filepath, &data, &len, error)) {
        return NULL;
    }

    int w = 0, h = 0;
    uint8_t *rgba = WebPDecodeRGBA((const uint8_t *)data, len, &w, &h);
    g_free(data);

    if (!rgba || w <= 0 || h <= 0) {
        if (rgba) WebPFree(rgba);
        g_set_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_CORRUPT_IMAGE,
                    "Не удалось декодировать WebP-изображение");
        return NULL;
    }

    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(surface);
        WebPFree(rgba);
        g_set_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY,
                    "Недостаточно памяти для загрузки изображения");
        return NULL;
    }
    cairo_surface_flush(surface);
    uint8_t *dst_data = cairo_image_surface_get_data(surface);
    int dst_stride = cairo_image_surface_get_stride(surface);

    for (int y = 0; y < h; y++) {
        uint32_t *dst_row = (uint32_t *)(dst_data + (size_t)y * (size_t)dst_stride);
        const uint8_t *src_row = rgba + (size_t)y * (size_t)w * 4;
        for (int x = 0; x < w; x++) {
            uint8_t r = src_row[x * 4 + 0];
            uint8_t g = src_row[x * 4 + 1];
            uint8_t b = src_row[x * 4 + 2];
            uint8_t a = src_row[x * 4 + 3];
            uint32_t pr = (uint32_t)((r * a + 127) / 255);
            uint32_t pg = (uint32_t)((g * a + 127) / 255);
            uint32_t pb = (uint32_t)((b * a + 127) / 255);
            dst_row[x] = ((uint32_t)a << 24) | (pr << 16) | (pg << 8) | pb;
        }
    }

    cairo_surface_mark_dirty(surface);
    WebPFree(rgba);
    return surface;
}

cairo_surface_t *image_io_load(const char *filepath, GError **error) {
    if (!filepath || !*filepath) {
        g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
                    "Не указан путь к файлу");
        return NULL;
    }

    GError *pix_err = NULL;
    GdkPixbuf *pixbuf = gdk_pixbuf_new_from_file(filepath, &pix_err);
    if (!pixbuf) {
        if (has_ext(filepath, ".webp")) {
            g_clear_error(&pix_err);
            return load_webp_fallback(filepath, error);
        }
        g_propagate_error(error, pix_err);
        return NULL;
    }

    /* Фото с телефонов хранят поворот в EXIF Orientation — применяем его к пикселям */
    GdkPixbuf *oriented = gdk_pixbuf_apply_embedded_orientation(pixbuf);
    g_object_unref(pixbuf);
    if (!oriented) {
        g_set_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY,
                    "Недостаточно памяти для загрузки изображения");
        return NULL;
    }
    pixbuf = oriented;

    int w = gdk_pixbuf_get_width(pixbuf);
    int h = gdk_pixbuf_get_height(pixbuf);

    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(surface);
        g_object_unref(pixbuf);
        g_set_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY,
                    "Недостаточно памяти для загрузки изображения");
        return NULL;
    }
    cairo_t *cr = cairo_create(surface);
    gdk_cairo_set_source_pixbuf(cr, pixbuf, 0, 0);
    cairo_paint(cr);

    cairo_destroy(cr);
    g_object_unref(pixbuf);
    return surface;
}

const char *image_io_save_format(const char *filepath) {
    if (!filepath) return NULL;
    if (has_ext(filepath, ".png")) return "png";
    if (has_ext(filepath, ".jpg") || has_ext(filepath, ".jpeg")) return "jpeg";
    if (has_ext(filepath, ".bmp")) return "bmp";
    if (has_ext(filepath, ".webp")) return "webp";
    return NULL;
}

char *image_io_path_with_extension(const char *filepath, const char *ext, bool *appended) {
    if (appended) *appended = false;
    if (!filepath) return NULL;
    if (image_io_save_format(filepath) || !ext || !*ext) {
        return g_strdup(filepath);
    }
    if (appended) *appended = true;
    return g_strdup_printf("%s.%s", filepath, ext);
}

static bool save_webp(cairo_surface_t *surface, const char *filepath, int quality, GError **error) {
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
        g_set_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_FAILED,
                    "Некорректное изображение для сохранения");
        return false;
    }
    cairo_surface_flush(surface);
    int w = cairo_image_surface_get_width(surface);
    int h = cairo_image_surface_get_height(surface);
    int stride = cairo_image_surface_get_stride(surface);
    const uint8_t *src_data = cairo_image_surface_get_data(surface);
    if (!src_data || w <= 0 || h <= 0) {
        g_set_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_FAILED,
                    "Некорректное изображение для сохранения");
        return false;
    }
    if (w > 16383 || h > 16383) {
        g_set_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_FAILED,
                    "Формат WebP поддерживает изображения размером до 16383 × 16383 px");
        return false;
    }

    uint8_t *rgba = g_try_malloc((gsize)w * (gsize)h * 4);
    if (!rgba) {
        g_set_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY,
                    "Недостаточно памяти для сохранения в WebP");
        return false;
    }
    for (int y = 0; y < h; y++) {
        const uint32_t *src_row = (const uint32_t *)(src_data + (size_t)y * (size_t)stride);
        uint8_t *dst_row = rgba + (size_t)y * (size_t)w * 4;
        for (int x = 0; x < w; x++) {
            uint32_t p = src_row[x];
            uint8_t a = (uint8_t)((p >> 24) & 0xff);
            uint8_t r = (uint8_t)((p >> 16) & 0xff);
            uint8_t g = (uint8_t)((p >> 8) & 0xff);
            uint8_t b = (uint8_t)(p & 0xff);
            if (a > 0 && a < 255) {
                r = (uint8_t)MIN(255, (r * 255 + a / 2) / a);
                g = (uint8_t)MIN(255, (g * 255 + a / 2) / a);
                b = (uint8_t)MIN(255, (b * 255 + a / 2) / a);
            }
            dst_row[x * 4 + 0] = r;
            dst_row[x * 4 + 1] = g;
            dst_row[x * 4 + 2] = b;
            dst_row[x * 4 + 3] = a;
        }
    }

    uint8_t *out_data = NULL;
    int q = CLAMP(quality, 1, 100);
    size_t out_size = (q == 100)
        ? WebPEncodeLosslessRGBA(rgba, w, h, w * 4, &out_data)
        : WebPEncodeRGBA(rgba, w, h, w * 4, (float)q, &out_data);
    g_free(rgba);

    if (out_size == 0 || !out_data) {
        if (out_data) WebPFree(out_data);
        g_set_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_FAILED,
                    "Не удалось закодировать изображение в WebP");
        return false;
    }

    gboolean ok = g_file_set_contents(filepath, (const gchar *)out_data, (gssize)out_size, error);
    WebPFree(out_data);
    return ok == TRUE;
}

bool image_io_save(cairo_surface_t *surface, const char *filepath, int quality, GError **error) {
    if (!surface || !filepath) {
        return false;
    }
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
        g_set_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_FAILED,
                    "Некорректное изображение для сохранения");
        return false;
    }

    const char *format = image_io_save_format(filepath);
    if (!format) {
        char *base = g_path_get_basename(filepath);
        g_set_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_UNKNOWN_TYPE,
                    "Нельзя сохранить «%s»: поддерживаются PNG, JPEG, WebP и BMP", base);
        g_free(base);
        return false;
    }

    if (strcmp(format, "webp") == 0) {
        return save_webp(surface, filepath, quality, error);
    }

    int w = cairo_image_surface_get_width(surface);
    int h = cairo_image_surface_get_height(surface);
    if (w <= 0 || h <= 0) {
        g_set_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_FAILED,
                    "Некорректное изображение для сохранения");
        return false;
    }
    bool is_jpeg = (strcmp(format, "jpeg") == 0);

    cairo_surface_t *export_surf = surface;
    if (is_jpeg) {
        /* JPEG не поддерживает прозрачность — подкладываем белый фон */
        export_surf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
        if (cairo_surface_status(export_surf) != CAIRO_STATUS_SUCCESS) {
            cairo_surface_destroy(export_surf);
            g_set_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY,
                        "Недостаточно памяти для сохранения изображения");
            return false;
        }
        cairo_t *cr = cairo_create(export_surf);
        cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
        cairo_paint(cr);
        cairo_set_source_surface(cr, surface, 0, 0);
        cairo_paint(cr);
        cairo_destroy(cr);
    }

    GdkPixbuf *pixbuf = gdk_pixbuf_get_from_surface(export_surf, 0, 0, w, h);
    if (export_surf != surface) {
        cairo_surface_destroy(export_surf);
    }

    if (!pixbuf) {
        g_set_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY,
                    "Недостаточно памяти для сохранения изображения");
        return false;
    }

    gchar *buf = NULL;
    gsize buf_size = 0;
    gboolean ok = FALSE;
    if (is_jpeg) {
        char qbuf[16];
        g_snprintf(qbuf, sizeof(qbuf), "%d", CLAMP(quality, 1, 100));
        ok = gdk_pixbuf_save_to_buffer(pixbuf, &buf, &buf_size, "jpeg", error, "quality", qbuf, NULL);
    } else {
        ok = gdk_pixbuf_save_to_buffer(pixbuf, &buf, &buf_size, format, error, NULL);
    }

    g_object_unref(pixbuf);
    if (!ok) {
        g_free(buf);
        return false;
    }

    /* Атомарная запись через временный файл, чтобы сбой диска не испортил исходник */
    ok = g_file_set_contents(filepath, buf, (gssize)buf_size, error);
    g_free(buf);
    return ok == TRUE;
}

bool image_io_surface_has_alpha(cairo_surface_t *surface) {
    if (!surface || cairo_surface_get_type(surface) != CAIRO_SURFACE_TYPE_IMAGE) return false;
    if (cairo_image_surface_get_format(surface) != CAIRO_FORMAT_ARGB32) return false;
    cairo_surface_flush(surface);
    int w = cairo_image_surface_get_width(surface);
    int h = cairo_image_surface_get_height(surface);
    int stride = cairo_image_surface_get_stride(surface);
    const uint8_t *data = cairo_image_surface_get_data(surface);
    if (!data || w <= 0 || h <= 0) return false;

    for (int y = 0; y < h; y++) {
        const uint32_t *row = (const uint32_t *)(data + (size_t)y * (size_t)stride);
        for (int x = 0; x < w; x++) {
            if (((row[x] >> 24) & 0xff) < 255) {
                return true;
            }
        }
    }
    return false;
}
