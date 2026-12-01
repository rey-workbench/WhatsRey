#include "store/store.h"
#include "config/app.h"

#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

static char data_dir[512];

static void make_private_dir(const char *path) {
#ifdef _WIN32
    /* LocalAppData inherits the per-user profile ACL. */
    _mkdir(path);
#else
    mkdir(path, 0700);
#endif
}

static void init_data_dir(void) {
    if (data_dir[0]) return;
    char base[448];
    const char *xdg = getenv("XDG_DATA_HOME");
    if (xdg && *xdg) {
        snprintf(base, sizeof(base), "%s", xdg);
        make_private_dir(base);
    } else {
#ifdef _WIN32
        const char *local = getenv("LOCALAPPDATA");
        snprintf(base, sizeof(base), "%s", local && *local ? local : ".");
#else
        const char *home = getenv("HOME");
        if (home && *home) {
            snprintf(base, sizeof(base), "%s/.local", home);
            make_private_dir(base);
            snprintf(base, sizeof(base), "%s/.local/share", home);
            make_private_dir(base);
        } else snprintf(base, sizeof(base), ".");
#endif
    }
    snprintf(data_dir, sizeof(data_dir), "%s/%s", base, APP_DATA_SUBDIR);
    make_private_dir(data_dir);
}

void store_path(const char *name, char *out, size_t cap) {
    init_data_dir();
    snprintf(out, cap, "%s/%s", data_dir, name);
}
