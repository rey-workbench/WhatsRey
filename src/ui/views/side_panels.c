#include "ui/internal.h"
#include "store/store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static GtkListBox *g_calls_lb = NULL, *g_status_lb = NULL, *g_chan_lb = NULL, *g_comm_lb = NULL;

static void clear_box(GtkListBox *lb) {
    if (!lb) return;
    for (GtkWidget *c = gtk_widget_get_first_child(GTK_WIDGET(lb)); c;) { GtkWidget *nx = gtk_widget_get_next_sibling(c); gtk_list_box_remove(lb, c); c = nx; }
}
static void on_panel_row(GtkListBox *lb, GtkListBoxRow *row, gpointer d) {
    (void)lb; (void)d; const char *jid = row ? g_object_get_data(G_OBJECT(row), "jid") : NULL;
    if (jid) ui_select_chat(jid);
}
static GtkWidget *make_item_row(const char *jid, const char *title, const char *sub, const char *tstr) {
    char pp[576]; store_jid_path("pp_", jid, ".jpg", pp, sizeof(pp));
    GtkWidget *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10), *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_margin_top(hb, 8); gtk_widget_set_margin_bottom(hb, 8); gtk_widget_set_margin_start(hb, 12); gtk_widget_set_margin_end(hb, 12);
    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6), *ln = gtk_label_new(title), *lt = gtk_label_new(tstr), *ls = gtk_label_new(sub);
    gtk_widget_add_css_class(ln, "contact-name"); gtk_widget_add_css_class(lt, "contact-time"); gtk_widget_add_css_class(ls, "contact-preview");
    gtk_label_set_xalign(GTK_LABEL(ln), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(ln), PANGO_ELLIPSIZE_END); gtk_widget_set_hexpand(ln, TRUE);
    gtk_label_set_xalign(GTK_LABEL(ls), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(ls), PANGO_ELLIPSIZE_END);
    gtk_widget_set_hexpand(vb, TRUE); gtk_widget_set_valign(vb, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(top), ln); gtk_box_append(GTK_BOX(top), lt);
    gtk_box_append(GTK_BOX(vb), top); gtk_box_append(GTK_BOX(vb), ls);
    gtk_box_append(GTK_BOX(hb), ui_make_avatar(pp, 42)); gtk_box_append(GTK_BOX(hb), vb);
    GtkWidget *row = gtk_list_box_row_new(); gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), hb);
    g_object_set_data_full(G_OBJECT(row), "jid", strdup(jid), free); return row;
}
static void append_empty(GtkListBox *lb, const char *msg) {
    GtkWidget *e = gtk_label_new(msg), *r = gtk_list_box_row_new(); gtk_widget_add_css_class(e, "chat-sub"); gtk_widget_set_margin_top(e, 24);
    gtk_list_box_row_set_selectable(GTK_LIST_BOX_ROW(r), FALSE); gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(r), FALSE); gtk_widget_set_can_target(r, FALSE); gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(r), e); gtk_list_box_append(lb, r);
}
void ui_refresh_calls(void) {
    clear_box(g_calls_lb); if (!g_calls_lb) return;
    wa_chat_msg_t *ms = malloc(64 * sizeof(*ms)); if (!ms) return;
    size_t n = store_search_messages("[Panggilan", ms, 64);
    for (size_t i = n; i > 0; --i) {
        const wa_chat_msg_t *m = &ms[i - 1]; char nm[128], ts[16];
        if (store_get_contact_name(m->jid, nm, sizeof(nm)) != 0) ui_format_jid(m->jid, nm, sizeof(nm));
        ui_fmt_contact_time(m->ts, ts, sizeof(ts));
        gtk_list_box_append(g_calls_lb, make_item_row(m->jid, nm, strstr(m->text, "video") ? "Telepon video · Masuk" : "Telepon suara · Masuk", ts));
    }
    if (n == 0) append_empty(g_calls_lb, "Belum ada riwayat panggilan");
    free(ms);
}
void ui_refresh_status(void) {
    clear_box(g_status_lb); if (!g_status_lb) return;
    wa_chat_msg_t *ms = malloc(64 * sizeof(*ms)); if (!ms) return;
    size_t n = store_get_messages("status@broadcast", ms, 64);
    for (size_t i = n; i > 0; --i) {
        const wa_chat_msg_t *m = &ms[i - 1]; char nm[128], ts[16];
        if (m->sender[0]) snprintf(nm, sizeof(nm), "%s", m->sender); else snprintf(nm, sizeof(nm), "Status");
        ui_fmt_contact_time(m->ts, ts, sizeof(ts));
        gtk_list_box_append(g_status_lb, make_item_row("status@broadcast", nm, m->text[0] ? m->text : "Pembaruan status", ts));
    }
    if (n == 0) append_empty(g_status_lb, "Belum ada pembaruan status");
    free(ms);
}
static void on_panel_act(GtkButton *b, gpointer d) {
    (void)b; int kind = GPOINTER_TO_INT(d);
    if (kind == 0) ui_gtk_notify("WhatsRey", "Panggilan WebRTC belum didukung");
    else if (kind == 1) ui_select_chat("status@broadcast");
    else ui_open_new_chat();
}
static GtkWidget *make_panel_shell(const char *title, const char *act_ico, int has_more, int green_act, int kind, const char *sec, GtkListBox **lb_out) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6), *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_add_css_class(box, "wa-sidebar"); gtk_widget_set_size_request(box, 320, -1);
    gtk_widget_set_margin_top(hdr, 12); gtk_widget_set_margin_bottom(hdr, 4); gtk_widget_set_margin_start(hdr, 16); gtk_widget_set_margin_end(hdr, 12);
    GtkWidget *ti = gtk_label_new(title), *ba = gtk_button_new_from_icon_name(act_ico);
    gtk_widget_add_css_class(ti, "sidebar-title"); gtk_widget_set_hexpand(ti, TRUE); gtk_widget_set_halign(ti, GTK_ALIGN_START);
    gtk_widget_add_css_class(ba, green_act ? "new-chat-btn" : "icon-btn"); gtk_widget_set_valign(ba, GTK_ALIGN_CENTER);
    g_signal_connect(ba, "clicked", G_CALLBACK(on_panel_act), GINT_TO_POINTER(kind)); gtk_box_append(GTK_BOX(hdr), ti);
    if (has_more) { GtkWidget *bm = gtk_button_new_from_icon_name("wa-more-vert-symbolic"); gtk_widget_add_css_class(bm, "icon-btn"); gtk_widget_set_valign(bm, GTK_ALIGN_CENTER); gtk_box_append(GTK_BOX(hdr), bm); }
    gtk_box_append(GTK_BOX(hdr), ba); gtk_box_append(GTK_BOX(box), hdr);
    GtkWidget *sl = gtk_label_new(sec), *sw = gtk_scrolled_window_new(), *lb = gtk_list_box_new();
    gtk_widget_add_css_class(sl, "search-section"); gtk_label_set_xalign(GTK_LABEL(sl), 0.0f); gtk_box_append(GTK_BOX(box), sl);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(sw, TRUE); gtk_widget_add_css_class(lb, "wa-list");
    g_signal_connect(lb, "row-activated", G_CALLBACK(on_panel_row), NULL);
    *lb_out = GTK_LIST_BOX(lb); gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), lb); gtk_box_append(GTK_BOX(box), sw); return box;
}
static void populate_jid_panel(GtkListBox *lb, const char *suf, const char *empty_msg) {
    clear_box(lb); if (!lb) return;
    wa_contact_t *cs = malloc(STORE_MAX_CONTACTS * sizeof(*cs)); if (!cs) return;
    size_t n = store_get_contacts(cs, STORE_MAX_CONTACTS), shown = 0;
    for (size_t i = 0; i < n; ++i) {
        if (!strstr(cs[i].jid, suf)) continue;
        char nm[128], ts[16]; int st, typ; const char *ico = NULL;
        if (cs[i].name[0]) snprintf(nm, sizeof(nm), "%s", cs[i].name); else ui_format_jid(cs[i].jid, nm, sizeof(nm));
        ui_fmt_contact_time(cs[i].last_ts, ts, sizeof(ts));
        gtk_list_box_append(lb, make_item_row(cs[i].jid, nm, ui_contact_preview(&cs[i], &st, &typ, &ico), ts)); shown++;
    }
    if (!shown) append_empty(lb, empty_msg);
    free(cs);
}
void ui_refresh_channels(void) { populate_jid_panel(g_chan_lb, "@newsletter", "Belum ada saluran"); } void ui_refresh_communities(void) { populate_jid_panel(g_comm_lb, "@g.us", "Belum ada komunitas"); }
GtkWidget *ui_build_calls_view(void) { return make_panel_shell("Panggilan", "wa-call-symbolic", 1, 1, 0, "Terbaru", &g_calls_lb); } GtkWidget *ui_build_status_view(void) { return make_panel_shell("Status", "wa-add-circle-symbolic", 1, 0, 1, "TERBARU", &g_status_lb); }
GtkWidget *ui_build_channels_view(void) { return make_panel_shell("Saluran", "wa-add-circle-symbolic", 0, 0, 2, "Saluran diikuti", &g_chan_lb); } GtkWidget *ui_build_communities_view(void) { return make_panel_shell("Komunitas", "wa-add-circle-symbolic", 0, 0, 3, "Komunitas & Grup", &g_comm_lb); }
