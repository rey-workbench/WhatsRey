#include "ui/internal.h"
#include "store/store.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static GtkWidget *g_nc_ent = NULL; static GtkListBox *g_nc_lb = NULL;
static int cmp_contact_name(const void *a, const void *b) {
    const wa_contact_t *ca = a, *cb = b;
    return g_ascii_strcasecmp(ca->name[0] ? ca->name : ca->jid, cb->name[0] ? cb->name : cb->jid);
}
static void on_nc_back(GtkButton *b, gpointer d) { (void)b; (void)d; if (g_ui.side_stack) gtk_stack_set_visible_child_name(GTK_STACK(g_ui.side_stack), "chats"); }
static void open_jid_and_close(const char *raw) {
    if (!raw || !raw[0]) return;
    char jid[128]; snprintf(jid, sizeof(jid), strchr(raw, '@') ? "%s" : "%s@s.whatsapp.net", raw);
    store_upsert_contact(jid, NULL); on_nc_back(NULL, NULL);
    ui_render_contacts(); ui_select_chat(jid);
}
static void on_nc_activate(GtkEntry *e, gpointer d) { (void)d; open_jid_and_close(gtk_editable_get_text(GTK_EDITABLE(e))); }
static void on_nc_focus_ent(GtkButton *b, gpointer d) { (void)b; (void)d; if (g_nc_ent) gtk_widget_grab_focus(g_nc_ent); }
static void on_nc_row(GtkListBox *lb, GtkListBoxRow *row, gpointer d) {
    (void)lb; (void)d;
    const char *jid = row ? g_object_get_data(G_OBJECT(row), "jid") : NULL;
    if (jid) open_jid_and_close(jid);
}
static GtkWidget *make_nc_action(const char *icon, const char *label, GCallback cb) {
    GtkWidget *b = gtk_button_new(), *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
    gtk_widget_add_css_class(b, "att-item");
    GtkWidget *ic = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0), *im = gtk_image_new_from_icon_name(icon);
    gtk_widget_set_size_request(ic, 40, 40); gtk_widget_set_hexpand(ic, FALSE); gtk_widget_set_vexpand(ic, FALSE);
    gtk_widget_set_halign(ic, GTK_ALIGN_START); gtk_widget_set_valign(ic, GTK_ALIGN_CENTER); gtk_widget_add_css_class(ic, "new-chat-btn");
    gtk_image_set_pixel_size(GTK_IMAGE(im), 18); gtk_widget_set_size_request(im, 40, 40);
    gtk_widget_set_halign(im, GTK_ALIGN_CENTER); gtk_widget_set_valign(im, GTK_ALIGN_CENTER); gtk_box_append(GTK_BOX(ic), im);
    GtkWidget *lbl = gtk_label_new(label); gtk_widget_add_css_class(lbl, "contact-name"); gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_box_append(GTK_BOX(hb), ic); gtk_box_append(GTK_BOX(hb), lbl); gtk_button_set_child(GTK_BUTTON(b), hb);
    if (cb) g_signal_connect(b, "clicked", cb, NULL);
    return b;
}
static void populate_nc(const char *q) {
    if (!g_nc_lb) return;
    for (GtkWidget *c = gtk_widget_get_first_child(GTK_WIDGET(g_nc_lb)); c;) {
        GtkWidget *nx = gtk_widget_get_next_sibling(c); gtk_list_box_remove(g_nc_lb, c); c = nx;
    }
    wa_contact_t *cs = malloc(STORE_MAX_CONTACTS * sizeof(*cs));
    if (!cs) return;
    size_t n = store_get_book(cs, STORE_MAX_CONTACTS);
    if (n < STORE_MAX_CONTACTS) n += store_get_contacts(cs + n, STORE_MAX_CONTACTS - n);
    qsort(cs, n, sizeof(*cs), cmp_contact_name);
    char last_sec = 0;
    for (size_t i = 0; i < n; ++i) {
        if (strstr(cs[i].jid, "@g.us") || (i > 0 && strcmp(cs[i].jid, cs[i - 1].jid) == 0)) continue;
        char disp[160], pp[576];
        if (cs[i].name[0]) snprintf(disp, sizeof(disp), "%s", cs[i].name); else ui_format_jid(cs[i].jid, disp, sizeof(disp));
        if (q && q[0] && !g_str_match_string(q, disp, TRUE) && !strstr(cs[i].jid, q)) continue;
        char sec = isalpha((unsigned char)disp[0]) ? (char)toupper((unsigned char)disp[0]) : '#';
        if (sec != last_sec) {
            last_sec = sec; char ss[2] = {sec, 0};
            GtkWidget *sl = gtk_label_new(ss), *sr = gtk_list_box_row_new();
            gtk_widget_add_css_class(sl, "search-section"); gtk_label_set_xalign(GTK_LABEL(sl), 0.0f);
            gtk_list_box_row_set_selectable(GTK_LIST_BOX_ROW(sr), FALSE); gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(sr), FALSE);
            gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(sr), sl); gtk_list_box_append(g_nc_lb, sr);
        }
        store_jid_path("pp_", cs[i].jid, ".jpg", pp, sizeof(pp));
        GtkWidget *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12), *ln = gtk_label_new(disp);
        gtk_widget_set_margin_top(hb, 6); gtk_widget_set_margin_bottom(hb, 6); gtk_widget_set_margin_start(hb, 10); gtk_widget_set_margin_end(hb, 10);
        gtk_widget_add_css_class(ln, "contact-name"); gtk_label_set_xalign(GTK_LABEL(ln), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(ln), PANGO_ELLIPSIZE_END);
        gtk_box_append(GTK_BOX(hb), ui_make_avatar(pp, 40)); gtk_box_append(GTK_BOX(hb), ln);
        GtkWidget *row = gtk_list_box_row_new(); gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), hb);
        g_object_set_data_full(G_OBJECT(row), "jid", strdup(cs[i].jid), free); gtk_list_box_append(g_nc_lb, row);
    }
    free(cs);
}
static void on_nc_changed(GtkEditable *ed, gpointer d) { (void)d; populate_nc(gtk_editable_get_text(ed)); }
void ui_open_new_chat(void) {
    if (g_nc_ent) gtk_editable_set_text(GTK_EDITABLE(g_nc_ent), "");
    populate_nc("");
    if (g_ui.side_stack) gtk_stack_set_visible_child_name(GTK_STACK(g_ui.side_stack), "new_chat");
    if (g_nc_ent) gtk_widget_grab_focus(g_nc_ent);
}
GtkWidget *ui_build_new_chat_view(void) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6), *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_add_css_class(box, "wa-sidebar"); gtk_widget_set_size_request(box, 320, -1);
    gtk_widget_set_margin_top(hdr, 12); gtk_widget_set_margin_bottom(hdr, 4); gtk_widget_set_margin_start(hdr, 12); gtk_widget_set_margin_end(hdr, 12);
    GtkWidget *bk = gtk_button_new_from_icon_name("wa-arrow-back-symbolic"), *ti = gtk_label_new("Obrolan baru");
    gtk_widget_add_css_class(bk, "icon-btn"); gtk_widget_add_css_class(ti, "chat-title"); g_signal_connect(bk, "clicked", G_CALLBACK(on_nc_back), NULL);
    gtk_box_append(GTK_BOX(hdr), bk); gtk_box_append(GTK_BOX(hdr), ti); gtk_box_append(GTK_BOX(box), hdr);
    GtkWidget *ent = gtk_entry_new(); gtk_widget_add_css_class(ent, "wa-search");
    gtk_entry_set_placeholder_text(GTK_ENTRY(ent), "Cari nama, nomor, atau @namapengguna");
    gtk_entry_set_icon_from_icon_name(GTK_ENTRY(ent), GTK_ENTRY_ICON_PRIMARY, "system-search-symbolic");
    gtk_widget_set_margin_start(ent, 12); gtk_widget_set_margin_end(ent, 12);
    g_signal_connect(ent, "changed", G_CALLBACK(on_nc_changed), NULL); g_signal_connect(ent, "activate", G_CALLBACK(on_nc_activate), NULL);
    g_nc_ent = ent; gtk_box_append(GTK_BOX(box), ent);
    gtk_box_append(GTK_BOX(box), make_nc_action("system-users-symbolic", "Grup baru", NULL));
    gtk_box_append(GTK_BOX(box), make_nc_action("contact-new-symbolic", "Kontak baru", G_CALLBACK(on_nc_focus_ent)));
    gtk_box_append(GTK_BOX(box), make_nc_action("user-available-symbolic", "Komunitas baru", NULL));
    GtkWidget *sw = gtk_scrolled_window_new(), *lb = gtk_list_box_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC); gtk_widget_set_vexpand(sw, TRUE); gtk_widget_add_css_class(lb, "wa-list");
    g_signal_connect(lb, "row-activated", G_CALLBACK(on_nc_row), NULL); g_nc_lb = GTK_LIST_BOX(lb);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), lb); gtk_box_append(GTK_BOX(box), sw); return box;
}
