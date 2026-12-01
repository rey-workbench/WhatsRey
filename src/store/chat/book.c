#include "store/internal.h"

#include <stdio.h>
#include <string.h>

#define BOOK_MAX 512

typedef struct { char jid[96], name[96]; } book_ent_t;
static struct { size_t n; book_ent_t e[BOOK_MAX]; } g_book = {0};
static int g_book_loaded = 0, g_book_dirty = 0;

static void book_load(void) {
    if (g_book_loaded) return;
    g_book_loaded = 1;
    if (kv_get("book", &g_book, sizeof(g_book), NULL) != 0 || g_book.n > BOOK_MAX)
        memset(&g_book, 0, sizeof(g_book));
}

void store_book_put(const char *jid, const char *name) {
    if (!jid || !jid[0] || !name || !name[0]) return;
    book_load();
    for (size_t i = 0; i < g_book.n; ++i) {
        if (strcmp(g_book.e[i].jid, jid) == 0) {
            if (strcmp(g_book.e[i].name, name) == 0) return;
            snprintf(g_book.e[i].name, 96, "%s", name);
            goto save;
        }
    }
    if (g_book.n >= BOOK_MAX) return;
    snprintf(g_book.e[g_book.n].jid, 96, "%s", jid);
    snprintf(g_book.e[g_book.n].name, 96, "%s", name);
    g_book.n++;
save:
    g_book_dirty = 1;
    if (g_batch_depth == 0) { kv_put("book", &g_book, sizeof(g_book)); g_book_dirty = 0; }
}

void store_book_flush(void) {
    if (!g_book_dirty) return;
    kv_put("book", &g_book, sizeof(g_book));
    g_book_dirty = 0;
}

const char *store_book_get(const char *jid) {
    if (!jid || !jid[0]) return NULL;
    book_load();
    for (size_t i = 0; i < g_book.n; ++i)
        if (strcmp(g_book.e[i].jid, jid) == 0) return g_book.e[i].name;
    return NULL;
}
