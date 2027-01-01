#include "config/app.h"
#include "config/log.h"
#include "store/store.h"
#include "ui/ui.h"
#include "wa/wa.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __GLIBC__
#include <malloc.h>
#endif

static void cli_on_state(const char *state, const char *detail) {
    LOG_I("state", "%s %s", state, detail ? detail : "");
}

int main(int argc, char **argv) {
    wa_args_t wa = {.host = WA_DEFAULT_HOST, .port = WA_DEFAULT_PORT, .path = WA_DEFAULT_PATH};
    int cli_mode = 0;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--help") == 0) {
            printf("Usage: %s [--cli] [host] [port]\n", argv[0]);
            return 0;
        } else if (strcmp(argv[i], "--cli") == 0) {
            cli_mode = 1;
        } else if (strcmp(wa.host, WA_DEFAULT_HOST) == 0 && i == 1) {
            wa.host = argv[i];
        } else if (atoi(argv[i]) > 0) {
            wa.port = (uint16_t)atoi(argv[i]);
        }
    }

    store_init();
    if (cli_mode) {
        wa_events_t ev = {.on_state = cli_on_state};
        wa_set_events(&ev);
        wa_worker(&wa);
        return 0;
    }
    wa_events_t ev = {
        .on_state = ui_gtk_set_state,
        .on_qr = ui_gtk_set_qr,
        .on_log = ui_gtk_log,
        .on_refresh = ui_gtk_refresh_chats,
        .on_notify = ui_gtk_notify,
    };
    wa_set_events(&ev);
    ui_gtk_set_send_cb(wa_on_ui_send);
    ui_gtk_set_media_cb(wa_on_ui_send_media);
    ui_gtk_set_lookup_cb(wa_on_ui_lookup);
    ui_gtk_set_pp_cb(wa_on_ui_pp);
    ui_gtk_set_presence_cb(wa_on_ui_presence);
    ui_gtk_set_read_cb(wa_on_ui_read);
    ui_gtk_set_chatstate_cb(wa_on_ui_chatstate);
    ui_gtk_set_action_cb(wa_on_ui_action);
    ui_gtk_set_pair_code_cb(wa_on_ui_pair_code);
    ui_gtk_set_reset_cb(wa_request_reset);
    ui_gtk_set_resolve_jid_cb(hist_resolve_jid);
    ui_gtk_set_group_members_cb(wa_group_get_members);
    wa_updater_start();
#ifdef __GLIBC__
    mallopt(M_ARENA_MAX, 2);
    mallopt(M_TRIM_THRESHOLD, 65536);
    mallopt(M_MMAP_THRESHOLD, 65536);
#endif
    return ui_gtk_run(1, argv, wa_worker, &wa);
}
