#include "ui/internal.h"
#include "store/store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static GtkWidget *g_ci_box = NULL;

static void on_ci_close(GtkButton *b, gpointer d) { (void)b; (void)d; if (!g_ui.chat_stack) return; GtkWidget *p = gtk_paned_get_start_child(GTK_PANED(gtk_widget_get_parent(g_ui.chat_stack))); gtk_widget_set_visible(g_ui.chat_stack, FALSE); if (p) gtk_widget_set_visible(p, TRUE); }
static gboolean on_ci_mute(GtkSwitch *s, gboolean st, gpointer d) { (void)s; (void)d; if (g_ui.action_cb && g_ui.active_jid[0]) g_ui.action_cb(g_ui.active_jid, 6, "", st ? 1 : 0, ""); return FALSE; }
static void on_ci_eph(GtkButton *b, gpointer d) { (void)b; (void)d; if (g_ui.action_cb && g_ui.active_jid[0]) g_ui.action_cb(g_ui.active_jid, 7, "", 0, "604800"); } static void on_ci_block(GtkButton *b, gpointer d) { (void)b; (void)d; if (g_ui.action_cb && g_ui.active_jid[0]) g_ui.action_cb(g_ui.active_jid, 8, "", 1, ""); }
static void on_ci_search(GtkButton *b, gpointer d) { (void)b; (void)d; on_ci_close(NULL, NULL); if (g_ui.ent_search) gtk_widget_grab_focus(GTK_WIDGET(g_ui.ent_search)); }
static void on_ci_close_chat(GtkButton *b, gpointer d) { (void)b; (void)d; on_ci_close(NULL, NULL); g_ui.active_jid[0] = '\0'; ui_update_chat_header(); ui_render_messages(); }
static GtkWidget *mk_act_pill(const char *ico, const char *lbl, GCallback cb) {
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6), *b = gtk_button_new_from_icon_name(ico), *lt = gtk_label_new(lbl);
    gtk_widget_add_css_class(b, "ci-act-circle"); gtk_widget_set_halign(b, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(lt, "contact-preview"); gtk_widget_set_halign(lt, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(vb, TRUE); gtk_widget_set_halign(vb, GTK_ALIGN_CENTER);
    if (cb) g_signal_connect(b, "clicked", cb, NULL);
    gtk_box_append(GTK_BOX(vb), b); gtk_box_append(GTK_BOX(vb), lt); return vb;
}
static void add_sep(void) { GtkWidget *s = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL); gtk_widget_add_css_class(s, "wa-menu-sep"); gtk_box_append(GTK_BOX(g_ci_box), s); }
static void add_info_row(const char *ico, const char *t, const char *sub, const char *rt, int danger, int sw_on, GCallback cb) {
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
    if (rt && rt[0]) { GtkWidget *lr = gtk_label_new(rt); gtk_widget_add_css_class(lr, "contact-preview"); gtk_widget_set_valign(lr, GTK_ALIGN_CENTER); gtk_box_append(GTK_BOX(hb), lr); }
    if (sw_on >= 0) { GtkWidget *sw = gtk_switch_new(); gtk_switch_set_active(GTK_SWITCH(sw), sw_on); gtk_widget_set_valign(sw, GTK_ALIGN_CENTER); g_signal_connect(sw, "state-set", G_CALLBACK(on_ci_mute), NULL); gtk_box_append(GTK_BOX(hb), sw); }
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
    GtkWidget *acts = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8); gtk_widget_set_margin_top(acts, 10); gtk_widget_set_margin_bottom(acts, 8);
    gtk_box_append(GTK_BOX(acts), mk_act_pill("wa-call-symbolic", "Suara", NULL));
    gtk_box_append(GTK_BOX(acts), mk_act_pill("wa-videocam-symbolic", "Video", NULL));
    gtk_box_append(GTK_BOX(acts), mk_act_pill("wa-search-symbolic", "Cari", G_CALLBACK(on_ci_search)));
    gtk_box_append(GTK_BOX(g_ci_box), acts);
    wa_chat_msg_t *ms = malloc(256 * sizeof(*ms)); size_t n = ms ? store_get_messages(jid, ms, 256) : 0, mc = 0;
    GtkWidget *mstrip = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    for (size_t i = n; i > 0; --i) {
        if (!ms[i - 1].media_path[0]) continue;
        mc++;
        if (mc <= 4 && g_file_test(ms[i - 1].media_path, G_FILE_TEST_EXISTS)) {
            GdkTexture *tx = ui_load_thumb_tex(ms[i - 1].media_path, 330, 330);
            if (tx) { GtkWidget *p = gtk_image_new_from_paintable(GDK_PAINTABLE(tx)); gtk_image_set_pixel_size(GTK_IMAGE(p), 88); gtk_widget_add_css_class(p, "quote-thumb"); gtk_widget_set_overflow(p, GTK_OVERFLOW_HIDDEN); gtk_box_append(GTK_BOX(mstrip), p); }
        }
    }
    free(ms); snprintf(mcnt, sizeof(mcnt), "%zu", mc);
    add_sep(); add_info_row("image-x-generic-symbolic", "Media, tautan, dan dok", NULL, mcnt, 0, -1, NULL);
    if (mc > 0) gtk_box_append(GTK_BOX(g_ci_box), mstrip);
    add_sep(); add_info_row("starred-symbolic", "Pesan berbintang", NULL, NULL, 0, -1, NULL);
    add_info_row("wa-notif-symbolic", "Senyapkan notifikasi", NULL, NULL, 0, 0, NULL);
    add_info_row("preferences-system-time-symbolic", "Pesan sementara", "Mati", NULL, 0, -1, G_CALLBACK(on_ci_eph));
    add_info_row("wa-lock-symbolic", "Enkripsi", "Pesan terenkripsi secara end-to-end.", NULL, 0, -1, NULL);
    add_sep();
    add_info_row("action-unavailable-symbolic", "Blokir kontak", NULL, NULL, 1, -1, G_CALLBACK(on_ci_block));
    add_info_row("wa-close-symbolic", "Tutup obrolan", NULL, NULL, 1, -1, G_CALLBACK(on_ci_close_chat));
    if (g_ui.chat_stack) {
        GtkWidget *rt = GTK_WIDGET(gtk_widget_get_root(g_ui.chat_stack)), *p = gtk_paned_get_start_child(GTK_PANED(gtk_widget_get_parent(g_ui.chat_stack)));
        int nr = rt && gtk_widget_get_width(rt) > 0 && gtk_widget_get_width(rt) < 1200;
        gtk_widget_set_hexpand(g_ui.chat_stack, nr); if (p) gtk_widget_set_visible(p, !nr); gtk_widget_set_visible(g_ui.chat_stack, TRUE);
    }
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