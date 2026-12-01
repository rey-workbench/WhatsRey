#include "store/session.h"
#include "store/store.h"

#include <dirent.h>
#include <openssl/crypto.h>
#include <stdio.h>
#include <string.h>

wa_prekey_store_t g_prekeys = {0};

void session_save_prekeys(void) {
    kv_put("prekeys", &g_prekeys, sizeof(g_prekeys));
}

void session_load_or_init_prekeys(void) {
    if (kv_get("prekeys", &g_prekeys, sizeof(g_prekeys), NULL) == 0) return;
    memset(&g_prekeys, 0, sizeof(g_prekeys));
    for (size_t i = 0; i < WA_PREKEY_COUNT; ++i) {
        g_prekeys.keys[i].id = (uint32_t)(i + 1);
        noise_x25519_keygen(&g_prekeys.keys[i].kp);
    }
    session_save_prekeys();
}

void session_clear(void) {
    const char *keys[] = {"session", "prekeys", "adv_acc", "appstate_keys", "store", "book", "lid_map"};
    for (size_t i = 0; i < 7; ++i) kv_del(keys[i]);
    kv_del_prefix("sig_");
    kv_del_prefix("sk_");
    char path[576]; store_path("", path, sizeof(path));
    DIR *d = opendir(path);
    if (d) {
        struct dirent *ent; char spath[640];
        while ((ent = readdir(d)) != NULL) {
            if (strncmp(ent->d_name, "pp_", 3) == 0 || strncmp(ent->d_name, "media_", 6) == 0) {
                store_path(ent->d_name, spath, sizeof(spath)); remove(spath);
            }
        }
        closedir(d);
    }
    OPENSSL_cleanse(&g_prekeys, sizeof(g_prekeys));
    store_clear();
}
