#include "ui/internal.h"
#include "store/store.h"
#include <stdio.h>
#include <string.h>

static void mk_key(const char *pfx, const char *id, char *out, size_t cap) { snprintf(out, cap, "%s%s", pfx, id); }

void ui_draft_save(const char *jid, const char *txt) {
    if (!jid || !jid[0]) return;
    char k[160]; mk_key("draft:", jid, k, sizeof(k));
    if (txt && txt[0]) kv_put(k, txt, strlen(txt) + 1);
    else kv_del(k);
}
int ui_draft_load(const char *jid, char *out, size_t cap) {
    if (!jid || !jid[0] || !out || !cap) return 0;
    char k[160]; mk_key("draft:", jid, k, sizeof(k)); size_t len = 0;
    if (kv_get(k, out, cap - 1, &len) == 0 && len > 0) { out[len < cap ? len : cap - 1] = '\0'; return out[0] != '\0'; }
    out[0] = '\0'; return 0;
}
int ui_pin_is(const char *jid) {
    if (!jid || !jid[0]) return 0;
    char k[160]; uint8_t v = 0; mk_key("pin:", jid, k, sizeof(k));
    return kv_get(k, &v, 1, NULL) == 0 && v == 1;
}
void ui_pin_toggle(const char *jid) {
    if (!jid || !jid[0]) return;
    char k[160]; mk_key("pin:", jid, k, sizeof(k));
    if (ui_pin_is(jid)) kv_del(k); else { uint8_t v = 1; kv_put(k, &v, 1); }
}
int ui_star_is(const char *msg_id) {
    if (!msg_id || !msg_id[0]) return 0;
    char k[96]; uint8_t v = 0; mk_key("star:", msg_id, k, sizeof(k));
    return kv_get(k, &v, 1, NULL) == 0 && v == 1;
}
void ui_star_toggle(const char *msg_id) {
    if (!msg_id || !msg_id[0]) return;
    char k[96]; mk_key("star:", msg_id, k, sizeof(k));
    if (ui_star_is(msg_id)) kv_del(k); else { uint8_t v = 1; kv_put(k, &v, 1); }
}
int ui_cfg_flag_get(const char *key, int def_val) {
    uint8_t v = 0;
    return kv_get(key, &v, 1, NULL) == 0 ? (v != 0) : def_val;
}
void ui_cfg_flag_set(const char *key, int val) {
    uint8_t v = val ? 1 : 0; kv_put(key, &v, 1);
}
