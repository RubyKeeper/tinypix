#ifndef TINYPIX_RECENT_H
#define TINYPIX_RECENT_H

#include <glib.h>

#define RECENT_MAX_ITEMS 10

/* Загружает список недавно открытых/сохранённых файлов (только существующие).
 * Возвращает GPtrArray из char* (g_free в element_free_func). */
GPtrArray *recent_files_load(void);

/* Добавляет путь в начало списка недавних и сохраняет на диск. */
void       recent_files_add(const char *filepath);

/* Очищает список недавних файлов. */
void       recent_files_clear(void);

#endif /* TINYPIX_RECENT_H */
