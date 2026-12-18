#define _POSIX_C_SOURCE 200809L
#include "core/fonts.h"
#include <glib.h>
#include <fontconfig/fontconfig.h>
#include <pango/pangocairo.h>
#include <pango/pangofc-fontmap.h>
#include <unistd.h>
#include <limits.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

char *fonts_get_portable_dir(void) {
    char exe_path[PATH_MAX];
    ssize_t len = readlink("/proc/self/exe", exe_path, sizeof(exe_path) - 1);
    if (len <= 0) {
        return NULL;
    }
    exe_path[len] = '\0';

    char *exe_dir = g_path_get_dirname(exe_path);
    char *fonts_dir = g_build_filename(exe_dir, "fonts", NULL);
    g_free(exe_dir);
    return fonts_dir;
}

void fonts_load_portable(void) {
    char *fonts_dir = fonts_get_portable_dir();
    if (!fonts_dir) return;

    if (g_file_test(fonts_dir, G_FILE_TEST_IS_DIR)) {
        FcConfigAppFontAddDir(NULL, (const FcChar8 *)fonts_dir);
    }
    g_free(fonts_dir);
}

bool fonts_add_dir(const char *dir_path) {
    if (!dir_path || !g_file_test(dir_path, G_FILE_TEST_IS_DIR)) {
        return false;
    }

    if (!FcConfigAppFontAddDir(NULL, (const FcChar8 *)dir_path)) {
        return false;
    }

    PangoFontMap *font_map = pango_cairo_font_map_get_default();
    if (PANGO_IS_FC_FONT_MAP(font_map)) {
        pango_fc_font_map_config_changed(PANGO_FC_FONT_MAP(font_map));
    }

    return true;
}
