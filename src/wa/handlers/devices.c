#include "wa/internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char jid[128]; char devs[8][96]; size_t count; } md_entry_t;
static md_entry_t g_md[32] = {0};

void wa_md_set_devices(const char *jid, const char devs[][96], size_t n) {
    if (!jid || !jid[0]) return;
    md_entry_t *e = NULL;
    for (int i = 0; i < 32; ++i) if (strcmp(g_md[i].jid, jid) == 0) { e = &g_md[i]; break; }
    if (!e) for (int i = 0; i < 32; ++i) if (!g_md[i].jid[0]) { e = &g_md[i]; break; }
    if (!e) e = &g_md[0];
    snprintf(e->jid, sizeof(e->jid), "%s", jid);
    e->count = n > 8 ? 8 : n;
    for (size_t i = 0; i < e->count; ++i) snprintf(e->devs[i], 96, "%s", devs[i]);
}

size_t wa_md_get_devices(const char *jid, char out[][96], size_t max_n) {
    if (!jid || !jid[0]) return 0;
    for (int i = 0; i < 32; ++i) {
        if (strcmp(g_md[i].jid, jid) == 0) {
            size_t n = g_md[i].count < max_n ? g_md[i].count : max_n;
            for (size_t j = 0; j < n; ++j) snprintf(out[j], 96, "%s", g_md[i].devs[j]);
            return n;
        }
    }
    return 0;
}

void wa_md_append_fanout(wa_node_t *parts, const wa_session_t *sess, const char *to_jid,
                         const uint8_t *pt, size_t pt_len) {
    char devs[8][96]; size_t dn = wa_md_get_devices(to_jid, devs, 8);
    for (size_t i = 0; i < dn; ++i) {
        wa_signal_session_t dsig; uint8_t *dct = NULL; size_t dcl = 0; int dpk = 0;
        if (session_load_sig(devs[i], &dsig) == 0 &&
            signal_encrypt(&dsig, &sess->ident_kp, sess->reg_id, pt, pt_len, &dct, &dcl, &dpk) == 0) {
            session_save_sig(devs[i], &dsig);
            wa_node_t *dn_n = wa_node_new("to"), *de = wa_make_bin_node("enc", dct, dcl); free(dct);
            wa_node_set_attr(dn_n, "jid", devs[i]); wa_node_set_attr(de, "v", "2");
            wa_node_set_attr(de, "type", dpk ? "pkmsg" : "msg");
            wa_node_add_child(dn_n, de); wa_node_add_child(parts, dn_n);
        }
    }
}
