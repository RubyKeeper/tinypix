#include "core/recent.h"
#include <stdbool.h>
#include <string.h>

static char *get_recent_path(bool create_dir) {
    char *dir = g_build_filename(g_get_user_config_dir(), "tinypix", NULL);
    if (create_dir) {
        g_mkdir_with_parents(dir, 0755);
    }
    char *path = g_build_filename(dir, "recent.ini", NULL);
    g_free(dir);
    return path;
}

static void save_list(GPtrArray *arr) {
    char *path = get_recent_path(true);
    GKeyFile *kf = g_key_file_new();

    if (arr->len > 0) {
        g_key_file_set_string_list(
            kf, "Recent", "files",
            (const gchar *const *)arr->pdata, arr->len
        );
    }

    gsize len = 0;
    gchar *data = g_key_file_to_data(kf, &len, NULL);
    if (data) {
        g_file_set_contents(path, data, (gssize)len, NULL);
        g_free(data);
    }

    g_key_file_free(kf);
    g_free(path);
}

GPtrArray *recent_files_load(void) {
    GPtrArray *arr = g_ptr_array_new_with_free_func(g_free);
    char *path = get_recent_path(false);

    GKeyFile *kf = g_key_file_new();
    if (g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, NULL)) {
        gsize count = 0;
        gchar **list = g_key_file_get_string_list(kf, "Recent", "files", &count, NULL);
        if (list) {
            for (gsize i = 0; i < count && arr->len < RECENT_MAX_ITEMS; i++) {
                if (list[i] && *list[i] && g_file_test(list[i], G_FILE_TEST_IS_REGULAR)) {
                    g_ptr_array_add(arr, g_strdup(list[i]));
                }
            }
            g_strfreev(list);
        }
    }

    g_key_file_free(kf);
    g_free(path);
    return arr;
}

void recent_files_add(const char *filepath) {
    if (!filepath || !*filepath) return;
    char *abs_path = g_canonicalize_filename(filepath, NULL);
    GPtrArray *arr = recent_files_load();

    for (guint i = 0; i < arr->len; i++) {
        if (strcmp((const char *)g_ptr_array_index(arr, i), abs_path) == 0) {
            g_ptr_array_remove_index(arr, i);
            break;
        }
    }

    g_ptr_array_insert(arr, 0, abs_path);
    while (arr->len > RECENT_MAX_ITEMS) {
        g_ptr_array_remove_index(arr, arr->len - 1);
    }

    save_list(arr);
    g_ptr_array_unref(arr);
}

void recent_files_clear(void) {
    GPtrArray *empty = g_ptr_array_new_with_free_func(g_free);
    save_list(empty);
    g_ptr_array_unref(empty);
}
