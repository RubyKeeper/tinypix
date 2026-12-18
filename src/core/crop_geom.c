#include "core/crop_geom.h"
#include <glib.h>
#include <math.h>

void crop_geom_apply_aspect(double anchor_x, double anchor_y,
                            int dir_x, int dir_y,
                            double raw_w, double raw_h,
                            double aspect, int img_w, int img_h,
                            double *out_x, double *out_y, double *out_w, double *out_h) {
    if (img_w <= 0 || img_h <= 0) {
        if (out_x) *out_x = 0.0;
        if (out_y) *out_y = 0.0;
        if (out_w) *out_w = 0.0;
        if (out_h) *out_h = 0.0;
        return;
    }

    double w = fmax(1.0, raw_w);
    double h = fmax(1.0, raw_h);

    if (aspect > 0.0) {
        if (dir_x != 0 && dir_y == 0) {
            h = w / aspect;
        } else if (dir_y != 0 && dir_x == 0) {
            w = h * aspect;
        } else {
            if (w / h > aspect) h = w / aspect;
            else w = h * aspect;
        }
    }

    double max_w = (dir_x < 0) ? anchor_x : (dir_x > 0 ? (double)img_w - anchor_x : (double)img_w);
    double max_h = (dir_y < 0) ? anchor_y : (dir_y > 0 ? (double)img_h - anchor_y : (double)img_h);
    max_w = fmax(0.0, max_w);
    max_h = fmax(0.0, max_h);

    if (aspect > 0.0) {
        if (w > max_w) {
            w = max_w;
            h = w / aspect;
        }
        if (h > max_h) {
            h = max_h;
            w = h * aspect;
        }
    } else {
        w = fmin(w, max_w);
        h = fmin(h, max_h);
    }

    double rx = (dir_x < 0) ? (anchor_x - w) : anchor_x;
    double ry = (dir_y < 0) ? (anchor_y - h) : anchor_y;

    /* Центрированный по одной оси ресайз (для N/S/E/W при фиксированном aspect) */
    if (dir_x == 0 && aspect > 0.0) {
        rx = CLAMP(anchor_x - w / 2.0, 0.0, fmax(0.0, (double)img_w - w));
    }
    if (dir_y == 0 && aspect > 0.0) {
        ry = CLAMP(anchor_y - h / 2.0, 0.0, fmax(0.0, (double)img_h - h));
    }

    if (out_x) *out_x = CLAMP(rx, 0.0, (double)img_w);
    if (out_y) *out_y = CLAMP(ry, 0.0, (double)img_h);
    if (out_w) *out_w = fmax(0.0, w);
    if (out_h) *out_h = fmax(0.0, h);
}

void crop_geom_refit_aspect(double *x, double *y, double *w, double *h,
                            double aspect, int img_w, int img_h) {
    if (!x || !y || !w || !h || aspect <= 0.0 || img_w <= 0 || img_h <= 0) {
        return;
    }

    double cx = *x + *w / 2.0;
    double cy = *y + *h / 2.0;
    double nw = fmax(2.0, *w);
    double nh = fmax(2.0, *h);

    if (nw / nh > aspect) {
        nw = nh * aspect;
    } else {
        nh = nw / aspect;
    }
    if (nw > (double)img_w) {
        nw = (double)img_w;
        nh = nw / aspect;
    }
    if (nh > (double)img_h) {
        nh = (double)img_h;
        nw = nh * aspect;
    }

    *w = fmax(1.0, nw);
    *h = fmax(1.0, nh);
    *x = CLAMP(cx - *w / 2.0, 0.0, fmax(0.0, (double)img_w - *w));
    *y = CLAMP(cy - *h / 2.0, 0.0, fmax(0.0, (double)img_h - *h));
}
