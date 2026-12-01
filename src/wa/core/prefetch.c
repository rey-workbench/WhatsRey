#include "wa/internal.h"
#include "store/store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PREFETCH_MAX 30

static volatile int g_pf_pending = 0;
static char g_pf_jids[PREFETCH_MAX][128];
static size_t g_pf_count = 0, g_pf_idx = 0, g_pf_skip = 0;

void wa_prefetch_start(void) {
    __sync_lock_test_and_set(&g_pf_pending, 1);
}

void wa_prefetch_tick(noise_ctx_t *noise, ws_tls_t *ws) {
    if (__sync_lock_test_and_set(&g_pf_pending, 0)) {
        wa_contact_t *cs = malloc(PREFETCH_MAX * sizeof(*cs));
        if (cs) {
            size_t n = store_get_contacts(cs, PREFETCH_MAX);
            g_pf_count = n < PREFETCH_MAX ? n : PREFETCH_MAX;
            for (size_t i = 0; i < g_pf_count; ++i)
                snprintf(g_pf_jids[i], sizeof(g_pf_jids[i]), "%s", cs[i].jid);
            free(cs);
            g_pf_idx = 0;
            g_pf_skip = 0;
        }
    }
    if (g_pf_idx >= g_pf_count) return;
    if ((++g_pf_skip & 1U) != 0) return;

    const char *jid = g_pf_jids[g_pf_idx++];
    char disp[128], pp[576];
    if (store_get_contact_name(jid, disp, sizeof(disp)) != 0) {
        if (strstr(jid, "@g.us")) wa_send_group_meta(noise, ws, jid);
        else wa_send_usync(noise, ws, jid);
    }
    store_jid_path("pp_", jid, ".jpg", pp, sizeof(pp));
    FILE *f = fopen(pp, "rb");
    if (f) fclose(f);
    else wa_send_pp_req(noise, ws, jid);
}
