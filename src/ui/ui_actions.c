#include "ui_internal.h"

#include "store/session.h"
#include "store/store.h"

#include <stdio.h>
#include <string.h>

void ui_on_row_selected(GtkListBox *box, GtkListBoxRow *row, gpointer data) {
    (void)box; (void)data;
    if (!row) return;
    const char *jid = g_object_get_data(G_OBJECT(row), "jid");
    if (jid) ui_select_chat(jid);
}

void ui_on_add_chat(GtkButton *btn, gpointer data) {
    (void)btn; (void)data;
    if (!g_ui.ent_add_jid) return;
    const char *raw = gtk_editable_get_text(GTK_EDITABLE(g_ui.ent_add_jid));
    if (!raw || !raw[0]) return;
    char jid[128];
    if (strchr(raw, '@')) snprintf(jid, sizeof(jid), "%s", raw);
    else snprintf(jid, sizeof(jid), "%s@s.whatsapp.net", raw);
    store_upsert_contact(jid, NULL);
    ui_select_chat(jid);
    ui_render_contacts_list();
    if (g_ui.lookup_cb) g_ui.lookup_cb(jid);
    gtk_editable_set_text(GTK_EDITABLE(g_ui.ent_add_jid), "");
}

static void send_current_msg(void) {
    if (!g_ui.ent_msg || !g_ui.send_cb || !g_ui.active_jid[0]) return;
    const char *msg = gtk_editable_get_text(GTK_EDITABLE(g_ui.ent_msg));
    if (!msg || !msg[0]) return;
    g_ui.send_cb(g_ui.active_jid, msg);
    gtk_editable_set_text(GTK_EDITABLE(g_ui.ent_msg), "");
}

void ui_on_send_btn(GtkButton *btn, gpointer data) { (void)btn; (void)data; send_current_msg(); }
void ui_on_msg_activate(GtkEntry *ent, gpointer data) { (void)ent; (void)data; send_current_msg(); }

void ui_on_copy_qr(GtkButton *btn, gpointer data) {
    (void)data;
    if (!g_ui.ent_qr) return;
    const char *txt = gtk_editable_get_text(GTK_EDITABLE(g_ui.ent_qr));
    gdk_clipboard_set_text(gtk_widget_get_clipboard(GTK_WIDGET(btn)), txt ? txt : "");
}

void ui_on_reset_sess(GtkButton *btn, gpointer data) {
    (void)btn; (void)data;
    session_clear();
    g_ui.active_jid[0] = '\0';
    ui_gtk_set_state("RESET", "");
    ui_gtk_set_qr("");
    ui_gtk_refresh_chats();
    ui_gtk_log("session & store cleared (restart app to re-pair)");
}

void ui_on_draw_qr(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer data) {
    (void)area; (void)data;
    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
    cairo_paint(cr);
    if (!g_ui.has_qr) return;
    int sz = qrcodegen_getSize(g_ui.qr_modules), border = 2, total = sz + 2 * border;
    double side = (width < height ? width : height), cell = side / (double)total;
    double ox = (width - side) * 0.5, oy = (height - side) * 0.5;
    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    for (int y = 0; y < sz; ++y) {
        for (int x = 0; x < sz; ++x) {
            if (qrcodegen_getModule(g_ui.qr_modules, x, y)) {
                cairo_rectangle(cr, ox + (x + border) * cell, oy + (y + border) * cell,
                                cell + 0.3, cell + 0.3);
            }
        }
    }
    cairo_fill(cr);
}
