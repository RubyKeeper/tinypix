#ifndef TINYPIX_CROP_GEOM_H
#define TINYPIX_CROP_GEOM_H

/* Вычисляет прямоугольник обрезки от якорной точки (anchor_x, anchor_y)
 * с учётом направления (dir_x, dir_y ∈ {-1, 0, 1}), пропорций aspect (0 = свободно)
 * и границ изображения [0..img_w] × [0..img_h]. */
void crop_geom_apply_aspect(double anchor_x, double anchor_y,
                            int dir_x, int dir_y,
                            double raw_w, double raw_h,
                            double aspect, int img_w, int img_h,
                            double *out_x, double *out_y, double *out_w, double *out_h);

/* Перестраивает существующую рамку вокруг её центра под новые пропорции aspect (> 0),
 * оставаясь в пределах [0..img_w] × [0..img_h]. */
void crop_geom_refit_aspect(double *x, double *y, double *w, double *h,
                            double aspect, int img_w, int img_h);

#endif /* TINYPIX_CROP_GEOM_H */
