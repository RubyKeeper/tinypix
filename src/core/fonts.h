#ifndef TINYPIX_FONTS_H
#define TINYPIX_FONTS_H

#include <stdbool.h>

/* Подключает папку fonts/ рядом с бинарником (вызывать при старте до создания окна) */
void  fonts_load_portable(void);

/* Подключает произвольную папку на лету и обновляет кеш Pango */
bool  fonts_add_dir(const char *dir_path);

/* Возвращает путь к папке fonts/ рядом с бинарником (освободить через g_free) */
char *fonts_get_portable_dir(void);

#endif /* TINYPIX_FONTS_H */
