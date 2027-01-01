#include "ui/internal.h"
#include "store/store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static GtkWidget *g_ci_box = NULL;

static void on_ci_close(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    if (g_ui.chat_stack) gtk_stack_set_visible_child_name(GTK_STACK(g_ui.chat_stack), "chat");
}
static void on_ci_call(GtkButton *b, gpointer d) { (void)b; (void)d; ui_gtk_notify("WhatsRey", "Panggilan WebRTC belum didukung"); }
static void on_ci_search(GtkButton *b, gpointer d) {
    (void)b; (void)d; on_ci_close(NULL, NULL);
    if (g_ui.ent_search) gtk_widget_grab_focus(GTK_WIDGET(g_ui.ent_search));
}
static void on_ci_close_chat(GtkButton *b, gpointer d) {
    (void)b; (void)d; on_ci_close(NULL, NULL);
    g_ui.active_jid[0] = '\0'; ui_update_chat_header(); ui_render_messages();
}
static GtkWidget *mk_act_pill(const char *ico, const char *lbl, GCallback cb) {
    GtkWidget *b = gtk_button_new(), *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    GtkWidget *im = gtk_image_new_from_icon_name(ico), *lt = gtk_label_new(lbl);
    gtk_widget_add_css_class(b, "att-item"); gtk_image_set_pixel_size(GTK_IMAGE(im), 20);
    gtk_widget_add_css_class(im, "contact-preview"); gtk_widget_add_css_class(lt, "contact-preview");
    gtk_widget_set_halign(vb, GTK_ALIGN_CENTER); gtk_box_append(GTK_BOX(vb), im); gtk_box_append(GTK_BOX(vb), lt);
    gtk_button_set_child(GTK_BUTTON(b), vb); gtk_widget_set_hexpand(b, TRUE);
    if (cb) g_signal_connect(b, "clicked", cb, NULL);
    return b;
}
static void add_info_row(const char *ico, const char *t, const char *sub, int danger, GCallback cb) {
    GtkWidget *b = gtk_button_new(), *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
    GtkWidget *im = gtk_image_new_from_icon_name(ico), *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_add_css_class(b, "att-item"); gtk_image_set_pixel_size(GTK_IMAGE(im), 20);
    gtk_widget_add_css_class(im, danger ? "rec-dot" : "contact-preview");
    GtkWidget *l1 = gtk_label_new(t); gtk_widget_add_css_class(l1, danger ? "rec-dot" : "chat-title");
    gtk_label_set_xalign(GTK_LABEL(l1), 0.0f); gtk_box_append(GTK_BOX(vb), l1);
    if (sub && sub[0]) {
        GtkWidget *l2 = gtk_label_new(sub); gtk_widget_add_css_class(l2, "contact-preview");
        gtk_label_set_xalign(GTK_LABEL(l2), 0.0f); gtk_label_set_wrap(GTK_LABEL(l2), TRUE);
        gtk_box_append(GTK_BOX(vb), l2);
    }
    gtk_widget_set_hexpand(vb, TRUE); gtk_widget_set_valign(vb, GTK_ALIGN_CENTER); gtk_widget_set_valign(im, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(hb), im); gtk_box_append(GTK_BOX(hb), vb);
    gtk_button_set_child(GTK_BUTTON(b), hb); if (cb) g_signal_connect(b, "clicked", cb, NULL);
    gtk_box_append(GTK_BOX(g_ci_box), b);
}
void ui_open_contact_info(const char *jid) {
    if (!g_ci_box || !jid || !jid[0]) return;
    for (GtkWidget *c = gtk_widget_get_first_child(g_ci_box); c;) {
        GtkWidget *nx = gtk_widget_get_next_sibling(c); gtk_box_remove(GTK_BOX(g_ci_box), c); c = nx;
    }
    char nm[128], num[128], pp[576], mcnt[32];
    ui_format_jid(jid, num, sizeof(num));
    if (store_get_contact_name(jid, nm, sizeof(nm)) != 0 || !nm[0]) snprintf(nm, sizeof(nm), "%s", num);
    store_jid_path("pp_", jid, ".jpg", pp, sizeof(pp));
    GtkWidget *av = ui_make_avatar(pp, 110); gtk_widget_set_halign(av, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(av, 10); gtk_widget_set_margin_bottom(av, 8);
    GtkWidget *ln = gtk_label_new(nm), *ls = gtk_label_new(num);
    gtk_widget_add_css_class(ln, "sidebar-title"); gtk_widget_set_halign(ln, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(ls, "chat-sub"); gtk_widget_set_halign(ls, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(g_ci_box), av); gtk_box_append(GTK_BOX(g_ci_box), ln); gtk_box_append(GTK_BOX(g_ci_box), ls);
    GtkWidget *acts = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_top(acts, 10); gtk_widget_set_margin_bottom(acts, 8);
    gtk_box_append(GTK_BOX(acts), mk_act_pill("wa-call-symbolic", "Suara", G_CALLBACK(on_ci_call)));
    gtk_box_append(GTK_BOX(acts), mk_act_pill("wa-videocam-symbolic", "Video", G_CALLBACK(on_ci_call)));
    gtk_box_append(GTK_BOX(acts), mk_act_pill("wa-search-symbolic", "Cari", G_CALLBACK(on_ci_search)));
    gtk_box_append(GTK_BOX(g_ci_box), acts);
    wa_chat_msg_t *ms = malloc(256 * sizeof(*ms)); size_t n = ms ? store_get_messages(jid, ms, 256) : 0, mc = 0;
    for (size_t i = 0; i < n; ++i) if (ms[i].media_path[0]) mc++;
    free(ms); snprintf(mcnt, sizeof(mcnt), "%zu item", mc);
    add_info_row("wa-media-img-symbolic", "Media, tautan, dan dok", mcnt, 0, NULL);
    add_info_row("wa-notif-symbolic", "Senyapkan notifikasi", "Aktif", 0, NULL);
    add_info_row("wa-lock-symbolic", "Enkripsi", "Pesan terenkripsi secara end-to-end.", 0, NULL);
    add_info_row("wa-close-symbolic", "Tutup obrolan", NULL, 1, G_CALLBACK(on_ci_close_chat));
    if (g_ui.chat_stack) gtk_stack_set_visible_child_name(GTK_STACK(g_ui.chat_stack), "contact_info");
}
GtkWidget *ui_build_contact_info_view(void) {
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0), *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_add_css_class(outer, "wa-sidebar"); gtk_widget_set_size_request(outer, 320, -1);
    gtk_widget_set_margin_top(hdr, 12); gtk_widget_set_margin_bottom(hdr, 6); gtk_widget_set_margin_start(hdr, 12);
    GtkWidget *cl = gtk_button_new_from_icon_name("wa-close-symbolic"), *ti = gtk_label_new("Info kontak");
    gtk_widget_add_css_class(cl, "icon-btn"); gtk_widget_add_css_class(ti, "chat-title");
    g_signal_connect(cl, "clicked", G_CALLBACK(on_ci_close), NULL);
    gtk_box_append(GTK_BOX(hdr), cl); gtk_box_append(GTK_BOX(hdr), ti); gtk_box_append(GTK_BOX(outer), hdr);
    GtkWidget *sw = gtk_scrolled_window_new(), *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC); gtk_widget_set_vexpand(sw, TRUE);
    gtk_widget_set_margin_start(vb, 12); gtk_widget_set_margin_end(vb, 12); gtk_widget_set_margin_bottom(vb, 16);
    g_ci_box = vb; gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), vb); gtk_box_append(GTK_BOX(outer), sw);
    return outer;
}