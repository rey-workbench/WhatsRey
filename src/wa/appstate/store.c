#include "wa/internal.h"

#include "store/store.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define AS_KEY_FILE "appstate_keys.bin"
#define AS_MAX_KEYS 32

typedef struct { uint8_t id[16]; size_t id_len; uint8_t data[32]; } as_key_t;

static struct { size_t count; as_key_t keys[AS_MAX_KEYS]; } g_as_keys = {0};
static int g_as_loaded = 0;

static void as_load_keys(void) {
    if (g_as_loaded) return;
    g_as_loaded = 1;
    char path[576]; store_path(AS_KEY_FILE, path, sizeof(path));
    if (store_read_exact(path, &g_as_keys, sizeof(g_as_keys)) != 0 || g_as_keys.count > AS_MAX_KEYS)
        memset(&g_as_keys, 0, sizeof(g_as_keys));
}

void as_save_keys(void) {
    char path[576]; store_path(AS_KEY_FILE, path, sizeof(path));
    store_write_atomic(path, &g_as_keys, sizeof(g_as_keys));
}

size_t as_key_count(void) { as_load_keys(); return g_as_keys.count; }

const uint8_t *as_find_key(const uint8_t *id, size_t id_len) {
    as_load_keys();
    for (size_t i = 0; i < g_as_keys.count; ++i)
        if (g_as_keys.keys[i].id_len == id_len && memcmp(g_as_keys.keys[i].id, id, id_len) == 0)
            return g_as_keys.keys[i].data;
    return NULL;
}

int as_put_key(const uint8_t *id, size_t id_len, const uint8_t data[32]) {
    as_load_keys();
    size_t slot = g_as_keys.count;
    for (size_t i = 0; i < g_as_keys.count; ++i)
        if (g_as_keys.keys[i].id_len == id_len && memcmp(g_as_keys.keys[i].id, id, id_len) == 0) { slot = i; break; }
    if (slot >= AS_MAX_KEYS) return 0;
    memcpy(g_as_keys.keys[slot].id, id, id_len);
    g_as_keys.keys[slot].id_len = id_len;
    memcpy(g_as_keys.keys[slot].data, data, 32);
    if (slot == g_as_keys.count) g_as_keys.count++;
    return 1;
}
