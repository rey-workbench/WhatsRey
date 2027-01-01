#include "store/store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int cat; char glyph[32], name[64]; } em_entry_t;

int main(int argc, char **argv) {
    const char *path = (argc > 1 && argv[1][0]) ? argv[1] : "assets/emojis.tsv";
    FILE *f = fopen(path, "r");
    if (!f) { fprintf(stderr, "seed_emoji: cannot open %s\n", path); return 1; }
    em_entry_t *ems = calloc(2048, sizeof(*ems));
    if (!ems) { fclose(f); return 1; }
    size_t n = 0; char line[192];
    while (n < 2048 && fgets(line, sizeof(line), f)) {
        char *t1 = strchr(line, '\t'), *t2 = t1 ? strchr(t1 + 1, '\t') : NULL;
        if (!t1 || !t2) continue;
        *t1 = *t2 = '\0'; char *nl = strpbrk(t2 + 1, "\r\n"); if (nl) *nl = '\0';
        ems[n].cat = atoi(line);
        snprintf(ems[n].glyph, 32, "%s", t1 + 1);
        snprintf(ems[n].name, 64, "%s", t2 + 1);
        n++;
    }
    fclose(f);
    store_init();
    int rc = n ? kv_put("emojis_v18", ems, n * sizeof(*ems)) : -1;
    store_flush();
    free(ems);
    printf("seed_emoji: %zu emojis -> LMDB (%s)\n", n, rc == 0 ? "ok" : "fail");
    return rc == 0 ? 0 : 1;
}
