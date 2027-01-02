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

static void on_del_choice(GtkButton *b, gpointer d) {
    GtkWindow *dlg = d; int mode = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "dmode"));
    if (mode > 0 && g_ui.active_jid[0]) {
        for (size_t i = 0; i < g_msel_n; ++i) {
            if (mode == 2 && g_ui.action_cb) g_ui.action_cb(g_ui.active_jid, 4, g_msel[i].id, g_msel[i].from_me, "");
            else if (mode == 1) store_edit_msg(g_msel[i].id, "[Pesan dihapus]");
        }
        g_msel_on = 0; g_msel_n = 0; ui_defer_render_messages();
    }
    gtk_window_destroy(dlg);
}

void ui_show_delete_dialog(const char *single_id, int single_from_me) {
    if (single_id && single_id[0]) { g_msel_n = 1; snprintf(g_msel[0].id, sizeof(g_msel[0].id), "%s", single_id); g_msel[0].from_me = single_from_me; }
    if (g_msel_n == 0 || !g_ui.box_chat) return;
    GtkWidget *dlg = gtk_window_new(), *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_window_set_transient_for(GTK_WINDOW(dlg), GTK_WINDOW(gtk_widget_get_root(GTK_WIDGET(g_ui.box_chat))));
    gtk_window_set_modal(GTK_WINDOW(dlg), TRUE); gtk_window_set_decorated(GTK_WINDOW(dlg), FALSE);
    gtk_widget_add_css_class(dlg, "del-win"); gtk_widget_add_css_class(box, "del-card");
    GtkWidget *tit = gtk_label_new("Hapus Pesan?"); gtk_widget_add_css_class(tit, "sidebar-title");
    gtk_box_append(GTK_BOX(box), tit);
    static const struct { const char *l, *c; int m; } BTNS[3] = {
        {"Hapus untuk semua orang", "del-btn-all", 2}, {"Hapus untuk saya", "del-btn-me", 1}, {"Batal", "del-btn-cancel", 0}
    };
    for (int i = 0; i < 3; ++i) {
        GtkWidget *bt = gtk_button_new_with_label(BTNS[i].l); gtk_widget_add_css_class(bt, BTNS[i].c);
        g_object_set_data(G_OBJECT(bt), "dmode", GINT_TO_POINTER(BTNS[i].m));
        g_signal_connect(bt, "clicked", G_CALLBACK(on_del_choice), dlg); gtk_box_append(GTK_BOX(box), bt);
    }
    gtk_window_set_child(GTK_WINDOW(dlg), box); gtk_window_present(GTK_WINDOW(dlg));
}

void ui_msel_add_check(GtkWidget *row, const char *msg_id, int from_me) {
    if (!g_msel_on || !msg_id || !msg_id[0]) return;
    GtkWidget *cb = gtk_check_button_new(); gtk_widget_set_valign(cb, GTK_ALIGN_CENTER);
    msel_item_t *it = calloc(1, sizeof(*it));
    if (!it) return;
    snprintf(it->id, sizeof(it->id), "%s", msg_id); it->from_me = from_me;
    g_signal_connect_data(cb, "toggled", G_CALLBACK(on_chk_toggled), it, free_item, 0);
    if (from_me) {
        GtkWidget *sp = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0); gtk_widget_set_hexpand(sp, TRUE);
        gtk_widget_set_halign(row, GTK_ALIGN_FILL); gtk_widget_set_margin_start(row, 0);
        gtk_box_prepend(GTK_BOX(row), sp);
    }
    gtk_box_prepend(GTK_BOX(row), cb);
}

void ui_msel_toggle(void) {
    if (g_msel_on && g_msel_n > 0) { ui_show_delete_dialog(NULL, 0); return; }
    g_msel_on = !g_msel_on; g_msel_n = 0; ui_defer_render_messages();
}
