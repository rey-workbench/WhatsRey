#include "wa/internal.h"
#include "proto/protobuf/pb.h"
#include "store/store.h"
#include <stdio.h>
#include <string.h>
#define LID_MAP_MAX 512
typedef struct { char lid[64], pn[64]; } lid_map_entry_t;
static struct { size_t cnt; lid_map_entry_t map[LID_MAP_MAX]; } g_lid = {0};
static int g_lid_loaded = 0;

static void lid_load(void) {
    if (g_lid_loaded) return;
    g_lid_loaded = 1;
    if (kv_get("lid_map", &g_lid, sizeof(g_lid), NULL) != 0 || g_lid.cnt > LID_MAP_MAX) memset(&g_lid, 0, sizeof(g_lid));
}

static void strip_lid_dev(const char *in, char *out, size_t cap) {
    snprintf(out, cap, "%s", in ? in : "");
    char *col = strchr(out, ':'), *at = strchr(out, '@');
    if (col && at && col < at) memmove(col, at, strlen(at) + 1);
}

void hist_lid_add(const char *lid, const char *pn) {
    if (!lid || !lid[0] || !pn || !pn[0]) return;
    lid_load();
    char nl[64], np[64]; strip_lid_dev(lid, nl, sizeof(nl)); strip_lid_dev(pn, np, sizeof(np));
    store_merge_jid(nl, np);
    int st = 0; int64_t ls = 0;
    if (store_get_presence(nl, &st, &ls) == 0) store_set_presence(np, st, ls);
    if (g_lid.cnt >= LID_MAP_MAX) return;
    for (size_t i = 0; i < g_lid.cnt; ++i) if (strcmp(g_lid.map[i].lid, nl) == 0) return;
    snprintf(g_lid.map[g_lid.cnt].lid, 64, "%s", nl);
    snprintf(g_lid.map[g_lid.cnt].pn, 64, "%s", np);
    g_lid.cnt++;
    kv_put("lid_map", &g_lid, sizeof(g_lid));
}

const char *hist_resolve_jid(const char *jid) {
    if (!jid || !strstr(jid, "@lid")) return jid;
    lid_load();
    char nl[64]; strip_lid_dev(jid, nl, sizeof(nl));
    for (size_t i = 0; i < g_lid.cnt; ++i)
        if (strcmp(g_lid.map[i].lid, nl) == 0) return g_lid.map[i].pn;
    return jid;
}
const char *hist_pn_to_lid(const char *pn) {
    if (!pn || !strstr(pn, "@s.whatsapp.net")) return NULL;
    lid_load(); char np[64]; strip_lid_dev(pn, np, sizeof(np));
    for (size_t i = 0; i < g_lid.cnt; ++i) if (strcmp(g_lid.map[i].pn, np) == 0) return g_lid.map[i].lid;
    return NULL;
}
int hist_is_ignored(const char *jid) {
    return !jid || !jid[0] || !strcmp(jid, "0@s.whatsapp.net") || !strcmp(jid, "status@broadcast");
}

void hist_parse_lid_mapping(const uint8_t *buf, size_t len) {
    char f1[64] = {0}, f2[64] = {0};
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && (field == 1 || field == 2)) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            char *dst = (field == 1) ? f1 : f2;
            size_t n = (size_t)blen < 47 ? (size_t)blen : 47;
            memcpy(dst, buf + pos, n); dst[n] = '\0';
            pos += (size_t)blen;
        } else if (pb_skip_field(buf, len, &pos, wire) != 0) break;
    }
    char *pn = f1, *lid = f2;
    if (strstr(f1, "@lid") || strstr(f2, "@s.whatsapp.net")) { lid = f1; pn = f2; }
    if (lid[0] && !strchr(lid, '@')) strncat(lid, "@lid", 63 - strlen(lid));
    if (pn[0] && !strchr(pn, '@')) strncat(pn, "@s.whatsapp.net", 63 - strlen(pn));
    hist_lid_add(lid, pn);
}

void wa_upsert_pushname(const char *jid, const char *name) {
    if (!jid || !name || !name[0] || strstr(jid, "@g.us")) return;
    char pn[132]; snprintf(pn, sizeof(pn), name[0] == '~' ? "%s" : "~%s", name);
    store_upsert_contact(jid, pn);
}
void hist_parse_pushname(const uint8_t *buf, size_t len) {
    char jid[128] = {0}, name[128] = {0}; size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0, blen = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3); uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && (field == 1 || field == 2)) {
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            char *dst = (field == 1) ? jid : name; size_t cap = 128;
            size_t n = (size_t)blen < cap - 1 ? (size_t)blen : cap - 1;
            memcpy(dst, buf + pos, n); dst[n] = '\0'; pos += (size_t)blen;
        } else if (pb_skip_field(buf, len, &pos, wire) != 0) break;
    }
    const char *rjid = hist_resolve_jid(jid);
    if (!hist_is_ignored(rjid)) wa_upsert_pushname(rjid, name);
}
