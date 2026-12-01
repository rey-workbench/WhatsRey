#include "wa/internal.h"
#include "store/store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PREFETCH_MAX 100

static volatile int g_pf_pending = 0;
static char g_pf_jids[PREFETCH_MAX][128];
static size_t g_pf_count = 0, g_pf_idx = 0;

int wa_prefetch_pending(void) { return g_pf_pending || (g_pf_idx < g_pf_count); }
void wa_prefetch_start(void) {
    __sync_lock_test_and_set(&g_pf_pending, 1);
    wa_wake_loop();
}

int wa_prefetch_tick(noise_ctx_t *noise, ws_tls_t *ws) {
    if (__sync_lock_test_and_set(&g_pf_pending, 0)) {
        wa_contact_t *cs = malloc(STORE_MAX_CONTACTS * sizeof(*cs));
        if (cs) {
            size_t n = store_get_contacts(cs, STORE_MAX_CONTACTS);
            g_pf_count = 0;
            for (size_t i = 0; i < n && g_pf_count < PREFETCH_MAX; ++i)
                if (strstr(cs[i].jid, "@g.us") && !cs[i].name[0])
                    snprintf(g_pf_jids[g_pf_count++], 128, "%s", cs[i].jid);
            for (size_t i = 0; i < n && g_pf_count < PREFETCH_MAX; ++i)
                if (!strstr(cs[i].jid, "@g.us") || cs[i].name[0])
                    snprintf(g_pf_jids[g_pf_count++], 128, "%s", cs[i].jid);
            free(cs); g_pf_idx = 0;
        }
    }
    if (g_pf_idx >= g_pf_count) return 0;
    const char *jid = g_pf_jids[g_pf_idx++];
    char disp[128], pp[576];
    if (strstr(jid, "@g.us") && store_get_contact_name(jid, disp, sizeof(disp)) != 0)
        wa_send_group_meta(noise, ws, jid);
    store_jid_path("pp_", jid, ".jpg", pp, sizeof(pp));
    FILE *f = fopen(pp, "rb");
    if (f) fclose(f);
    else wa_send_pp_req(noise, ws, jid);
    return g_pf_idx < g_pf_count;
}
