#include "session.h"
#include "store.h"

#include <dirent.h>
#include <openssl/crypto.h>
#include <stdio.h>
#include <string.h>

wa_prekey_store_t g_prekeys = {0};

void session_save_prekeys(void) {
    char path[576];
    store_path(WA_PREKEY_FILE, path, sizeof(path));
    store_write_atomic(path, &g_prekeys, sizeof(g_prekeys));
}

void session_load_or_init_prekeys(void) {
    char path[576];
    store_path(WA_PREKEY_FILE, path, sizeof(path));
    if (store_read_exact(path, &g_prekeys, sizeof(g_prekeys)) == 0) return;
    memset(&g_prekeys, 0, sizeof(g_prekeys));
    for (size_t i = 0; i < WA_PREKEY_COUNT; ++i) {
        g_prekeys.keys[i].id = (uint32_t)(i + 1);
        noise_x25519_keygen(&g_prekeys.keys[i].kp);
    }
    session_save_prekeys();
}

void session_clear(void) {
    const char *files[] = {WA_SESSION_FILE, WA_PREKEY_FILE, WA_ADV_ACC_FILE, "appstate_keys.bin"};
    char path[576];
    for (size_t i = 0; i < 4; ++i) {
        remove(files[i]);
        store_path(files[i], path, sizeof(path));
        remove(path);
    }
    store_path("", path, sizeof(path));
    DIR *d = opendir(path);
    if (d) {
        struct dirent *ent;
        char spath[640];
        while ((ent = readdir(d)) != NULL) {
            if (strncmp(ent->d_name, "sig_", 4) == 0 || strncmp(ent->d_name, "pp_", 3) == 0 ||
                strncmp(ent->d_name, "sk_", 3) == 0 || strncmp(ent->d_name, "media_", 6) == 0) {
                store_path(ent->d_name, spath, sizeof(spath));
                remove(spath);
            }
        }
        closedir(d);
    }
    OPENSSL_cleanse(&g_prekeys, sizeof(g_prekeys));
    store_clear();
}
