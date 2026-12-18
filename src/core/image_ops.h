#ifndef TINYPIX_IMAGE_OPS_H
#define TINYPIX_IMAGE_OPS_H

#include <cairo.h>
#include <gdk/gdk.h>
#include <stdbool.h>

typedef enum {
    DRAW_PEN = 0,
    DRAW_HIGHLIGHTER,
    DRAW_LINE,
    DRAW_ARROW,
    DRAW_RECT,
    DRAW_ELLIPSE,
    DRAW_PIXELATE,
    DRAW_BLUR
} DrawToolKind;

typedef struct {
    double brightness; /* -1.0 .. 1.0 */
    double contrast;   /* -1.0 .. 1.0 */
    double saturation; /* -1.0 .. 1.0 */
    bool   grayscale;
    bool   invert;
} ColorAdjustParams;

cairo_surface_t *image_ops_create_solid(int width, int height, GdkRGBA bg);
cairo_surface_t *image_ops_clone(cairo_surface_t *src);
cairo_surface_t *image_ops_resize(cairo_surface_t *src, int new_width, int new_height);
cairo_surface_t *image_ops_canvas_size(cairo_surface_t *src, int new_width, int new_height,
                                       int offset_x, int offset_y, GdkRGBA bg);
cairo_surface_t *image_ops_crop(cairo_surface_t *src, int x, int y, int width, int height);
cairo_surface_t *image_ops_rotate_90(cairo_surface_t *src, bool clockwise);
cairo_surface_t *image_ops_flip(cairo_surface_t *src, bool horizontal);
cairo_surface_t *image_ops_color_adjust(cairo_surface_t *src, const ColorAdjustParams *params);
cairo_surface_t *image_ops_pixelate_rect(cairo_surface_t *src, int rx, int ry, int rw, int rh, int block_size);
cairo_surface_t *image_ops_blur_rect(cairo_surface_t *src, int rx, int ry, int rw, int rh, int radius);

void image_ops_render_shape(cairo_t *cr, DrawToolKind kind,
                            double x1, double y1, double x2, double y2,
                            GdkRGBA color, double line_width, bool fill);

#endif /* TINYPIX_IMAGE_OPS_H */
