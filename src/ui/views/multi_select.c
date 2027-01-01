#include "ui/internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char id[64]; int from_me; } msel_item_t;
static int g_msel_on = 0;
static msel_item_t g_msel[64];
static size_t g_msel_n = 0;

int ui_msel_active(void) { return g_msel_on; }

static void on_chk_toggled(GtkCheckButton *cb, gpointer d) {
    msel_item_t *it = d; int on = gtk_check_button_get_active(cb);
    for (size_t i = 0; i < g_msel_n; ++i) {
        if (strcmp(g_msel[i].id, it->id) == 0) {
            if (!on) g_msel[i] = g_msel[--g_msel_n];
            return;
        }
    }
    if (on && g_msel_n < 64) g_msel[g_msel_n++] = *it;
}
static void free_item(gpointer d, GClosure *c) { (void)c; free(d); }

void ui_msel_add_check(GtkWidget *row, const char *msg_id, int from_me) {
    if (!g_msel_on || !msg_id || !msg_id[0]) return;
    GtkWidget *cb = gtk_check_button_new(); gtk_widget_set_valign(cb, GTK_ALIGN_CENTER);
    msel_item_t *it = calloc(1, sizeof(*it));
    if (!it) return;
    snprintf(it->id, sizeof(it->id), "%s", msg_id); it->from_me = from_me;
    g_signal_connect_data(cb, "toggled", G_CALLBACK(on_chk_toggled), it, free_item, 0);
    gtk_box_prepend(GTK_BOX(row), cb);
}

void ui_msel_toggle(void) {
    if (g_msel_on && g_msel_n > 0 && g_ui.action_cb && g_ui.active_jid[0]) {
        for (size_t i = 0; i < g_msel_n; ++i)
            g_ui.action_cb(g_ui.active_jid, 4, g_msel[i].id, g_msel[i].from_me, "");
    }
    g_msel_on = !g_msel_on; g_msel_n = 0;
    ui_render_messages();
}
